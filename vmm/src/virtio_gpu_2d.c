#include "virtio_gpu_2d.h"
#include <stdlib.h>
#include <string.h>
#define RESOURCE_COUNT 32
#define BACKING_COUNT 4096
#define MAX_BUDGET (64u*1024u*1024u)
struct resource {
    uint32_t id,format,w,h;
    size_t size,count;
    uint64_t backing_size;
    uint8_t *pixels;
    struct virtio_gpu_backing *backing;
};
struct virtio_gpu_2d {
    struct guest_memory ram;
    virtio_dma_allow allow;
    void *ctx;
    size_t budget,used,frame_size;
    uint32_t selected;
    struct virtio_gpu_rect view;
    uint8_t *frame;
    struct resource resource[RESOURCE_COUNT];
    struct virtio_gpu_cursor_info cursor;
    uint8_t cursor_pixels[64*64*4];
};
static bool overlap(const void *a,size_t n,const void *b,size_t m) {
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    if(!n||!m)return false;
    return x<=y?y-x<n:x-y<m;
}
static bool external(struct virtio_gpu_2d *g,const void *p,size_t n) {
    if(!p||!n||n>UINTPTR_MAX-(uintptr_t)p)return false;
    if(overlap(p,n,g,sizeof *g)||overlap(p,n,g->ram.data,g->ram.size)||
       overlap(p,n,g->frame,g->frame_size))return false;
    for(unsigned i=0;i<RESOURCE_COUNT;i++) {
        struct resource *r=g->resource+i;
        if(overlap(p,n,r->pixels,r->size)||overlap(p,n,r->backing,r->count*sizeof *r->backing))return false;
    }
    return true;
}
static struct resource *find(struct virtio_gpu_2d *g,uint32_t id) {
    if(!g||!id)return NULL;
    for(unsigned i=0;i<RESOURCE_COUNT;i++)if(g->resource[i].id==id)return g->resource+i;
    return NULL;
}
bool virtio_gpu_2d_cursor_update(struct virtio_gpu_2d *g,unsigned scanout,uint32_t id,
                               uint32_t x,uint32_t y,uint32_t hot_x,uint32_t hot_y) {
    if(!g||scanout)return false;
    struct resource *r=id?find(g,id):NULL;
    if(id&&(!r||r->w!=64||r->h!=64||hot_x>=64||hot_y>=64))return false;
    if(r)memcpy(g->cursor_pixels,r->pixels,sizeof g->cursor_pixels);
    else memset(g->cursor_pixels,0,sizeof g->cursor_pixels);
    g->cursor=(struct virtio_gpu_cursor_info){id,r?r->format:0,x,y,r?hot_x:0,r?hot_y:0};
    return true;
}
bool virtio_gpu_2d_cursor_move(struct virtio_gpu_2d *g,unsigned scanout,uint32_t x,uint32_t y) {
    if(!g||scanout)return false;
    g->cursor.x=x;g->cursor.y=y;return true;
}
bool virtio_gpu_2d_cursor_info(struct virtio_gpu_2d *g,struct virtio_gpu_cursor_info *out) {
    if(!g||!external(g,out,sizeof *out))return false;
    *out=g->cursor;return true;
}
bool virtio_gpu_2d_cursor_pixels(struct virtio_gpu_2d *g,void *out,size_t n) {
    if(!g||!g->cursor.resource_id||n!=sizeof g->cursor_pixels||!external(g,out,n))return false;
    memcpy(out,g->cursor_pixels,n);return true;
}
static bool rect_valid(struct resource *r,struct virtio_gpu_rect q) {
    return q.width&&q.height&&q.x<r->w&&q.y<r->h&&q.width<=r->w-q.x&&q.height<=r->h-q.y;
}
static bool dma(struct virtio_gpu_2d *g,uint64_t a,size_t n) {
    return n&&a<=g->ram.size&&n<=g->ram.size-a&&g->allow(g->ctx,a,n,false);
}
static void disable(struct virtio_gpu_2d *g) {
    free(g->frame);g->frame=NULL;g->frame_size=0;g->selected=0;g->view=(struct virtio_gpu_rect){0};
}
struct virtio_gpu_2d *virtio_gpu_2d_new(struct guest_memory ram,size_t budget,virtio_dma_allow allow,void *ctx) {
    if(!ram.data||!ram.size||ram.size>UINTPTR_MAX-(uintptr_t)ram.data||!allow||!budget||budget>MAX_BUDGET)return NULL;
    struct virtio_gpu_2d *g=calloc(1,sizeof *g);
    if(g){g->ram=ram;g->budget=budget;g->allow=allow;g->ctx=ctx;}return g;
}
void virtio_gpu_2d_reset(struct virtio_gpu_2d *g) {
    if(!g)return;
    disable(g);
    for(unsigned i=0;i<RESOURCE_COUNT;i++) {
        free(g->resource[i].pixels);free(g->resource[i].backing);
    }
    memset(g->resource,0,sizeof g->resource);g->used=0;
    memset(&g->cursor,0,sizeof g->cursor);
    memset(g->cursor_pixels,0,sizeof g->cursor_pixels);
}
void virtio_gpu_2d_destroy(struct virtio_gpu_2d *g) {virtio_gpu_2d_reset(g);free(g);}
bool virtio_gpu_2d_create(struct virtio_gpu_2d *g,uint32_t id,uint32_t format,uint32_t w,uint32_t h) {
    if(!g||!id||find(g,id)||!w||!h||w>4096||h>4096)return false;
    if(format!=1&&format!=2&&format!=3&&format!=4&&format!=67&&format!=68&&format!=121&&format!=134)return false;
    size_t size=(size_t)w*h*4;if(size>g->budget-g->used)return false;
    for(unsigned i=0;i<RESOURCE_COUNT;i++)if(!g->resource[i].id) {
        uint8_t *p=calloc(1,size);if(!p)return false;
        g->resource[i]=(struct resource){.id=id,.format=format,.w=w,.h=h,.size=size,.pixels=p};
        g->used+=size;return true;
    }
    return false;
}
bool virtio_gpu_2d_unref(struct virtio_gpu_2d *g,uint32_t id) {
    struct resource *r=find(g,id);if(!r||g->cursor.resource_id==id)return false;
    if(g->selected==id)disable(g);
    g->used-=r->size;free(r->pixels);free(r->backing);memset(r,0,sizeof *r);return true;
}
bool virtio_gpu_2d_attach(struct virtio_gpu_2d *g,uint32_t id,const struct virtio_gpu_backing *v,size_t n) {
    struct resource *r=find(g,id);
    if(!r||r->backing||!n||n>BACKING_COUNT||!external(g,v,n*sizeof *v))return false;
    uint64_t total=0;
    for(size_t i=0;i<n;i++){if(!dma(g,v[i].address,v[i].length))return false;total+=v[i].length;}
    struct virtio_gpu_backing *copy=malloc(n*sizeof *copy);if(!copy)return false;
    memcpy(copy,v,n*sizeof *copy);r->backing=copy;r->count=n;r->backing_size=total;return true;
}
bool virtio_gpu_2d_detach(struct virtio_gpu_2d *g,uint32_t id) {
    struct resource *r=find(g,id);if(!r||!r->backing)return false;
    free(r->backing);r->backing=NULL;r->count=0;r->backing_size=0;return true;
}
static bool gather(struct virtio_gpu_2d *g,struct resource *r,uint64_t off,uint8_t *out,size_t n) {
    for(size_t i=0;i<r->count&&n;i++) {
        struct virtio_gpu_backing b=r->backing[i];
        if(off>=b.length){off-=b.length;continue;}
        size_t take=b.length-(size_t)off;if(take>n)take=n;
        uint64_t a=b.address+off;if(!dma(g,a,take))return false;
        memcpy(out,g->ram.data+(size_t)a,take);out+=take;n-=take;off=0;
    }
    return !n;
}
bool virtio_gpu_2d_transfer(struct virtio_gpu_2d *g,uint32_t id,struct virtio_gpu_rect q,uint64_t offset) {
    struct resource *r=find(g,id);if(!r||!r->backing||!rect_valid(r,q))return false;
    size_t stride=(size_t)r->w*4,row=(size_t)q.width*4;
    uint64_t needed=(uint64_t)(q.height-1)*stride+row;
    if(offset>r->backing_size||needed>r->backing_size-offset)return false;
    uint8_t *staged=malloc(row*q.height);if(!staged)return false;
    for(uint32_t y=0;y<q.height;y++)if(!gather(g,r,offset+(uint64_t)y*stride,staged+y*row,row)) {
        free(staged);return false;
    }
    for(uint32_t y=0;y<q.height;y++)memcpy(r->pixels+(q.y+y)*stride+(size_t)q.x*4,staged+y*row,row);
    free(staged);return true;
}
static void copy_rect(uint8_t *out,size_t stride,const uint8_t *in,size_t source_stride,size_t row,uint32_t h) {
    for(uint32_t y=0;y<h;y++)memcpy(out+y*stride,in+y*source_stride,row);
}
bool virtio_gpu_2d_scanout(struct virtio_gpu_2d *g,unsigned index,uint32_t id,struct virtio_gpu_rect q) {
    if(!g||index)return false;
    if(!id){disable(g);return true;}
    struct resource *r=find(g,id);if(!r||!rect_valid(r,q))return false;
    size_t row=(size_t)q.width*4,size=row*q.height;if(size>g->budget)return false;
    uint8_t *frame=malloc(size);if(!frame)return false;
    copy_rect(frame,row,r->pixels+((size_t)q.y*r->w+q.x)*4,(size_t)r->w*4,row,q.height);
    disable(g);g->frame=frame;g->frame_size=size;g->view=q;g->selected=id;return true;
}
bool virtio_gpu_2d_flush(struct virtio_gpu_2d *g,uint32_t id,struct virtio_gpu_rect q) {
    struct resource *r=find(g,id);if(!r||!rect_valid(r,q))return false;
    if(g->selected!=id)return true; /* valid resource with no displayed scanout */
    struct virtio_gpu_rect v=g->view;
    uint32_t x=q.x>v.x?q.x:v.x,y=q.y>v.y?q.y:v.y;
    uint32_t right=q.x+q.width<v.x+v.width?q.x+q.width:v.x+v.width;
    uint32_t bottom=q.y+q.height<v.y+v.height?q.y+q.height:v.y+v.height;
    if(x>=right||y>=bottom)return true;
    copy_rect(g->frame+((size_t)(y-v.y)*v.width+x-v.x)*4,(size_t)v.width*4,
              r->pixels+((size_t)y*r->w+x)*4,(size_t)r->w*4,(size_t)(right-x)*4,bottom-y);
    return true;
}
bool virtio_gpu_2d_pixels(struct virtio_gpu_2d *g,uint32_t id,void *out,size_t n) {
    struct resource *r=find(g,id);if(!r||n!=r->size||!external(g,out,n))return false;
    memcpy(out,r->pixels,n);return true;
}
bool virtio_gpu_2d_frame(struct virtio_gpu_2d *g,void *out,size_t n) {
    if(!g||!g->selected||n!=g->frame_size||!external(g,out,n))return false;
    memcpy(out,g->frame,n);return true;
}
bool virtio_gpu_2d_frame_info(struct virtio_gpu_2d *g,struct virtio_gpu_frame_info *out) {
    if(!g||!g->selected||!external(g,out,sizeof *out))return false;
    struct resource *r=find(g,g->selected);
    *out=(struct virtio_gpu_frame_info){g->view.width,g->view.height,r->format,r->id};return true;
}

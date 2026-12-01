#include "virtio_gpu_control.h"
#include "virtio_gpu_edid.h"
#include <stdlib.h>
#include <string.h>
static uint64_t get(const uint8_t *p,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(8*i);return v;}
static void put(uint8_t *p,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)p[i]=(uint8_t)(v>>(8*i));}
struct cursor_operation {
    struct virtio_gpu_2d *core;
    uint32_t opcode,scanout,x,y,id,hot_x,hot_y;
};
static bool cursor_apply(void *ctx) {
    struct cursor_operation *o=ctx;
    if(o->opcode==0x301)return virtio_gpu_2d_cursor_move(o->core,o->scanout,o->x,o->y);
    return virtio_gpu_2d_cursor_update(o->core,o->scanout,o->id,o->x,o->y,o->hot_x,o->hot_y);
}
bool virtio_gpu_cursor_control(struct virtio_gpu_pci *pci,struct virtio_gpu_2d *core,
                              const void *request,size_t n) {
    if(!pci||!core||!request||n!=56)return false;
    const uint8_t *p=request;
    uint32_t op=(uint32_t)get(p,4);
    if((op!=0x300&&op!=0x301)||get(p+4,4)||get(p+16,4)||get(p+20,4)||get(p+36,4))return false;
    if(op==0x300&&get(p+52,4))return false;
    struct cursor_operation o={core,op,(uint32_t)get(p+24,4),(uint32_t)get(p+28,4),
        (uint32_t)get(p+32,4),(uint32_t)get(p+40,4),(uint32_t)get(p+44,4),(uint32_t)get(p+48,4)};
    return virtio_gpu_pci_finish_apply(pci,1,NULL,0,cursor_apply,&o);
}
struct operation {
    struct virtio_gpu_2d *core;
    uint32_t opcode,id,format,w,h,index,count;
    uint64_t offset;
    struct virtio_gpu_rect rect;
    struct virtio_gpu_backing *backing;
};
static bool apply(void *ctx) {
    struct operation *o=ctx;
    switch(o->opcode) {
    case 0x100:case 0x10a:return true; /* response carries owner state */
    case 0x101:return virtio_gpu_2d_create(o->core,o->id,o->format,o->w,o->h);
    case 0x102:return virtio_gpu_2d_unref(o->core,o->id);
    case 0x103:return virtio_gpu_2d_scanout(o->core,o->index,o->id,o->rect);
    case 0x104:return virtio_gpu_2d_flush(o->core,o->id,o->rect);
    case 0x105:return virtio_gpu_2d_transfer(o->core,o->id,o->rect,o->offset);
    case 0x106:return virtio_gpu_2d_attach(o->core,o->id,o->backing,o->count);
    case 0x107:return virtio_gpu_2d_detach(o->core,o->id);
    default:return false;
    }
}
bool virtio_gpu_control(struct virtio_gpu_pci *pci,struct virtio_gpu_2d *core,unsigned queue,
        const void *request,size_t n,uint32_t width,uint32_t height) {
    if(!pci||!core||queue||!request||n<24||n>65536||!width||!height||width>4096||height>4096)return false;
    const uint8_t *p=request;uint32_t opcode=(uint32_t)get(p,4),flags=(uint32_t)get(p+4,4);
    if(flags>1||get(p+16,4)||get(p+20,4))return false;
    struct operation o={.core=core,.opcode=opcode};
    size_t expected=0,response_size=24;
    switch(opcode) {
    case 0x100:expected=24;response_size=408;break;
    case 0x10a:
        if(!virtio_gpu_pci_feature_enabled(pci,1))return false;
        if(get(p+24,4)||get(p+28,4))return false;
        expected=32;response_size=1056;break;
    case 0x101:expected=40;break;
    case 0x102:case 0x107:expected=32;break;
    case 0x103:case 0x104:expected=48;break;
    case 0x105:expected=56;break;
    case 0x106:
        if(n<32)return false;
        o.count=(uint32_t)get(p+28,4);
        if(!o.count||o.count>(65536-32)/16)return false;
        expected=32+(size_t)o.count*16;break;
    default:return false;
    }
    if(n!=expected)return false;
    if(opcode==0x101) {
        o.id=(uint32_t)get(p+24,4);o.format=(uint32_t)get(p+28,4);
        o.w=(uint32_t)get(p+32,4);o.h=(uint32_t)get(p+36,4);
    } else if(opcode==0x102||opcode==0x107) {
        o.id=(uint32_t)get(p+24,4);if(get(p+28,4))return false;
    } else if(opcode>=0x103&&opcode<=0x105) {
        o.rect=(struct virtio_gpu_rect){(uint32_t)get(p+24,4),(uint32_t)get(p+28,4),(uint32_t)get(p+32,4),(uint32_t)get(p+36,4)};
        if(opcode==0x103){o.index=(uint32_t)get(p+40,4);o.id=(uint32_t)get(p+44,4);}
        else if(opcode==0x104){o.id=(uint32_t)get(p+40,4);if(get(p+44,4))return false;}
        else{o.offset=get(p+40,8);o.id=(uint32_t)get(p+48,4);if(get(p+52,4))return false;}
    } else if(opcode==0x106) {
        o.id=(uint32_t)get(p+24,4);
        for(unsigned i=0;i<o.count;i++)if(get(p+32+16*i+12,4))return false;
        o.backing=calloc(o.count,sizeof *o.backing);if(!o.backing)return false;
        for(unsigned i=0;i<o.count;i++)o.backing[i]=(struct virtio_gpu_backing){get(p+32+16*i,8),(uint32_t)get(p+40+16*i,4)};
    }
    uint8_t response[1056]={0};put(response,opcode==0x100?0x1101:0x1100,4);
    if(flags){put(response+4,1,4);put(response+8,get(p+8,8),8);}
    if(opcode==0x100){put(response+32,width,4);put(response+36,height,4);put(response+40,1,4);}
    if(opcode==0x10a) {
        uint8_t edid[128];
        if(!virtio_gpu_virtual_edid_1024x768(edid))return false;
        put(response+24,sizeof edid,4);memcpy(response+32,edid,sizeof edid);
    }
    bool ok=virtio_gpu_pci_finish_apply(pci,queue,response,response_size,apply,&o);
    free(o.backing);return ok;
}

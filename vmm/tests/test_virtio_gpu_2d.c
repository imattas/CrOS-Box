#include "virtio_gpu_2d.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct policy {uint64_t deny;unsigned reads;};
static bool allow(void *ctx,uint64_t a,size_t n,bool write) {
    struct policy *p=ctx;assert(!write);(void)n;return a!=p->deny;
}
int main(void) {
    uint8_t *ram=calloc(1,65536);assert(ram);
    struct guest_memory mem={ram,65536};struct policy p={UINT64_MAX,0};
    assert(!virtio_gpu_2d_new(mem,128,NULL,NULL));
    assert(!virtio_gpu_2d_new(mem,0,allow,&p));
    assert(!virtio_gpu_2d_new(mem,SIZE_MAX,allow,&p));
    struct virtio_gpu_2d *g=virtio_gpu_2d_new(mem,128,allow,&p);assert(g);
    struct virtio_gpu_rect all={0,0,4,3}, part={1,1,2,2};
    assert(!virtio_gpu_2d_create(g,0,2,4,3));
    assert(!virtio_gpu_2d_create(g,1,999,4,3));
    assert(!virtio_gpu_2d_create(g,1,2,0,3));
    assert(!virtio_gpu_2d_create(g,1,2,UINT32_MAX,3));
    assert(virtio_gpu_2d_create(g,1,2,4,3));
    assert(!virtio_gpu_2d_create(g,1,2,4,3));
    assert(!virtio_gpu_2d_create(g,2,2,4,6)); /* budget */
    uint8_t got[48], expected[48]={0}, frame[16];
    assert(virtio_gpu_2d_pixels(g,1,got,48) && !memcmp(got,expected,48));
    assert(virtio_gpu_2d_scanout(g,0,1,(struct virtio_gpu_rect){1,1,2,2}));
    struct virtio_gpu_frame_info info;
    assert(virtio_gpu_2d_frame_info(g,&info));
    assert(info.width==2&&info.height==2&&info.format==2&&info.resource_id==1);
    assert(!virtio_gpu_2d_pixels(g,1,ram,48));
    assert(!virtio_gpu_2d_transfer(g,1,all,0));
    struct virtio_gpu_backing sg[]={{100,7},{200,17},{300,24}};
    for(unsigned i=0;i<7;i++)ram[100+i]=(uint8_t)(1+i);
    for(unsigned i=0;i<17;i++)ram[200+i]=(uint8_t)(8+i);
    for(unsigned i=0;i<24;i++)ram[300+i]=(uint8_t)(25+i);
    assert(virtio_gpu_2d_attach(g,1,sg,3));
    assert(!virtio_gpu_2d_attach(g,1,sg,3));
    assert(virtio_gpu_2d_transfer(g,1,part,3)); /* offset differs from x/y */
    for(unsigned y=0;y<2;y++)for(unsigned x=0;x<8;x++)expected[(y+1)*16+4+x]=(uint8_t)(4+y*16+x);
    assert(virtio_gpu_2d_pixels(g,1,got,48) && !memcmp(got,expected,48));
    assert(!virtio_gpu_2d_transfer(g,1,all,UINT64_MAX));
    assert(!virtio_gpu_2d_transfer(g,1,(struct virtio_gpu_rect){3,0,2,1},0));
    assert(!virtio_gpu_2d_transfer(g,1,(struct virtio_gpu_rect){0,0,0,1},0));
    /* A later DMA failure must not leave the first row updated. */
    ram[100]=99;p.deny=300;
    assert(!virtio_gpu_2d_transfer(g,1,all,0));
    assert(virtio_gpu_2d_pixels(g,1,got,48) && !memcmp(got,expected,48));p.deny=UINT64_MAX;
    assert(!virtio_gpu_2d_scanout(g,1,1,all));
    assert(!virtio_gpu_2d_scanout(g,0,99,all));
    assert(virtio_gpu_2d_frame(g,frame,16));for(unsigned i=0;i<16;i++)assert(!frame[i]);
    assert(virtio_gpu_2d_flush(g,1,(struct virtio_gpu_rect){2,1,2,1}));
    assert(virtio_gpu_2d_frame(g,frame,16));
    assert(!memcmp(frame+4,expected+24,4));for(unsigned i=0;i<16;i++)if(i<4||i>=8)assert(!frame[i]);
    assert(virtio_gpu_2d_flush(g,1,all));assert(virtio_gpu_2d_frame(g,frame,16));
    assert(!memcmp(frame,expected+20,8)&&!memcmp(frame+8,expected+36,8));
    assert(virtio_gpu_2d_detach(g,1));assert(!virtio_gpu_2d_detach(g,1));
    assert(!virtio_gpu_2d_transfer(g,1,all,0));
    assert(virtio_gpu_2d_pixels(g,1,got,48)&&!memcmp(got,expected,48));
    struct virtio_gpu_backing bad={UINT64_MAX-1,4};assert(!virtio_gpu_2d_attach(g,1,&bad,1));
    bad=(struct virtio_gpu_backing){65535,2};assert(!virtio_gpu_2d_attach(g,1,&bad,1));
    bad=(struct virtio_gpu_backing){100,0};assert(!virtio_gpu_2d_attach(g,1,&bad,1));
    assert(virtio_gpu_2d_attach(g,1,sg,3));
    assert(virtio_gpu_2d_unref(g,1));assert(!virtio_gpu_2d_frame(g,frame,16));
    assert(!virtio_gpu_2d_unref(g,1));assert(virtio_gpu_2d_create(g,2,134,4,6));
    virtio_gpu_2d_reset(g);assert(!virtio_gpu_2d_pixels(g,2,got,48));
    assert(virtio_gpu_2d_create(g,1,2,4,3));
    assert(virtio_gpu_2d_scanout(g,0,1,all));
    assert(virtio_gpu_2d_scanout(g,0,0,(struct virtio_gpu_rect){0}));
    assert(!virtio_gpu_2d_frame(g,got,48));
    assert(!virtio_gpu_2d_frame_info(g,&info));
    virtio_gpu_2d_reset(g);
    /* Resource ID capacity and every supported raw 32-bit format. */
    unsigned formats[]={1,2,3,4,67,68,121,134};
    for(unsigned i=0;i<32;i++)assert(virtio_gpu_2d_create(g,i+1,formats[i%8],1,1));
    assert(!virtio_gpu_2d_create(g,33,1,1,1));
    assert(virtio_gpu_2d_unref(g,17));assert(virtio_gpu_2d_create(g,33,1,1,1));
    virtio_gpu_2d_reset(g);
    assert(virtio_gpu_2d_create(g,1,1,4,3));
    assert(!virtio_gpu_2d_attach(g,1,sg,4097));
    assert(!virtio_gpu_2d_attach(g,1,(void *)ram,1));
    assert(!virtio_gpu_2d_attach(g,1,NULL,1));
    /* Short backing is retained, but insufficient transfers are rejected. */
    bad=(struct virtio_gpu_backing){100,1};assert(virtio_gpu_2d_attach(g,1,&bad,1));
    assert(!virtio_gpu_2d_transfer(g,1,all,0));assert(virtio_gpu_2d_detach(g,1));
    assert(virtio_gpu_2d_attach(g,1,sg,3));
    assert(virtio_gpu_2d_transfer(g,1,all,0));
    assert(virtio_gpu_2d_scanout(g,0,1,all));
    assert(virtio_gpu_2d_pixels(g,1,expected,48));
    assert(virtio_gpu_2d_frame(g,got,48)&&!memcmp(got,expected,48));
    /* Scanout selection and invalid flush must not erase a prior frame. */
    assert(!virtio_gpu_2d_scanout(g,0,1,(struct virtio_gpu_rect){UINT32_MAX,0,1,1}));
    assert(!virtio_gpu_2d_flush(g,1,(struct virtio_gpu_rect){0,0,5,1}));
    assert(virtio_gpu_2d_frame(g,got,48)&&!memcmp(got,expected,48));
    assert(!virtio_gpu_2d_frame(g,ram,48));
    assert(!virtio_gpu_2d_frame_info(g,(void *)ram));
    virtio_gpu_2d_destroy(g);
    /* Independent flat-array oracle across fragmented rows and offsets. */
    g=virtio_gpu_2d_new(mem,80,allow,&p);assert(g);
    assert(virtio_gpu_2d_create(g,42,67,5,4));
    struct virtio_gpu_backing fragments[]={{500,13},{1000,31},{2000,36}};
    uint8_t linear[80],oracle[80]={0},actual[80];
    for(unsigned i=0;i<80;i++)linear[i]=(uint8_t)(i*17+3);
    memcpy(ram+500,linear,13);memcpy(ram+1000,linear+13,31);memcpy(ram+2000,linear+44,36);
    uint8_t *unchanged=malloc(mem.size);assert(unchanged);memcpy(unchanged,ram,mem.size);
    assert(virtio_gpu_2d_attach(g,42,fragments,3));
    for(unsigned y=0;y<4;y++)for(unsigned x=0;x<5;x++)
    for(unsigned h=1;h<=4-y;h++)for(unsigned w=1;w<=5-x;w++) {
        unsigned needed=(h-1)*20+w*4;
        for(unsigned offset=0;offset<=80-needed;offset++) {
            struct virtio_gpu_rect q={x,y,w,h};
            assert(virtio_gpu_2d_transfer(g,42,q,offset));
            for(unsigned row=0;row<h;row++)for(unsigned byte=0;byte<w*4;byte++)
                oracle[(y+row)*20+x*4+byte]=linear[offset+row*20+byte];
            assert(virtio_gpu_2d_pixels(g,42,actual,80)&&!memcmp(actual,oracle,80));
        }
    }
    assert(!memcmp(ram,unchanged,mem.size));free(unchanged);
    assert(virtio_gpu_2d_scanout(g,0,42,(struct virtio_gpu_rect){0,0,5,4}));
    virtio_gpu_2d_reset(g);
    assert(!virtio_gpu_2d_frame(g,actual,80));
    assert(!virtio_gpu_2d_pixels(g,42,actual,80));
    assert(virtio_gpu_2d_create(g,42,67,5,4));
    assert(!virtio_gpu_2d_transfer(g,42,(struct virtio_gpu_rect){0,0,5,4},0));
    assert(virtio_gpu_2d_pixels(g,42,actual,80));
    for(unsigned i=0;i<80;i++)assert(!actual[i]);
    virtio_gpu_2d_destroy(g);free(ram);
    puts("VirtIO 2D real backing transfers, atomic rejection, flush intersections and lifecycle passed");
}

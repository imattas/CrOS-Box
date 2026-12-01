#include "virtio_gpu_2d.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static bool allow(void *ctx,uint64_t a,size_t n,bool w) {
    (void)ctx;(void)a;(void)n;return !w;
}
int main(void) {
    unsigned char *ram=calloc(1,65536),pixels[16384],saved[16384];assert(ram);
    struct virtio_gpu_2d *g=virtio_gpu_2d_new((struct guest_memory){ram,65536},32768,allow,NULL);
    assert(g);
    struct virtio_gpu_cursor_info info;
    assert(virtio_gpu_2d_cursor_info(g,&info) && !info.resource_id);
    assert(!virtio_gpu_2d_cursor_pixels(g,pixels,sizeof pixels));
    assert(!virtio_gpu_2d_cursor_update(NULL,0,0,0,0,0,0));
    assert(!virtio_gpu_2d_cursor_move(NULL,0,0,0));
    assert(!virtio_gpu_2d_cursor_info(g,NULL));
    assert(virtio_gpu_2d_create(g,1,1,64,64));
    assert(virtio_gpu_2d_create(g,2,1,63,64));
    assert(!virtio_gpu_2d_cursor_update(g,1,1,2,3,0,0));
    assert(!virtio_gpu_2d_cursor_update(g,0,2,2,3,0,0));
    assert(!virtio_gpu_2d_cursor_update(g,0,99,2,3,0,0));
    assert(!virtio_gpu_2d_cursor_update(g,0,1,2,3,64,0));
    struct virtio_gpu_backing backing={4096,16384};
    assert(virtio_gpu_2d_attach(g,1,&backing,1));
    for(unsigned i=0;i<16384;i++)ram[4096+i]=(unsigned char)(i*13);
    assert(virtio_gpu_2d_transfer(g,1,(struct virtio_gpu_rect){0,0,64,64},0));
    assert(virtio_gpu_2d_cursor_update(g,0,1,100,200,3,4));
    assert(virtio_gpu_2d_cursor_pixels(g,pixels,sizeof pixels));
    assert(!memcmp(pixels,ram+4096,sizeof pixels));memcpy(saved,pixels,sizeof saved);
    memset(ram+4096,0x7b,16384);
    assert(virtio_gpu_2d_transfer(g,1,(struct virtio_gpu_rect){0,0,64,64},0));
    assert(virtio_gpu_2d_cursor_move(g,0,UINT32_MAX,7));
    assert(virtio_gpu_2d_cursor_pixels(g,pixels,sizeof pixels) && !memcmp(saved,pixels,sizeof pixels));
    assert(virtio_gpu_2d_cursor_info(g,&info));
    assert(info.resource_id==1 && info.x==UINT32_MAX && info.y==7 && info.hot_x==3 && info.hot_y==4);
    assert(!virtio_gpu_2d_unref(g,1)); /* unresolved live-reference destruction */
    assert(!virtio_gpu_2d_cursor_pixels(g,ram,16384));
    assert(!virtio_gpu_2d_cursor_pixels(g,pixels,16383));
    assert(!virtio_gpu_2d_cursor_info(g,(void *)ram));
    assert(!virtio_gpu_2d_cursor_move(g,1,0,0));
    assert(!virtio_gpu_2d_cursor_update(g,0,99,0,0,0,0));
    assert(virtio_gpu_2d_cursor_pixels(g,pixels,sizeof pixels) && !memcmp(saved,pixels,sizeof pixels));
    assert(virtio_gpu_2d_cursor_update(g,0,1,0,0,0,0));
    assert(virtio_gpu_2d_cursor_pixels(g,pixels,sizeof pixels) && !memcmp(pixels,ram+4096,sizeof pixels));
    assert(virtio_gpu_2d_cursor_update(g,0,0,0,0,0,0));
    assert(!virtio_gpu_2d_cursor_pixels(g,pixels,sizeof pixels));
    assert(virtio_gpu_2d_unref(g,1));
    assert(virtio_gpu_2d_create(g,1,1,64,64));
    assert(virtio_gpu_2d_cursor_update(g,0,1,0,0,0,0));
    assert(virtio_gpu_2d_cursor_pixels(g,pixels,sizeof pixels));
    for(unsigned i=0;i<sizeof pixels;i++)assert(!pixels[i]);
    virtio_gpu_2d_reset(g);
    assert(virtio_gpu_2d_cursor_info(g,&info) && !info.resource_id);
    assert(!virtio_gpu_2d_cursor_pixels(g,pixels,sizeof pixels));
    const unsigned formats[]={1,2,3,4,67,68,121,134};
    for(unsigned f=0;f<8;f++) {
        assert(virtio_gpu_2d_create(g,1,formats[f],64,64));
        assert(virtio_gpu_2d_cursor_update(g,0,1,5,6,63,63));
        assert(virtio_gpu_2d_cursor_info(g,&info) && info.format==formats[f]);
        assert(virtio_gpu_2d_cursor_update(g,0,0,5,6,UINT32_MAX,UINT32_MAX));
        assert(virtio_gpu_2d_unref(g,1));
    }
    virtio_gpu_2d_destroy(g);free(ram);
    puts("VirtIO cursor resource snapshots, movement, rejection and reset passed");
}

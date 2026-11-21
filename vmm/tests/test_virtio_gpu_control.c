#include "virtio_gpu_control.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t ram[65536],cmd[65536],request[65536],saved[65536];
static struct virtio_gpu_pci *pci;
static struct virtio_gpu_2d *core;
static uint64_t denied=UINT64_MAX;
static bool level;
static bool expect_transfer;
static unsigned seq;
static void store(uint8_t *p,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint64_t load(const uint8_t *p,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(8*i);return v;}
static bool policy(void *ctx,uint64_t a,size_t n,bool w){(void)ctx;(void)w;return !(a<=denied && denied-a<n);}
static bool backing(void *ctx,uint64_t a,size_t n,bool w){(void)ctx;return virtio_gpu_pci_payload_allowed(pci,a,n,w);}
static bool place(void *ctx,uint64_t a,size_t n){(void)ctx;return a==0xc0000000&&n==4096;}
static void irq(void *ctx,bool l){
    (void)ctx;
    if(l&&expect_transfer) {
        uint8_t pixels[32];assert(virtio_gpu_2d_pixels(core,7,pixels,32));
        for(unsigned i=0;i<32;i++)assert(pixels[i]==i+1);
        assert(load(ram+8196,4)==1&&load(ram+8200,8)==77);
        expect_transfer=false;
    }
    level=l;
}
static bool reset(void *ctx){(void)ctx;virtio_gpu_2d_reset(core);return true;}
static bool config(void *ctx,unsigned o,unsigned n,bool w,uint64_t *v){(void)ctx;(void)o;(void)n;(void)w;(void)v;return false;}
static void mw(unsigned o,unsigned n,uint64_t v){assert(virtio_gpu_pci_mmio(pci,0xc0000000+o,n,true,&v));}
static void begin(uint32_t op){memset(cmd,0,sizeof cmd);store(cmd,op,4);}
static size_t offer(size_t n,size_t cap){
    memcpy(ram+4096,cmd,n);store(ram,4096,8);store(ram+8,n,4);store(ram+12,1,2);store(ram+14,1,2);
    store(ram+16,8192,8);store(ram+24,cap,4);store(ram+28,2,2);
    store(ram+516+2*(seq%8),0,2);seq++;store(ram+514,(uint16_t)seq,2);
    size_t bytes=0,capacity=0;assert(virtio_gpu_pci_take(pci,0,request,sizeof request,&bytes,&capacity)==1);
    assert(bytes==n&&capacity==cap);return bytes;
}
static void finish(size_t n){
    assert(virtio_gpu_control(pci,core,0,request,n,1024,768));
    assert(load(ram+1026,2)==(uint16_t)seq&&level);
    uint64_t v=0;assert(virtio_gpu_pci_mmio(pci,0xc0000200,1,false,&v)&&v==1&&!level);
}
int main(void){
    pci=virtio_gpu_pci_create((struct guest_memory){ram,sizeof ram},0xc0000000,10,policy,place,irq,config,reset,NULL);assert(pci);
    core=virtio_gpu_2d_new((struct guest_memory){ram,sizeof ram},4096,backing,NULL);assert(core);
    assert(virtio_gpu_pci_write(pci,4,2,6));
    mw(20,1,1);mw(20,1,3);mw(8,4,1);mw(12,4,1);mw(20,1,11);
    mw(24,2,8);mw(32,8,0);mw(40,8,512);mw(48,8,1024);mw(28,2,1);
    mw(22,2,1);mw(24,2,8);mw(32,8,16384);mw(40,8,16896);mw(48,8,17408);mw(28,2,1);
    mw(22,2,0);mw(20,1,15);
    assert(!virtio_gpu_pci_payload_allowed(pci,0,4,false));
    assert(!virtio_gpu_pci_payload_allowed(pci,512,4,false));
    assert(!virtio_gpu_pci_payload_allowed(pci,1024,4,true));
    assert(!virtio_gpu_pci_payload_allowed(pci,16384,4,false));
    assert(!virtio_gpu_pci_payload_allowed(pci,16896,4,false));
    assert(!virtio_gpu_pci_payload_allowed(pci,17408,4,false));
    assert(virtio_gpu_pci_payload_allowed(pci,20000,8,false));
    begin(0x100);store(cmd+4,1,4);store(cmd+8,0x123456789abcdef0ULL,8);
    finish(offer(24,408));assert(load(ram+8192,4)==0x1101);
    assert(load(ram+8196,4)==1&&load(ram+8200,8)==0x123456789abcdef0ULL);
    assert(load(ram+8192+32,4)==1024&&load(ram+8192+36,4)==768&&load(ram+8192+40,4)==1);
    for(unsigned i=48;i<408;i++)assert(!ram[8192+i]);
    begin(0x101);store(cmd+24,7,4);store(cmd+28,2,4);store(cmd+32,4,4);store(cmd+36,2,4);
    size_t n=offer(40,24);denied=8192;memcpy(saved,ram,sizeof ram);
    assert(!virtio_gpu_control(pci,core,0,request,n,1024,768));
    uint8_t pixels[32];assert(!virtio_gpu_2d_pixels(core,7,pixels,32));assert(!memcmp(saved,ram,sizeof ram));
    denied=1026;assert(!virtio_gpu_control(pci,core,0,request,n,1024,768));
    assert(!virtio_gpu_2d_pixels(core,7,pixels,32));assert(!memcmp(saved,ram,sizeof ram));
    denied=UINT64_MAX;assert(virtio_gpu_pci_write(pci,4,2,2));
    assert(!virtio_gpu_control(pci,core,0,request,n,1024,768));
    assert(!virtio_gpu_2d_pixels(core,7,pixels,32));assert(!memcmp(saved,ram,sizeof ram));
    assert(virtio_gpu_pci_write(pci,4,2,6));finish(n);assert(virtio_gpu_2d_pixels(core,7,pixels,32));
    begin(0x106);store(cmd+24,7,4);store(cmd+28,2,4);store(cmd+32,20000,8);store(cmd+40,7,4);store(cmd+48,21000,8);store(cmd+56,25,4);
    finish(offer(64,24));
    for(unsigned i=0;i<7;i++)ram[20000+i]=(uint8_t)(i+1);
    for(unsigned i=0;i<25;i++)ram[21000+i]=(uint8_t)(i+8);
    begin(0x105);store(cmd+32,4,4);store(cmd+36,2,4);store(cmd+48,7,4);
    store(cmd+4,1,4);store(cmd+8,77,8);expect_transfer=true;
    finish(offer(56,24));assert(!expect_transfer);
    assert(virtio_gpu_2d_pixels(core,7,pixels,32));for(unsigned i=0;i<32;i++)assert(pixels[i]==i+1);
    begin(0x103);store(cmd+32,4,4);store(cmd+36,2,4);store(cmd+44,7,4);finish(offer(48,24));
    uint8_t frame[32];assert(virtio_gpu_2d_frame(core,frame,32)&&!memcmp(frame,pixels,32));
    begin(0x104);store(cmd+32,4,4);store(cmd+36,2,4);store(cmd+40,7,4);finish(offer(48,24));
    begin(0x107);store(cmd+24,7,4);finish(offer(32,24));
    begin(0x102);store(cmd+24,7,4);finish(offer(32,24));assert(!virtio_gpu_2d_frame(core,frame,32));
    /* Unsupported command, context, flags, truncation and capacity: no used/IRQ. */
    begin(0x999);n=offer(24,408);memcpy(saved,ram,sizeof ram);
    assert(!virtio_gpu_control(pci,core,0,request,n,1024,768));
    store(request,0x100,4);store(request+16,1,4);assert(!virtio_gpu_control(pci,core,0,request,n,1024,768));
    store(request+16,0,4);store(request+4,2,4);assert(!virtio_gpu_control(pci,core,0,request,n,1024,768));
    store(request+4,0,4);assert(!virtio_gpu_control(pci,core,1,request,n,1024,768));
    assert(!virtio_gpu_control(pci,core,0,request,23,1024,768));assert(!memcmp(saved,ram,sizeof ram)&&!level);finish(n);
    begin(0x100);n=offer(24,24);memcpy(saved,ram,sizeof ram);
    assert(!virtio_gpu_control(pci,core,0,request,n,1024,768));assert(!memcmp(saved,ram,sizeof ram)&&!level);
    assert(virtio_gpu_pci_write(pci,4,2,2));assert(!virtio_gpu_pci_payload_allowed(pci,20000,8,false));
    mw(20,1,0);virtio_gpu_2d_destroy(core);core=NULL;virtio_gpu_pci_destroy(pci);
    puts("VirtIO GPU control packets, DMA preflight, real resources, fences and INTx passed");
}

#include "virtio_gpu_control.h"
#include "virtio_gpu_edid.h"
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
static unsigned cursor_seq;
static bool expect_cursor;
static void store(uint8_t *p,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint64_t load(const uint8_t *p,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(8*i);return v;}
static bool policy(void *ctx,uint64_t a,size_t n,bool w){(void)ctx;(void)w;return !(a<=denied && denied-a<n);}
static bool backing(void *ctx,uint64_t a,size_t n,bool w){(void)ctx;return virtio_gpu_pci_payload_allowed(pci,a,n,w);}
static bool place(void *ctx,uint64_t a,size_t n){(void)ctx;return a==0xc0000000&&n==4096;}
static void irq(void *ctx,bool l){
    (void)ctx;
    if(l&&expect_cursor) {
        struct virtio_gpu_cursor_info info;
        uint8_t cursor[16384];
        assert(virtio_gpu_2d_cursor_info(core,&info) && info.resource_id==8 && info.x==31);
        assert(virtio_gpu_2d_cursor_pixels(core,cursor,sizeof cursor));
        for(unsigned i=0;i<sizeof cursor;i++)assert(cursor[i]==(uint8_t)(i*7));
        assert(load(ram+17410,2)==cursor_seq);
        expect_cursor=false;
    }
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
static void finish_edid(size_t n){
    assert(virtio_gpu_control(pci,core,0,request,n,1024,768));
    assert(load(ram+8192,4)==0x1100&&load(ram+8192+24,4)==128);
    unsigned sum=0;for(unsigned i=0;i<128;i++)sum+=ram[8192+32+i];
    assert((sum&255)==0);
    assert(ram[8192+32]==0&&ram[8192+33]==0xff&&ram[8192+32+95]=='C');
    assert(load(ram+1026,2)==(uint16_t)seq&&level);
    uint64_t v=0;assert(virtio_gpu_pci_mmio(pci,0xc0000200,1,false,&v)&&v==1&&!level);
}
static size_t offer_cursor(void) {
    memcpy(ram+4096,cmd,56);
    store(ram+16384,4096,8);store(ram+16392,56,4);store(ram+16396,0,2);
    store(ram+16900+2*(cursor_seq%8),0,2);
    store(ram+16898,++cursor_seq,2);
    size_t n=0,capacity=99;
    assert(virtio_gpu_pci_take(pci,1,request,sizeof request,&n,&capacity)==1);
    assert(n==56 && capacity==0);return n;
}
static void finish_cursor(size_t n) {
    assert(virtio_gpu_cursor_control(pci,core,request,n));
    assert(load(ram+17410,2)==cursor_seq);
    assert(load(ram+17416+8*((cursor_seq-1)%8),4)==0);
    bool expected=!(load(ram+16896,2)&1);assert(level==expected);
    uint64_t v=0;assert(virtio_gpu_pci_mmio(pci,0xc0000200,1,false,&v));
    assert(v==(expected?1u:0u)&&!level);
}
int main(void){
    size_t n;
    pci=virtio_gpu_pci_create((struct guest_memory){ram,sizeof ram},0xc0000000,10,policy,place,irq,config,reset,NULL);assert(pci);
    core=virtio_gpu_2d_new((struct guest_memory){ram,sizeof ram},32768,backing,NULL);assert(core);
    assert(virtio_gpu_pci_write(pci,4,2,6));
    mw(20,1,1);mw(20,1,3);mw(8,4,0);mw(12,4,2);mw(8,4,1);mw(12,4,1);mw(20,1,11);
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
    begin(0x10a);store(cmd+24,0,4);store(cmd+28,0,4);n=offer(32,1056);finish_edid(n);
    assert(!virtio_gpu_pci_feature_enabled(pci,2));
    begin(0x101);store(cmd+24,7,4);store(cmd+28,2,4);store(cmd+32,4,4);store(cmd+36,2,4);
    n=offer(40,24);denied=8192;memcpy(saved,ram,sizeof ram);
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
    /* Original Eve cursorq supplies no response descriptor. Completion must
     * publish zero used bytes, after actual cursor effects and before IRQ. */
    assert(virtio_gpu_2d_create(core,8,1,64,64));
    struct virtio_gpu_backing cb={30000,16384};
    for(unsigned i=0;i<16384;i++)ram[30000+i]=(uint8_t)(i*7);
    assert(virtio_gpu_2d_attach(core,8,&cb,1));
    assert(virtio_gpu_2d_transfer(core,8,(struct virtio_gpu_rect){0,0,64,64},0));
    begin(0x300);store(cmd+28,31,4);store(cmd+32,42,4);store(cmd+40,8,4);
    n=offer_cursor();memcpy(saved,ram,sizeof ram);denied=17410;
    assert(!virtio_gpu_cursor_control(pci,core,request,n));
    struct virtio_gpu_cursor_info ci;
    assert(virtio_gpu_2d_cursor_info(core,&ci)&&!ci.resource_id);
    assert(!memcmp(saved,ram,sizeof ram)&&!level);denied=UINT64_MAX;
    assert(virtio_gpu_pci_write(pci,4,2,2));
    assert(!virtio_gpu_cursor_control(pci,core,request,n));
    assert(virtio_gpu_2d_cursor_info(core,&ci)&&!ci.resource_id);
    assert(virtio_gpu_pci_write(pci,4,2,6));
    expect_cursor=true;finish_cursor(n);assert(!expect_cursor);
    for(unsigned i=0;i<12;i++) {
        begin(0x301);store(cmd+28,i,4);store(cmd+32,UINT32_MAX,4);
        memset(cmd+40,0xff,16); /* MOVE ignores resource, hotspot and trailing fields */
        n=offer_cursor();store(ram+16896,1,2);finish_cursor(n); /* no interrupt */
        assert(virtio_gpu_2d_cursor_info(core,&ci)&&ci.resource_id==8&&ci.x==i&&ci.y==UINT32_MAX);
    }
    store(ram+16896,0,2);
    begin(0x300);store(cmd+40,99,4);n=offer_cursor();memcpy(saved,ram,sizeof ram);
    assert(!virtio_gpu_cursor_control(pci,core,request,n));
    store(request+40,8,4);store(request+4,1,4);
    assert(!virtio_gpu_cursor_control(pci,core,request,n)); /* cursor fence not supported */
    store(request+4,0,4);store(request+24,1,4);
    assert(!virtio_gpu_cursor_control(pci,core,request,n));
    store(request+24,0,4);store(request+44,64,4);
    assert(!virtio_gpu_cursor_control(pci,core,request,n));
    store(request+44,0,4);store(request+16,1,4);
    assert(!virtio_gpu_cursor_control(pci,core,request,n));
    store(request+16,0,4);
    assert(!virtio_gpu_cursor_control(pci,core,request,55));
    assert(!virtio_gpu_cursor_control(pci,core,request,57));
    store(request,0x999,4);assert(!virtio_gpu_cursor_control(pci,core,request,n));
    store(request,0x300,4);
    assert(!memcmp(saved,ram,sizeof ram)&&!level);
    store(request+40,0,4);finish_cursor(n);
    assert(virtio_gpu_2d_cursor_info(core,&ci)&&!ci.resource_id);
    assert(virtio_gpu_2d_unref(core,8));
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
    puts("VirtIO GPU control/cursor packets, DMA preflight, real resources, fences and INTx passed");
}

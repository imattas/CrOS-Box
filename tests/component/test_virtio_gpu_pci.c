#include "virtio_gpu_pci.h"
#include "legacy.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char ram[65536];
static struct legacy pic;
static unsigned resets,edges;
static bool reset_allowed=true;
static bool allow(void *p,uint64_t a,size_t n,bool w){(void)p;(void)a;(void)n;(void)w;return true;}
static bool place(void *p,uint64_t a,size_t n){(void)p;return a>=0xc0000000 && a<=0xc1000000 && n==4096;}
static void irq(void *p,bool level){(void)p;edges++;legacy_irq(&pic,10,level);}
static bool reset(void *p){(void)p;if(!reset_allowed)return false;resets++;return true;}
static bool config(void *p,unsigned o,unsigned n,bool w,uint64_t *v){
    (void)p;if(n!=4 || o%4 || o>=16)return false;
    if(w)return o==4 && *v==0; /* fixture has no pending config events */
    *v=o==8?1:0;return true;
}
static struct virtio_gpu_pci *d;
static uint64_t base=0xc0000000;
static uint32_t cr(unsigned o,unsigned n){uint32_t v;assert(virtio_gpu_pci_read(d,o,n,&v));return v;}
static void cw(unsigned o,unsigned n,uint32_t v){assert(virtio_gpu_pci_write(d,o,n,v));}
static uint64_t mr(unsigned o,unsigned n){uint64_t v=0;assert(virtio_gpu_pci_mmio(d,base+o,n,false,&v));return v;}
static void mw(unsigned o,unsigned n,uint64_t v){assert(virtio_gpu_pci_mmio(d,base+o,n,true,&v));}
static void put(unsigned a,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)ram[a+i]=(unsigned char)(v>>(8*i));}
int main(void){
    legacy_init(&pic);pic.elcr=1u<<10;pic.pic[0].mask=0xfb;pic.pic[1].mask=0xfb;
    d=virtio_gpu_pci_create((struct guest_memory){ram,sizeof(ram)},(uint32_t)base,10,allow,place,irq,config,reset,NULL);
    assert(d && cr(0,4)==0x10501af4 && cr(8,4)==0x03800001 && cr(0x3d,1)==1);
    unsigned cap=cr(0x34,1);unsigned seen=0;
    while(cap){assert(cr(cap,1)==9);unsigned type=cr(cap+3,1);assert(type>=1 && type<=5);seen|=1u<<type;cap=cr(cap+1,1);}
    assert(seen==0x3e && (cr(6,2)&0x10));
    cw(0x10,4,0xffffffff);assert(cr(0x10,4)==0xfffff000);cw(0x10,4,(uint32_t)base);
    uint64_t value=77;assert(!virtio_gpu_pci_mmio(d,base,4,false,&value) && value==77);
    cw(4,2,6);assert(mr(18,2)==2 && mr(0x308,4)==1);
    assert(!virtio_gpu_pci_mmio(d,base+0x80,4,false,&value));
    assert(!virtio_gpu_pci_mmio(d,base+4096,4,false,&value));
    assert(!virtio_gpu_pci_mmio(d,base+1,4,false,&value));
    assert(!virtio_gpu_pci_mmio(d,base+20,2,false,&value));
    assert(!virtio_gpu_pci_mmio(d,base+0x300,8,false,&value));
    assert(!virtio_gpu_pci_mmio(d,base,4,false,(uint64_t *)(ram+100)));
    assert(!virtio_gpu_pci_write(d,4,2,7));assert(cr(4,2)==6);
    assert(!virtio_gpu_pci_write(d,0x10,4,0xd0000000));assert(cr(0x10,4)==base);
    cw(0x10,4,0xc1000000);base=0xc1000000;assert(mr(18,2)==2);
    assert(!virtio_gpu_pci_mmio(d,0xc0000000,4,false,&value));
    /* Required PCI_CFG access reaches same register even with MMIO disabled. */
    cw(4,2,0);cw(0x88,1,0);cw(0x8c,4,20);cw(0x90,4,1);cw(0x94,1,1);
    assert(cr(0x94,1)==1);cw(4,2,6);assert(mr(20,1)==1);
    mw(20,1,3);mw(8,4,1);mw(12,4,1);mw(20,1,11);
    mw(24,2,8);mw(32,4,0);mw(36,4,0);mw(40,4,512);mw(44,4,0);mw(48,4,1024);mw(52,4,0);mw(28,2,1);mw(20,1,15);
    put(0,8192,8);put(8,4,4);put(12,2,2);put(516,0,2);put(514,1,2);
    mw(0x100,2,0);mw(0x100,2,0);
    assert(virtio_gpu_pci_hint(d)==0 && virtio_gpu_pci_hint(d)==-1);
    char req[1];size_t nr,nw;
    cw(4,2,2);assert(virtio_gpu_pci_take(d,0,req,1,&nr,&nw)==-1);cw(4,2,6);
    assert(virtio_gpu_pci_take(d,0,req,1,&nr,&nw)==1 && nr==0 && nw==4);
    assert(legacy_pending(&pic)==-1 && !(cr(6,2)&8));
    assert(virtio_gpu_pci_finish(d,0,"REAL",4));assert(!memcmp(ram+8192,"REAL",4));
    assert(legacy_pending(&pic)==0x72 && (cr(6,2)&8));
    cw(4,2,0x406);assert(legacy_pending(&pic)==-1 && (cr(6,2)&8));
    cw(4,2,6);assert(legacy_ack(&pic)==0x72);
    cw(0x8c,4,0x200);assert(cr(0x94,1)==1);assert(!(cr(6,2)&8));
    legacy_write(&pic,0xa0,0x20,0);legacy_write(&pic,0x20,0x20,0);assert(legacy_pending(&pic)==-1);
    put(518,0,2);put(514,2,2);assert(virtio_gpu_pci_take(d,0,req,1,&nr,&nw)==1);
    assert(virtio_gpu_pci_finish(d,0,"NEXT",4) && legacy_pending(&pic)==0x72);
    reset_allowed=false;value=0;assert(!virtio_gpu_pci_mmio(d,base+20,1,true,&value));assert(mr(20,1)==15);
    mw(0x100,2,0);reset_allowed=true;mw(20,1,0);
    assert(virtio_gpu_pci_hint(d)==-1);
    assert(resets==1 && legacy_pending(&pic)==-1 && mr(28,2)==0);
    assert(cr(4,2)==6 && cr(0x10,4)==base); /* VirtIO reset retains PCI state */
    cw(0x88,1,1);uint32_t out=999;assert(!virtio_gpu_pci_read(d,0x94,1,&out) && out==999);
    cw(0x88,1,0);cw(0x8c,4,0x80);assert(!virtio_gpu_pci_read(d,0x94,1,&out));
    cw(0x8c,4,20);cw(0x90,4,3);assert(!virtio_gpu_pci_read(d,0x94,1,&out));
    cw(0x90,4,4);cw(0x8c,4,1);assert(!virtio_gpu_pci_read(d,0x94,4,&out));
    cw(0x8c,4,0x308);assert(cr(0x94,4)==1); /* same device config callback */
    cw(0x90,4,1);cw(0x8c,4,20);cw(0x94,4,1);assert(mr(20,1)==1);
    assert(cr(0x94,4)==1); /* wider PCI access transfers configured one-byte field */
    cw(0x40,4,0);assert(cr(0x40,4)==0x01105009); /* capability header is RO */
    cw(0,4,0);assert(cr(0,4)==0x10501af4);assert(edges>=6);
    /* A real display/EDID change publishes config-generation and ISR bit 1. */
    assert(virtio_gpu_pci_config_change(d));
    assert(mr(21,1)==1 && (cr(6,2)&8));
    assert(mr(0x300,4)==1);
    mw(0x304,4,1);assert(mr(0x300,4)==0);
    mw(0x304,4,0);assert(mr(0x300,4)==0);
    assert(mr(0x200,1)==2);
    reset_allowed=false;
    assert(!virtio_gpu_pci_system_reset(d));
    assert(cr(4,2)==6 && mr(20,1)==1);
    reset_allowed=true;
    assert(virtio_gpu_pci_system_reset(d));
    base=0xc0000000;
    assert(resets==2 && cr(4,2)==0 && cr(0x10,4)==base);
    value=123;assert(!virtio_gpu_pci_mmio(d,base+20,1,false,&value) && value==123);
    cw(4,2,6);
    assert(mr(20,1)==0 && mr(22,2)==0 && mr(24,2)==256 && mr(28,2)==0);
    assert(mr(21,1)==0 && virtio_gpu_pci_hint(d)==-1);
    virtio_gpu_pci_destroy(d);
    puts("VirtIO PCI capabilities, BAR, indirect access, DMA gating and real PIC routing passed");
}

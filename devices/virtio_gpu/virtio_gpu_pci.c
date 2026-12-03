#include "virtio_gpu_pci.h"
#include "pci_memory_bar.h"
#include <stdlib.h>
#include <string.h>
struct virtio_gpu_pci {
    struct guest_memory mem;
    struct virtio_common *common;
    struct pci_memory_bar bar;
    virtio_pci_place place;
    virtio_pci_irq irq;
    virtio_gpu_config config;
    virtio_gpu_reset reset;
    void *ctx;
    uint16_t command;
    uint8_t line,initial_line,cache_line,indirect_bar,data[4];
    uint32_t indirect_offset,indirect_length;
    uint32_t initial_bar;
    uint32_t events_read;
    bool level;
    unsigned hints;
};
static bool overlap(uintptr_t a,size_t n,uintptr_t b,size_t m){return n && m && (a<=b?b-a<n:a-b<m);}
static bool host_ok(struct virtio_gpu_pci *d,const void *p,size_t n){
    uintptr_t a=(uintptr_t)p;
    return (!n || (p && n<=UINTPTR_MAX-a)) && !overlap(a,n,(uintptr_t)d,sizeof(*d)) &&
        !overlap(a,n,(uintptr_t)d->mem.data,d->mem.size);
}
static void irq_update(struct virtio_gpu_pci *d){
    bool level=virtio_common_irq(d->common,(d->command&0x400)!=0);
    if(level!=d->level){d->level=level;d->irq(d->ctx,level);}
}
struct virtio_gpu_pci *virtio_gpu_pci_create(struct guest_memory mem,uint32_t bar,uint8_t line,
        virtio_dma_allow allow,virtio_pci_place place,virtio_pci_irq irq,
        virtio_gpu_config config,virtio_gpu_reset reset,void *ctx){
    if(!place || !irq || !config || !reset || !place(ctx,bar,4096))return NULL;
    struct virtio_gpu_pci *d=calloc(1,sizeof(*d));if(!d)return NULL;
    if(!pci_memory_bar_init(&d->bar,4096,bar,false,false) ||
       !(d->common=virtio_common_create_with_features(mem,allow,ctx,
           (UINT64_C(1)<<1)|(UINT64_C(1)<<32)))){free(d);return NULL;}
    d->mem=mem;d->place=place;d->irq=irq;d->config=config;d->reset=reset;d->ctx=ctx;
    d->line=d->initial_line=line;d->initial_bar=bar;
    return d;
}
void virtio_gpu_pci_destroy(struct virtio_gpu_pci *d){
    if(d){if(d->level)d->irq(d->ctx,false);virtio_common_destroy(d->common);free(d);}
}
bool virtio_gpu_pci_system_reset(struct virtio_gpu_pci *d){
    if(!d || !d->reset(d->ctx))return false;
    if(d->level)d->irq(d->ctx,false);
    d->level=false;virtio_common_reset_state(d->common);
    if(!pci_memory_bar_init(&d->bar,d->bar.size,d->initial_bar,false,false))return false;
    d->command=0;d->line=d->initial_line;d->cache_line=0;
    d->indirect_bar=0;memset(d->data,0,sizeof d->data);
    d->indirect_offset=0;d->indirect_length=0;
    d->events_read=0;d->hints=0;
    return true;
}
static void store(uint8_t *p,uint32_t v,unsigned n){for(unsigned i=0;i<n;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint32_t load(const uint8_t *p,unsigned n){uint32_t v=0;for(unsigned i=0;i<n;i++)v|=(uint32_t)p[i]<<(8*i);return v;}
static bool valid(unsigned o,unsigned n){return (n==1 || n==2 || n==4) && !(o&(n-1)) && o<=256-n;}
static void cap(uint8_t *c,unsigned at,unsigned next,unsigned length,unsigned type,unsigned offset,unsigned size){
    c[at]=9;c[at+1]=(uint8_t)next;c[at+2]=(uint8_t)length;c[at+3]=(uint8_t)type;
    store(c+at+8,offset,4);store(c+at+12,size,4);
}
static void snapshot(struct virtio_gpu_pci *d,uint8_t c[256]){
    memset(c,0,256);store(c,0x10501af4,4);store(c+4,d->command,2);
    store(c+6,0x10|(virtio_common_irq(d->common,false)?8:0),2);
    store(c+8,0x03800001,4);c[12]=d->cache_line;store(c+16,(uint32_t)d->bar.base,4);
    store(c+0x2c,0x00101af4,4);c[0x34]=0x40;c[0x3c]=d->line;c[0x3d]=1;
    cap(c,0x40,0x50,16,1,0,56);cap(c,0x50,0x64,20,2,0x100,4);store(c+0x60,2,4);
    cap(c,0x64,0x74,16,3,0x200,1);cap(c,0x74,0x84,16,4,0x300,16);
    cap(c,0x84,0,20,5,d->indirect_offset,d->indirect_length);c[0x88]=d->indirect_bar;
    memcpy(c+0x94,d->data,4);
}
static bool region(struct virtio_gpu_pci *d,uint64_t o,unsigned n,bool w,uint64_t *v){
    bool ok=false;
    if(o<56 && n<=56-o){
        if(w && o==20 && n==1 && *v==0 && !d->reset(d->ctx))return false;
        ok=w?virtio_common_write(d->common,(unsigned)o,n,*v):virtio_common_read(d->common,(unsigned)o,n,v);
        if(ok && w && o==20 && n==1 && *v==0)d->hints=0;
    }else if(o>=0x100 && o<0x104 && n<=0x104-o){
        ok=w && virtio_common_notify(d->common,(unsigned)o-0x100,n,*v);
        if(ok)d->hints|=1u<<(unsigned)*v;
    }else if(o==0x200 && n==1 && !w){
        uint8_t isr=0;ok=virtio_common_isr_read(d->common,1,&isr);if(ok)*v=isr;
    }else if(o>=0x300 && o<0x310 && n<=0x310-o){
        unsigned co=(unsigned)o-0x300;
        if(co==0 && n==4) {
            if(w)return false;
            *v=d->events_read;ok=true;
        } else if(co==4 && n==4) {
            if(!w || (*v&~UINT32_C(1)))return false;
            d->events_read&=~(uint32_t)*v;ok=true;
        } else ok=d->config(d->ctx,co,n,w,v);
    }
    if(ok)irq_update(d);return ok;
}
bool virtio_gpu_pci_mmio(struct virtio_gpu_pci *d,uint64_t address,unsigned n,bool w,uint64_t *v){
    uint64_t o;
    if(!d || !host_ok(d,v,sizeof(*v)) || (n!=1 && n!=2 && n!=4 && n!=8) ||
       (address&(n-1)) || !pci_memory_bar_translate(&d->bar,(d->command&2)!=0,address,n,&o))return false;
    uint64_t local=w?*v:0;
    if(w && n<8 && local>>(8*n))return false;
    if(!region(d,o,n,w,&local))return false;
    if(!w)*v=local;return true;
}
static bool indirect(struct virtio_gpu_pci *d,unsigned o,unsigned n,bool w,uint32_t *v){
    unsigned length=d->indirect_length;
    if(d->indirect_bar!=0 || (length!=1 && length!=2 && length!=4) ||
       (d->indirect_offset&(length-1)))return false;
    uint8_t data[4];memcpy(data,d->data,4);
    if(w)store(data+o-0x94,*v,n);
    uint64_t local=load(data,length);
    if(!region(d,d->indirect_offset,length,w,&local))return false;
    if(!w){store(data,(uint32_t)local,length);*v=load(data+o-0x94,n);}
    memcpy(d->data,data,4);return true;
}
bool virtio_gpu_pci_read(struct virtio_gpu_pci *d,unsigned o,unsigned n,uint32_t *v){
    if(!d || !valid(o,n) || !host_ok(d,v,sizeof(*v)))return false;
    uint32_t local=0;
    if(o>=0x94 && o<0x98){if(!indirect(d,o,n,false,&local))return false;}
    else {uint8_t c[256];snapshot(d,c);local=load(c+o,n);}
    *v=local;return true;
}
bool virtio_gpu_pci_write(struct virtio_gpu_pci *d,unsigned o,unsigned n,uint32_t v){
    if(!d || !valid(o,n) || (n<4 && v>>(8*n)))return false;
    if(o>=0x94 && o<0x98)return indirect(d,o,n,true,&v);
    if(o>=0x10 && o<0x14){
        struct pci_memory_bar next=d->bar;
        if(!pci_memory_bar_write(&next,o-0x10,n,v) ||
           ((d->command&2) && !d->place(d->ctx,next.base,4096)))return false;
        d->bar=next;return true;
    }
    uint8_t c[256];snapshot(d,c);store(c+o,v,n);
    if(o==4 || o==5){
        uint16_t command=(uint16_t)load(c+4,2);
        if((command&~0x406) || ((command&2) && !d->place(d->ctx,d->bar.base,4096)))return false;
        d->command=command;irq_update(d);
    }
    /* PCI RO/status-with-no-errors/absent BAR fields ignore writes. */
    if(o<=12 && o+n>12)d->cache_line=c[12];
    if(o<=0x3c && o+n>0x3c)d->line=c[0x3c];
    if(o<=0x88 && o+n>0x88)d->indirect_bar=c[0x88];
    if(o>=0x8c && o<0x90)d->indirect_offset=load(c+0x8c,4);
    if(o>=0x90 && o<0x94)d->indirect_length=load(c+0x90,4);
    return true;
}
int virtio_gpu_pci_take(struct virtio_gpu_pci *d,unsigned i,void *out,size_t cap,size_t *nr,size_t *nw){
    if(!d || !host_ok(d,out,cap) || !host_ok(d,nr,sizeof(*nr)) || !host_ok(d,nw,sizeof(*nw)))return -1;
    return virtio_common_take(d->common,i,(d->command&4)!=0,out,cap,nr,nw);
}
bool virtio_gpu_pci_finish(struct virtio_gpu_pci *d,unsigned i,const void *p,size_t n){
    return virtio_gpu_pci_finish_apply(d,i,p,n,NULL,NULL);
}
bool virtio_gpu_pci_finish_apply(struct virtio_gpu_pci *d,unsigned i,const void *p,size_t n,virtio_apply apply,void *ctx){
    if(!d || !host_ok(d,p,n) || !virtio_common_finish_apply(d->common,i,(d->command&4)!=0,p,n,apply,ctx))return false;
    irq_update(d);return true;
}
bool virtio_gpu_pci_payload_allowed(struct virtio_gpu_pci *d,uint64_t a,size_t n,bool write){
    return d && (d->command&4) && virtio_common_payload_allowed(d->common,a,n,write);
}
bool virtio_gpu_pci_config_change(struct virtio_gpu_pci *d) {
    if(!d || !virtio_common_config_change(d->common))return false;
    d->events_read|=1u; /* VIRTIO_GPU_EVENT_DISPLAY */
    irq_update(d);
    return true;
}
bool virtio_gpu_pci_feature_enabled(const struct virtio_gpu_pci *d,unsigned bit) {
    return d && virtio_common_feature_enabled(d->common,bit);
}
int virtio_gpu_pci_hint(struct virtio_gpu_pci *d){
    if(!d || !d->hints)return -1;
    unsigned i=(d->hints&1)?0:1;d->hints&=~(1u<<i);return (int)i;
}

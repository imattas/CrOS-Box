#include "virtio_common.h"
#include <stdlib.h>
#include <string.h>
#define VERSION_1 (UINT64_C(1)<<32)
struct queue_state {
    struct virtio_common *owner;
    struct virtio_split *ring;
    uint64_t address[3];
    unsigned size,index;
};
struct virtio_common {
    struct guest_memory mem;
    virtio_dma_allow allow;
    void *ctx;
    uint32_t device_select,driver_select;
    uint64_t features;
    uint64_t device_features;
    uint16_t selected;
    uint8_t status,isr,config_generation;
    struct queue_state queues[2];
};
static bool overlap(uint64_t a,uint64_t n,uint64_t b,uint64_t m) {
    return n && m && (a<=b ? b-a<n : a-b<m);
}
static size_t area(const struct queue_state *q,unsigned i) {
    return i==0?16*q->size:i==1?4+2*q->size:4+8*q->size;
}
static bool host_ok(const struct virtio_common *d,const void *p,size_t n) {
    uintptr_t a=(uintptr_t)p;
    return (!n || (p && n<=UINTPTR_MAX-a)) &&
        !overlap(a,n,(uintptr_t)d,sizeof(*d)) &&
        !overlap(a,n,(uintptr_t)d->mem.data,d->mem.size);
}
static bool policy(void *ctx,uint64_t a,size_t n,bool write) {
    struct queue_state *q=ctx;
    struct queue_state *other=&q->owner->queues[q->index^1];
    if(other->ring) for(unsigned i=0;i<3;i++)
        if(overlap(a,n,other->address[i],area(other,i))) return false;
    return q->owner->allow(q->owner->ctx,a,n,write);
}
static void reset(struct virtio_common *d) {
    for(unsigned i=0;i<2;i++) {
        virtio_split_destroy(d->queues[i].ring);
        memset(&d->queues[i],0,sizeof(d->queues[i]));
        d->queues[i].owner=d;d->queues[i].index=i;d->queues[i].size=256;
    }
    d->device_select=0;d->driver_select=0;d->features=0;
    d->selected=0;d->status=0;d->isr=0;d->config_generation=0;
}
struct virtio_common *virtio_common_create_with_features(struct guest_memory mem,virtio_dma_allow allow,void *ctx,uint64_t device_features) {
    if(!allow || !mem.data || !mem.size || mem.size>UINTPTR_MAX-(uintptr_t)mem.data) return NULL;
    struct virtio_common *d=calloc(1,sizeof(*d));if(!d)return NULL;
    d->mem=mem;d->allow=allow;d->ctx=ctx;d->device_features=device_features;reset(d);return d;
}
struct virtio_common *virtio_common_create(struct guest_memory mem,virtio_dma_allow allow,void *ctx) {
    return virtio_common_create_with_features(mem,allow,ctx,VERSION_1);
}
void virtio_common_destroy(struct virtio_common *d) {if(d){reset(d);free(d);}}
void virtio_common_reset_state(struct virtio_common *d) {if(d)reset(d);}
static bool field(unsigned o,unsigned n) {
    if(o>=32 && o<56) return (n==8 && !(o&7)) || (n==4 && !(o&3));
    switch(o) {
    case 0:case 4:case 8:case 12:return n==4;
    case 16:case 18:case 22:case 24:case 26:case 28:case 30:return n==2;
    case 20:case 21:return n==1;
    default:return false;
    }
}
bool virtio_common_read(struct virtio_common *d,unsigned o,unsigned n,uint64_t *out) {
    if(!d || !field(o,n) || !host_ok(d,out,sizeof(*out)))return false;
    struct queue_state *q=d->selected<2?&d->queues[d->selected]:NULL;
    uint64_t v=0;
    switch(o) {
    case 0:v=d->device_select;break;
    case 4:v=d->device_select<2?(uint32_t)(d->device_features>>(32*d->device_select)):0;break;
    case 8:v=d->driver_select;break;
    case 12:v=d->driver_select<2?(uint32_t)(d->features>>(32*d->driver_select)):0;break;
    case 16:v=65535;break;
    case 18:v=2;break;
    case 20:v=d->status;break;
    case 21:v=d->config_generation;break;
    case 22:v=d->selected;break;
    case 24:v=q?q->size:0;break;
    case 26:v=65535;break;
    case 28:v=q && q->ring;break;
    case 30:v=q?q->index:0;break;
    default:
        if(q) {v=q->address[(o-32)/8];if(n==4)v=(uint32_t)(v>>((o&4)?32:0));}
    }
    *out=v;return true;
}
bool virtio_common_write(struct virtio_common *d,unsigned o,unsigned n,uint64_t v) {
    if(!d || !field(o,n) || (n<8 && v>>(8*n)))return false;
    if(o==20) {
        if(!v){reset(d);return true;}
        if((v&~UINT64_C(0x8f)) || (d->status&~v) ||
           ((v&2) && !(d->status&1)) || ((v&8) && !(d->status&2)) ||
           ((v&4) && !(d->status&8)))return false;
        if((v&8) && !(d->status&8) &&
           (!(d->features&VERSION_1) || (d->features&~d->device_features)))
            v&=~UINT64_C(8);
        d->status=(uint8_t)v;return true;
    }
    if(o==0){d->device_select=(uint32_t)v;return true;}
    if(o==8){d->driver_select=(uint32_t)v;return true;}
    if(o==22){d->selected=(uint16_t)v;return true;}
    if(o==12) {
        if((d->status&0x8b)!=3)return false;
        if(d->driver_select>=2)return !v;
        unsigned shift=32*d->driver_select;
        d->features=(d->features&~(UINT64_C(0xffffffff)<<shift))|(v<<shift);return true;
    }
    if(o==16)return v==65535;
    if(d->selected>=2 || !(d->status&8) || (d->status&128))return false;
    struct queue_state *q=&d->queues[d->selected];
    if(o==26)return v==65535;
    if(q->ring)return false;
    if(o==24) {if(!v || v>256 || (v&(v-1)))return false;q->size=(unsigned)v;return true;}
    if(o>=32) {
        uint64_t *a=&q->address[(o-32)/8];
        if(n==8)*a=v;
        else {unsigned shift=(o&4)?32:0;*a=(*a&~(UINT64_C(0xffffffff)<<shift))|(v<<shift);}
        return true;
    }
    if(o==28 && v==1) {
        q->ring=virtio_split_create(d->mem,q->size,q->address[0],q->address[1],q->address[2],policy,q);
        return q->ring!=NULL;
    }
    return false;
}
static bool live(const struct virtio_common *d,unsigned i) {
    return d && i<2 && d->status==15 && d->queues[i].ring;
}
bool virtio_common_notify(struct virtio_common *d,unsigned o,unsigned n,uint64_t v) {
    return n==2 && o<4 && !(o&1) && v==o/2 && live(d,(unsigned)v);
}
int virtio_common_take(struct virtio_common *d,unsigned i,bool master,
        void *out,size_t cap,size_t *nr,size_t *nw) {
    if(!master || !live(d,i) || !host_ok(d,out,cap) ||
       !host_ok(d,nr,sizeof(*nr)) || !host_ok(d,nw,sizeof(*nw)))return -1;
    return virtio_split_take(d->queues[i].ring,out,cap,nr,nw);
}
bool virtio_common_finish(struct virtio_common *d,unsigned i,bool master,const void *p,size_t n) {
    return virtio_common_finish_apply(d,i,master,p,n,NULL,NULL);
}
bool virtio_common_finish_apply(struct virtio_common *d,unsigned i,bool master,const void *p,size_t n,virtio_apply apply,void *ctx) {
    if(!master || !live(d,i) || !host_ok(d,p,n))return false;
    bool notify=false;
    if(!virtio_split_finish_apply(d->queues[i].ring,p,n,&notify,apply,ctx))return false;
    if(notify)d->isr|=1;
    return true;
}
bool virtio_common_payload_allowed(struct virtio_common *d,uint64_t a,size_t n,bool write) {
    if(!d || d->status!=15 || a>d->mem.size || n>d->mem.size-a)return false;
    for(unsigned q=0;q<2;q++)if(d->queues[q].ring)for(unsigned i=0;i<3;i++)
        if(overlap(a,n,d->queues[q].address[i],area(&d->queues[q],i)))return false;
    return !n || d->allow(d->ctx,a,n,write);
}
bool virtio_common_isr_read(struct virtio_common *d,unsigned n,uint8_t *v) {
    if(!d || n!=1 || !host_ok(d,v,sizeof(*v)))return false;
    *v=d->isr;d->isr=0;return true;
}
bool virtio_common_irq(const struct virtio_common *d,bool masked) {return d && d->isr && !masked;}
bool virtio_common_config_change(struct virtio_common *d) {
    if(!d)return false;
    d->config_generation++;
    if(!d->config_generation)d->config_generation=1;
    d->isr|=2;
    return true;
}
uint8_t virtio_common_config_generation(const struct virtio_common *d) {
    return d?d->config_generation:0;
}
bool virtio_common_feature_enabled(const struct virtio_common *d,unsigned bit) {
    return d && bit<64 && (d->features&(UINT64_C(1)<<bit))!=0;
}
uint64_t virtio_common_driver_features(const struct virtio_common *d) {
    return d ? d->features : 0;
}
uint8_t virtio_common_status(const struct virtio_common *d) {
    return d ? d->status : 0;
}

#include "virtio_split.h"
#include <stdlib.h>
#include <string.h>
#define LIMIT 65536u
struct span { uint64_t addr; size_t len; bool write; };
struct virtio_split {
    struct guest_memory mem;
    virtio_dma_allow allow;
    void *ctx;
    uint64_t desc,avail,used;
    unsigned size;
    uint16_t consumed,produced,head;
    bool pending;
    unsigned count;
    size_t writable;
    struct span spans[256];
};
static bool overlap(uint64_t a,uint64_t n,uint64_t b,uint64_t m) {
    return n && m && (a<=b ? b-a<n : a-b<m);
}
static bool host_ok(const struct virtio_split *q,const void *p,size_t n) {
    uintptr_t a=(uintptr_t)p;
    return (!n || (p && n<=UINTPTR_MAX-a)) &&
        !overlap(a,n,(uintptr_t)q,sizeof(*q)) &&
        !overlap(a,n,(uintptr_t)q->mem.data,q->mem.size);
}
static bool dma(struct virtio_split *q,uint64_t a,size_t n,bool w) {
    return a<=q->mem.size && n<=q->mem.size-a &&
        (!n || q->allow(q->ctx,a,n,w));
}
static uint64_t load(const unsigned char *p,unsigned n) {
    uint64_t v=0;for(unsigned i=0;i<n;i++) v|=(uint64_t)p[i]<<(8*i);return v;
}
static void store(unsigned char *p,uint64_t v,unsigned n) {
    for(unsigned i=0;i<n;i++) p[i]=(unsigned char)(v>>(8*i));
}
static bool metadata(struct virtio_split *q,uint64_t a,size_t n) {
    return overlap(a,n,q->desc,16*q->size) ||
        overlap(a,n,q->avail,4+2*q->size) || overlap(a,n,q->used,4+8*q->size);
}
struct virtio_split *virtio_split_create(struct guest_memory mem,unsigned size,
        uint64_t desc,uint64_t avail,uint64_t used,virtio_dma_allow allow,void *ctx) {
    if(!mem.data || !mem.size || mem.size>UINTPTR_MAX-(uintptr_t)mem.data ||
       !allow || !size || size>256 || (size&(size-1)) ||
       (desc&15) || (avail&1) || (used&3) ||
       overlap(desc,16*size,avail,4+2*size) ||
       overlap(desc,16*size,used,4+8*size) ||
       overlap(avail,4+2*size,used,4+8*size)) return NULL;
    struct virtio_split *q=calloc(1,sizeof(*q));if(!q) return NULL;
    q->mem=mem;q->size=size;q->desc=desc;q->avail=avail;q->used=used;
    q->allow=allow;q->ctx=ctx;
    if(!dma(q,desc,16*size,false) || !dma(q,avail,4+2*size,false) ||
       !dma(q,used,4+8*size,true)) {free(q);return NULL;}
    return q;
}
void virtio_split_destroy(struct virtio_split *q) {free(q);}
int virtio_split_take(struct virtio_split *q,void *out,size_t cap,size_t *nr,size_t *nw) {
    if(!q || q->pending || !host_ok(q,out,cap) || !host_ok(q,nr,sizeof(*nr)) ||
       !host_ok(q,nw,sizeof(*nw)) || overlap((uintptr_t)nr,sizeof(*nr),(uintptr_t)nw,sizeof(*nw)) ||
       overlap((uintptr_t)out,cap,(uintptr_t)nr,sizeof(*nr)) ||
       overlap((uintptr_t)out,cap,(uintptr_t)nw,sizeof(*nw)) ||
       !dma(q,q->avail,4+2*q->size,false)) return -1;
    unsigned char *ram=q->mem.data;
    uint16_t available=(uint16_t)load(ram+q->avail+2,2);
    unsigned count=(uint16_t)(available-q->consumed);
    if(!count) return 0;
    if(count>q->size || load(ram+q->avail,2)>1) return -1;
    unsigned head=(unsigned)load(ram+q->avail+4+2*(q->consumed%q->size),2), idx=head;
    bool seen[256]={false},writing=false;
    struct span spans[256];unsigned n=0;size_t reads=0,writes=0;
    for(;;) {
        if(idx>=q->size || seen[idx] || !dma(q,q->desc+16*idx,16,false)) return -1;
        seen[idx]=true;
        const unsigned char *d=ram+q->desc+16*idx;
        uint64_t a=load(d,8);size_t len=(size_t)load(d+8,4);
        unsigned flags=(unsigned)load(d+12,2);
        bool w=(flags&2)!=0;
        if((flags&~3u) || (writing && !w) || !dma(q,a,len,w) || metadata(q,a,len)) return -1;
        size_t *total=w?&writes:&reads;
        if(len>LIMIT-*total) return -1;
        *total+=len;writing|=w;
        spans[n++]=(struct span){a,len,w};
        if(!(flags&1)) break;
        idx=(unsigned)load(d+14,2);
    }
    if(reads>cap) return -1;
    size_t offset=0;
    for(unsigned i=0;i<n;i++) if(!spans[i].write && spans[i].len) {
        memcpy((unsigned char *)out+offset,ram+spans[i].addr,spans[i].len);
        offset+=spans[i].len;
    }
    memcpy(q->spans,spans,n*sizeof(*spans));q->count=n;q->writable=writes;
    q->head=(uint16_t)head;q->pending=true;*nr=reads;*nw=writes;return 1;
}
bool virtio_split_finish(struct virtio_split *q,const void *response,size_t len,bool *notify) {
    return virtio_split_finish_apply(q,response,len,notify,NULL,NULL);
}
bool virtio_split_finish_apply(struct virtio_split *q,const void *response,size_t len,bool *notify,virtio_apply apply,void *ctx) {
    if(!q || !q->pending || len>q->writable || !host_ok(q,response,len) ||
       !host_ok(q,notify,sizeof(*notify)) ||
       overlap((uintptr_t)response,len,(uintptr_t)notify,sizeof(*notify)) ||
       !dma(q,q->avail,2,false)) return false;
    unsigned char *ram=q->mem.data;
    uint64_t flags=load(ram+q->avail,2);
    uint64_t slot=q->used+4+8*(q->produced%q->size);
    if(flags>1 || !dma(q,slot,8,true) || !dma(q,q->used+2,2,true)) return false;
    size_t remaining=len;
    for(unsigned i=0;i<q->count;i++) if(q->spans[i].write) {
        size_t n=q->spans[i].len<remaining?q->spans[i].len:remaining;
        if(!dma(q,q->spans[i].addr,n,true)) return false;
        remaining-=n;
    }
    if(apply && !apply(ctx))return false;
    /* Entire operation is serialized against guest execution. No fallible
     * operation remains after preflight; used.idx is published last. */
    remaining=len;size_t offset=0;
    for(unsigned i=0;i<q->count;i++) if(q->spans[i].write) {
        size_t n=q->spans[i].len<remaining?q->spans[i].len:remaining;
        if(n) memcpy(ram+q->spans[i].addr,(const unsigned char *)response+offset,n);
        remaining-=n;offset+=n;
    }
    store(ram+slot,q->head,4);store(ram+slot+4,len,4);
    q->produced++;store(ram+q->used+2,q->produced,2);
    q->consumed++;q->pending=false;*notify=!(flags&1);return true;
}

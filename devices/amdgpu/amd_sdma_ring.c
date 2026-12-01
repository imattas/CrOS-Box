#include "amd_sdma_ring.h"
#include <stdlib.h>
struct guarded { struct amd_sdma *executor; const struct amd_sdma_ring *ring; };
static bool overlap(uint64_t a,uint64_t n,uint64_t b,uint64_t m) {
    return a<=b?b-a<n:a-b<m;
}
static bool read_data(void *ctx,uint64_t a,void *out,size_t n) {
    struct guarded *g=ctx;
    return g->executor->read(g->executor->context,a,out,n);
}
static bool write_data(void *ctx,uint64_t a,const void *in,size_t n) {
    struct guarded *g=ctx;
    if(overlap(a,n,g->ring->base,g->ring->bytes) ||
       (g->ring->writeback_enabled && overlap(a,n,g->ring->writeback,8)))return false;
    return g->executor->write(g->executor->context,a,in,n);
}
static enum amd_sdma_status stop(struct amd_sdma *d,enum amd_sdma_status status) {
    d->stopped=true;return status;
}
enum amd_sdma_status amd_sdma_ring_run_policy(struct amd_sdma *d,struct amd_sdma_ring *r,bool indirect_enabled) {
    if(!d)return AMD_SDMA_CONFIG;
    if(d->stopped)return AMD_SDMA_STOPPED;
    if(!r || !d->read || !d->write || (r->base&255) || r->bytes<4 ||
       (r->bytes&(r->bytes-1)) || r->bytes-1>UINT64_MAX-r->base ||
       ((r->rptr|r->wptr)&3) || r->wptr-r->rptr>r->bytes ||
       (r->writeback_enabled && ((r->writeback&3) || r->writeback>UINT64_MAX-7 ||
                                overlap(r->writeback,8,r->base,r->bytes))))
        return stop(d,AMD_SDMA_CONFIG);
    uint64_t pending=r->wptr-r->rptr;
    if(!pending)return d->poll.active?stop(d,AMD_SDMA_CONFIG):AMD_SDMA_OK;
    if(pending>SIZE_MAX)return stop(d,AMD_SDMA_RESOURCE);
    uint8_t *snapshot=malloc((size_t)pending);
    if(!snapshot)return stop(d,AMD_SDMA_RESOURCE);
    size_t fetched=0;
    while(fetched<(size_t)pending) {
        uint64_t offset=(r->rptr+fetched)&(r->bytes-1),a=r->base+offset;
        size_t chunk=4096-(size_t)(a&4095);
        if(chunk>r->bytes-offset)chunk=(size_t)(r->bytes-offset);
        if(chunk>(size_t)pending-fetched)chunk=(size_t)pending-fetched;
        if(!d->read(d->context,a,snapshot+fetched,chunk)) {
            free(snapshot);return stop(d,AMD_SDMA_MEMORY);
        }
        fetched+=chunk;
    }
    struct guarded guard={d,r};
    struct amd_sdma execution=*d;
    execution.context=&guard;execution.read=read_data;execution.write=write_data;
    size_t completed=0;
    enum amd_sdma_status result=amd_sdma_execute_policy(&execution,snapshot,(size_t)pending,r->rptr,indirect_enabled,&completed);
    free(snapshot);
    r->rptr+=completed;d->stopped=execution.stopped;d->poll=execution.poll;
    if(completed && r->writeback_enabled) {
        uint8_t bytes[8];
        for(unsigned i=0;i<8;i++)bytes[i]=(uint8_t)(r->rptr>>(8*i));
        /* WB address is only four-byte aligned in the published driver. */
        for(unsigned i=0;i<8;i+=4)
            if(!d->write(d->context,r->writeback+i,bytes+i,4))return stop(d,AMD_SDMA_MEMORY);
    }
    return result;
}
enum amd_sdma_status amd_sdma_ring_run(struct amd_sdma *d,struct amd_sdma_ring *r) {
    return amd_sdma_ring_run_policy(d,r,true);
}

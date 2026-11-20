#include "amd_ih_transport.h"
#include <string.h>
/* Original vega10_ih/amdgpu_ih: byte pointers, 32-byte vectors, power-of-two
 * ring and 48-bit addresses. AMD's published gem5 IH sequences vector DMA,
 * WPTR DMA, then notification. No gem5 placeholder metadata is used. */
static bool valid(const struct amd_ih_transport *t) {
    const uint64_t limit=UINT64_C(1)<<48;
    if(!t || !t->write || !t->deliver || (t->base&255) ||
       t->bytes<64 || (t->bytes&(t->bytes-1)) ||
       t->base>=limit || t->bytes>limit-t->base ||
       (t->writeback&3) || t->writeback>limit-4 ||
       ((t->rptr|t->wptr)&31) || t->rptr>=t->bytes || t->wptr>=t->bytes)return false;
    return t->writeback>=t->base ? t->writeback-t->base>=t->bytes :
                                 t->base-t->writeback>=4;
}
bool amd_ih_transport_init(struct amd_ih_transport *out,uint64_t base,uint32_t bytes,
    uint64_t writeback,uint32_t rptr,uint32_t wptr,void *ctx,
    bool (*write)(void *,uint64_t,const void *,size_t),bool (*deliver)(void *)) {
    struct amd_ih_transport t={.base=base,.bytes=bytes,.writeback=writeback,
        .rptr=rptr,.wptr=wptr,.context=ctx,.write=write,.deliver=deliver};
    if(!out || !valid(&t))return false;
    *out=t;return true;
}
static enum amd_ih_result stop(struct amd_ih_transport *t,enum amd_ih_result r) {
    if(t)t->stopped=true;return r;
}
enum amd_ih_result amd_ih_transport_publish(struct amd_ih_transport *t,
    const uint8_t event[32],bool authorization) {
    if(t && t->stopped)return AMD_IH_STOPPED;
    if(!valid(t) || !event)return stop(t,AMD_IH_CONFIG);
    if(!authorization)return AMD_IH_NOT_AUTHORIZED;
    uint32_t next=(t->wptr+32)&(t->bytes-1);
    /* Refuse the ambiguous full/empty representation. This is a host-side
     * unsupported boundary, not emulated hardware overflow or backpressure. */
    if(next==t->rptr)return stop(t,AMD_IH_FULL);
    uint8_t snapshot[32],pointer[4];memcpy(snapshot,event,sizeof snapshot);
    for(unsigned i=0;i<4;i++)pointer[i]=(uint8_t)(next>>(8*i));
    if(!t->write(t->context,t->base+t->wptr,snapshot,sizeof snapshot))return stop(t,AMD_IH_DMA);
    if(!t->write(t->context,t->writeback,pointer,sizeof pointer))return stop(t,AMD_IH_DMA);
    t->wptr=next;
    if(!t->deliver(t->context))return stop(t,AMD_IH_DELIVERY);
    return AMD_IH_OK;
}
bool amd_ih_transport_consume(struct amd_ih_transport *t,uint32_t pointer) {
    if(!valid(t) || t->stopped || (pointer&31) || pointer>=t->bytes)return false;
    uint32_t consumed=(pointer-t->rptr)&(t->bytes-1);
    uint32_t available=(t->wptr-t->rptr)&(t->bytes-1);
    if(consumed>available)return false;
    t->rptr=pointer;return true;
}

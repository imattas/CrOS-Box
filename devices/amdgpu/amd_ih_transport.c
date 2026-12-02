#include "amd_ih_transport.h"
#include <string.h>
bool amd_ih_sdma41_gfx_route(struct amd_ih_event *event,uint32_t context) {
    if(!event || event->vmid || context>0x0fffffffu)return false;
    struct amd_ih_event next=*event;
    /* Pinned soc15_ih_clientid/irqsrcs_sdma0_4_0 and sdma_v4_0 IRQ handler.
     * AMD's published IH cookie puts TRAP context in source-data dword one. */
    next.client_id=8;next.source_id=224;next.ring_id=0;next.source_data[0]=context;
    uint8_t encoded[32];if(!amd_ih_event_encode(&next,encoded))return false;
    *event=next;return true;
}
bool amd_ih_stoney_sdma_route(struct amd_ih_event *event,uint8_t ring_id,
    uint32_t context) {
    if(!event || event->vmid || ring_id>0x0f || context>0x0fffffffu)return false;
    struct amd_ih_event next=*event;
    /* cz_ih uses legacy client 0, while sdma_v3_0 registers source 0xe0. */
    next.client_id=0; next.source_id=0xe0; next.ring_id=ring_id;
    next.source_data[0]=context;
    uint8_t encoded[32]; if(!amd_ih_event_encode(&next,encoded))return false;
    *event=next; return true;
}
bool amd_ih_event_encode(const struct amd_ih_event *e,uint8_t out[32]) {
    if(!e || !out || e->client_id>255 || e->source_id>255 || e->ring_id>255 ||
       e->vmid>15 || e->vmid_source>1 || e->timestamp>UINT64_C(0xffffffffffff) ||
       e->timestamp_source>1 || e->pasid>65535 || e->node_id>255)return false;
    /* Inverse of the pinned amdgpu_ih_decode_iv_helper field extraction.
     * Build all words before touching output, including when it aliases e. */
    const uint32_t words[8]={e->client_id|(e->source_id<<8)|(e->ring_id<<16)|
        (e->vmid<<24)|(e->vmid_source<<31),(uint32_t)e->timestamp,
        (uint32_t)(e->timestamp>>32)|(e->timestamp_source<<31),
        e->pasid|(e->node_id<<16),e->source_data[0],e->source_data[1],
        e->source_data[2],e->source_data[3]};
    for(unsigned i=0;i<8;i++)for(unsigned j=0;j<4;j++)out[4*i+j]=(uint8_t)(words[i]>>(8*j));
    return true;
}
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

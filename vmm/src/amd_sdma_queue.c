#include "amd_sdma_queue.h"
/* Matching driver includes sdma0_4_2 headers. Byte addresses are
 * (SDMA0 segment0 base 0x1260 + register dword offset) * 4. */
#define HALT 0x4a28u
#define CONTROL 0x4b80u
#define BASE_LO 0x4b84u
#define BASE_HI 0x4b88u
#define RPTR_LO 0x4b8cu
#define RPTR_HI 0x4b90u
#define WPTR_LO 0x4b94u
#define WPTR_HI 0x4b98u
#define WB_HI 0x4ba0u
#define WB_LO 0x4ba4u
#define IB_CONTROL 0x4ba8u
#define DOORBELL 0x4bc8u
#define DOORBELL_OFFSET 0x4c2cu
bool amd_sdma_queue_init(struct amd_sdma_queue *q,const struct amd_sdma *d) {
    if(!q || !d || !d->read || !d->write || d->stopped)return false;
    struct amd_sdma_queue initial={0};
    initial.executor=*d;initial.halt=1;initial.ring.bytes=4;
    *q=initial;return true;
}
bool amd_sdma_queue_read(void *ctx,uint32_t a,uint32_t *v) {
    struct amd_sdma_queue *q=ctx;
    if(!q || !v)return false;
    switch(a) {
    case HALT:*v=q->halt;return true;
    case CONTROL:*v=q->control;return true;
    case BASE_LO:*v=(uint32_t)(q->ring.base>>8);return true;
    case BASE_HI:*v=(uint32_t)(q->ring.base>>40);return true;
    case RPTR_LO:*v=(uint32_t)q->ring.rptr;return true;
    case RPTR_HI:*v=(uint32_t)(q->ring.rptr>>32);return true;
    case WPTR_LO:*v=(uint32_t)q->ring.wptr;return true;
    case WPTR_HI:*v=(uint32_t)(q->ring.wptr>>32);return true;
    case WB_LO:*v=(uint32_t)q->ring.writeback;return true;
    case WB_HI:*v=(uint32_t)(q->ring.writeback>>32);return true;
    case IB_CONTROL:*v=q->ib_control;return true;
    case DOORBELL:if(q->doorbell_status_unknown)return false;*v=q->doorbell_control;return true;
    case DOORBELL_OFFSET:*v=q->doorbell_offset;return true;
    default:return false;
    }
}
static uint64_t low(uint64_t old,uint32_t v) { return (old&UINT64_C(0xffffffff00000000))|v; }
static uint64_t high(uint64_t old,uint32_t v) { return (old&UINT32_MAX)|((uint64_t)v<<32); }
bool amd_sdma_queue_write(void *ctx,uint32_t a,uint32_t v) {
    struct amd_sdma_queue *q=ctx;
    if(!q)return false;
    bool active=!q->halt && (q->control&1);
    switch(a) {
    case HALT:if(v&~1u)return false;q->halt=v;return true;
    case CONTROL: {
        unsigned size=(v>>1)&31;
        if((v&~0x103fu) || ((v&1) && size<6) ||
           (active && ((v^q->control)&~1u)))return false;
        q->control=v;q->ring.bytes=UINT64_C(4)<<size;
        q->ring.writeback_enabled=(v&0x1000)!=0;return true;
    }
    case WPTR_LO:if(v&3)return false;q->ring.wptr=low(q->ring.wptr,v);return true;
    case WPTR_HI:q->ring.wptr=high(q->ring.wptr,v);return true;
    case IB_CONTROL:if(v&~1u)return false;q->ib_control=v;return true;
    case DOORBELL:if(v&~0x10000000u)return false;q->doorbell_control=v;return true;
    default:break;
    }
    if(active)return false;
    switch(a) {
    case BASE_LO:q->ring.base=(q->ring.base&UINT64_C(0xffffff0000000000))|((uint64_t)v<<8);return true;
    case BASE_HI:if(v&0xff000000)return false;
        q->ring.base=(q->ring.base&UINT64_C(0xffffffffff))|((uint64_t)v<<40);return true;
    case RPTR_LO:if(v&3)return false;q->ring.rptr=low(q->ring.rptr,v);return true;
    case RPTR_HI:q->ring.rptr=high(q->ring.rptr,v);return true;
    case WB_LO:if(v&3)return false;q->ring.writeback=low(q->ring.writeback,v);return true;
    case WB_HI:q->ring.writeback=high(q->ring.writeback,v);return true;
    case DOORBELL_OFFSET:if(v&~0x0ffffff8u)return false;q->doorbell_offset=v;return true;
    default:return false;
    }
}
enum amd_sdma_status amd_sdma_queue_service(struct amd_sdma_queue *q) {
    if(!q)return AMD_SDMA_CONFIG;
    if(q->executor.stopped)return AMD_SDMA_STOPPED;
    if(q->halt || !(q->control&1))return AMD_SDMA_OK;
    return amd_sdma_ring_run_policy(&q->executor,&q->ring,(q->ib_control&1)!=0);
}
bool amd_sdma_queue_doorbell(struct amd_sdma_queue *q,bool routed,uint64_t offset,
                             const void *data,size_t size) {
    if(!q || !routed || !data || size!=8 || q->executor.stopped ||
       !(q->doorbell_control&0x10000000u) || offset!=q->doorbell_offset)return false;
    const uint8_t *bytes=data;uint64_t value=0;
    for(unsigned i=0;i<8;i++)value|=(uint64_t)bytes[i]<<(i*8);
    if(value&3)return false;
    q->ring.wptr=value;
    /* Do not invent CAPTURED readback or clearing semantics after receipt. */
    q->doorbell_status_unknown=true;return true;
}

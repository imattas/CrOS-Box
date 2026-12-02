#include "intel_idma_chain.h"
#include <string.h>
static bool valid_pointer(uint64_t p) {
    return (uint32_t)p != 0 && !(p & 3) && p <= UINT64_MAX - 31;
}
void intel_idma_chain_init(struct intel_idma_chain *d, intel_idma_read read,
                           intel_idma_write write, void *ctx) {
    memset(d,0,sizeof *d);
    intel_idma_block_init(&d->block,read,write,ctx);
}
void intel_idma_chain_reset(struct intel_idma_chain *d) {
    intel_idma_chain_init(d,d->block.read,d->block.write,d->block.context);
}
bool intel_idma_chain_start(struct intel_idma_chain *d,uint64_t pointer) {
    if(d->state==INTEL_IDMA_CHAIN_FETCH || d->state==INTEL_IDMA_CHAIN_TRANSFER ||
       !d->block.read || !d->block.write || !valid_pointer(pointer)) return false;
    intel_idma_chain_reset(d);
    d->descriptor=pointer;
    d->state=INTEL_IDMA_CHAIN_FETCH;
    return true;
}
static uint64_t address(const uint32_t *p) {
    return p[0] | ((uint64_t)p[1]<<32);
}
static bool prepare(struct intel_idma_chain *d) {
    const uint32_t chain_mask=0x18000000;
    uint32_t chain=d->words[6]&chain_mask;
    uint64_t next=address(d->words+4);
    /* Partial source/destination reload modes need separate semantics. */
    if(chain && chain!=chain_mask) return false;
    d->next=chain ? next : 0;
    if(d->next && !valid_pointer(d->next)) return false;
    return intel_idma_block_start(&d->block,address(d->words),address(d->words+2),
                                   d->words[6]&~chain_mask,d->words[7]);
}
enum intel_idma_chain_state intel_idma_chain_step(struct intel_idma_chain *d) {
    if(d->state==INTEL_IDMA_CHAIN_FETCH) {
        uint32_t value=0;
        enum intel_idma_io result=d->block.read(d->block.context,false,
                       d->descriptor+4*d->fetched,4,&value);
        if(result==INTEL_IDMA_IO_WAIT) return INTEL_IDMA_CHAIN_WAIT;
        if(result!=INTEL_IDMA_IO_OK) return d->state=INTEL_IDMA_CHAIN_FAULT;
        d->words[d->fetched++]=value;
        if(d->fetched==8)
            d->state=prepare(d)?INTEL_IDMA_CHAIN_TRANSFER:INTEL_IDMA_CHAIN_UNSUPPORTED;
    } else if(d->state==INTEL_IDMA_CHAIN_TRANSFER) {
        enum intel_idma_block_state result=intel_idma_block_step(&d->block);
        if(result==INTEL_IDMA_BLOCK_WAIT) return INTEL_IDMA_CHAIN_WAIT;
        if(result==INTEL_IDMA_BLOCK_FAULT) return d->state=INTEL_IDMA_CHAIN_FAULT;
        if(result==INTEL_IDMA_BLOCK_DONE) {
            if(d->next) {
                d->descriptor=d->next;
                d->fetched=0;
                /* The block remains completed until prepare() accepts the
                 * next descriptor. words[] is fetch scratch, not registers.
                 * No next-block data movement occurs in this step. */
                d->state=INTEL_IDMA_CHAIN_FETCH;
            } else d->state=INTEL_IDMA_CHAIN_DONE;
        }
    }
    return d->state;
}

#include "intel_idma.h"
#include <string.h>

void intel_idma_init(struct intel_idma *d,intel_idma_read read,intel_idma_write write,
                     void *ctx,void (*irq)(void *,bool),void *irq_ctx) {
    memset(d,0,sizeof *d);
    for(unsigned i=0;i<2;++i) {
        intel_idma_chain_init(&d->channels[i].chain,read,write,ctx);
        d->channels[i].cfglo=3;
    }
    intel_idma_irq_init(&d->interrupts,irq,irq_ctx);
}
void intel_idma_reset(struct intel_idma *d) {
    intel_idma_irq_reset(&d->interrupts);
    intel_idma_init(d,d->channels[0].chain.block.read,d->channels[0].chain.block.write,
                    d->channels[0].chain.block.context,d->interrupts.irq,d->interrupts.context);
}
static bool decode(unsigned off,unsigned *channel,unsigned *reg) {
    if(off>=0xb0 || off%4) return false;
    *channel=off/0x58; *reg=off%0x58;
    return *reg<0x20 || *reg==0x40 || *reg==0x44;
}
static uint32_t enables(const struct intel_idma *d) {
    return (unsigned)d->channels[0].enabled | ((unsigned)d->channels[1].enabled<<1);
}
static void finish_global_disable(struct intel_idma *d) {
    if(d->disable_pending && !enables(d)) {
        d->enabled=false;
        d->disable_pending=false;
    }
}
bool intel_idma_mmio_read(struct intel_idma *d,unsigned off,unsigned width,uint32_t *v) {
    unsigned channel,reg;
    if(width!=4 || !v) return false;
    if(off==0x398) { *v=d->enabled; return true; }
    if(off==0x3a0) { *v=enables(d); return true; }
    if(!decode(off,&channel,&reg)) return intel_idma_irq_read(&d->interrupts,off,width,v);
    struct intel_idma_channel *c=&d->channels[channel];
    if(reg==0x40) { *v=c->cfglo | (c->chain.block.buffered?0:0x200); return true; }
    if(reg==0x44) { *v=c->cfghi; return true; }
    if(c->enabled && reg<8) {
        if(!c->source_seen) return false;
        *v=(uint32_t)(c->last_source>>(reg==4?32:0)); return true;
    }
    if(c->enabled && (reg==8 || reg==12)) {
        if(!c->destination_seen) return false;
        *v=(uint32_t)(c->last_destination>>(reg==12?32:0)); return true;
    }
    if(c->enabled && reg==0x1c) {
        *v=c->loaded?c->chain.block.read_bytes:0; return true;
    }
    *v=c->regs[reg/4]; return true;
}
static bool channel_enable(struct intel_idma *d,uint32_t v) {
    if(v&~0x303u) return false;
    if(!d->enabled) return true; /* documented ignored write when disabled */
    struct intel_idma_channel next[2];
    memcpy(next,d->channels,sizeof next);
    for(unsigned i=0;i<2;++i) {
        if(!(v&(0x100u<<i))) continue;
        bool requested=!!(v&(1u<<i));
        if(requested==next[i].enabled) continue;
        if(!requested) {
            /* The pinned driver suspends and waits for FIFO_EMPTY before
             * clearing CH_EN. Support that quiescent stop only; do not drop
             * bytes or report completion for a nonempty/unsuspended channel. */
            if(!(next[i].cfglo&0x100) || next[i].chain.block.buffered) return false;
            intel_idma_chain_reset(&next[i].chain);
            next[i].enabled=false;
            next[i].loaded=false;
            next[i].source_seen=next[i].destination_seen=false;
            continue;
        }
        if(d->disable_pending) return false;
        if(next[i].cfghi!=1 || (next[i].regs[6]&0x18000000)!=0x18000000) return false;
        uint64_t pointer=next[i].regs[4]|((uint64_t)next[i].regs[5]<<32);
        if(!intel_idma_chain_start(&next[i].chain,pointer)) return false;
        next[i].enabled=true; next[i].loaded=false;
        next[i].source_seen=next[i].destination_seen=false;
    }
    memcpy(d->channels,next,sizeof next);
    finish_global_disable(d);
    return true;
}
bool intel_idma_mmio_write(struct intel_idma *d,unsigned off,unsigned width,uint32_t v) {
    unsigned channel,reg;
    if(width!=4) return false;
    if(off==0x398) {
        if(v>1) return false;
        if(v) {
            if(d->disable_pending) return false;
            d->enabled=true;
        } else if(enables(d)) {
            /* DmaCfgReg continues to read as enabled until every active
             * channel has actually terminated. Existing work may finish, but
             * new channels cannot be started while the request is pending. */
            d->disable_pending=true;
        } else {
            d->enabled=false;
            d->disable_pending=false;
        }
        return true;
    }
    if(off==0x3a0) return channel_enable(d,v);
    if(!decode(off,&channel,&reg)) return intel_idma_irq_write(&d->interrupts,off,width,v);
    struct intel_idma_channel *c=&d->channels[channel];
    if(reg==0x40) {
        if(v&~0x703u) return false;
        if(c->enabled && ((v^c->cfglo)&3)) return false;
        /* SUSPEND pauses with buffered bytes intact. DRAIN is only implemented
         * for the source driver's empty-FIFO sequence; a partial word has no
         * evidence-backed drain behavior and remains an explicit stop. */
        if((v&0x400) && (!(v&0x100) || c->chain.block.buffered)) return false;
        c->cfglo=v&~0x200u; /* FIFO_EMPTY is read-only, not a clear request. */
        return true;
    }
    if(c->enabled) return false;
    if(reg==0x44) { if(v>1) return false; c->cfghi=v; return true; }
    const uint32_t control_mask=0x18000000u | (3u<<20) | (1u<<10) |
                                 (1u<<8) | (7u<<4) | (7u<<1) | 1;
    if(reg==0x18 && (v&~control_mask)) return false;
    if(reg==0x1c && v>0x1ffff) return false;
    c->regs[reg/4]=v; return true;
}
enum intel_idma_chain_state intel_idma_step(struct intel_idma *d,unsigned channel) {
    if(channel>=2) return INTEL_IDMA_CHAIN_UNSUPPORTED;
    struct intel_idma_channel *c=&d->channels[channel];
    if(!d->enabled || !c->enabled) return INTEL_IDMA_CHAIN_IDLE;
    if(c->cfglo&0x100) return INTEL_IDMA_CHAIN_WAIT;
    enum intel_idma_chain_state before=c->chain.state;
    uint32_t read=c->chain.block.read_bytes,written=c->chain.block.written_bytes;
    uint32_t control=c->regs[6];
    enum intel_idma_chain_state result=intel_idma_chain_step(&c->chain);
    if(result==INTEL_IDMA_CHAIN_FAULT || result==INTEL_IDMA_CHAIN_UNSUPPORTED) return result;
    if(before==INTEL_IDMA_CHAIN_FETCH && c->chain.state==INTEL_IDMA_CHAIN_TRANSFER) {
        memcpy(c->regs,c->chain.words,sizeof c->regs);
        c->loaded=true; c->source_seen=c->destination_seen=false;
    }
    if(before==INTEL_IDMA_CHAIN_TRANSFER) {
        bool source=c->chain.block.read_bytes!=read;
        bool destination=c->chain.block.written_bytes!=written;
        bool block=c->chain.block.state==INTEL_IDMA_BLOCK_DONE;
        bool complete=result==INTEL_IDMA_CHAIN_DONE;
        if(source) {
            c->last_source=(c->chain.block.source+
                (c->chain.block.source_peripheral?0:read))&~UINT64_C(3);
            c->source_seen=true;
        }
        if(destination) {
            c->last_destination=(c->chain.block.destination+
                (c->chain.block.destination_peripheral?0:written))&~UINT64_C(3);
            c->destination_seen=true;
        }
        if(complete) c->enabled=false;
        if(control&1) {
            if(source) intel_idma_irq_latch(&d->interrupts,2,channel);
            if(destination) intel_idma_irq_latch(&d->interrupts,3,channel);
            if(block) intel_idma_irq_latch(&d->interrupts,1,channel);
            if(complete) intel_idma_irq_latch(&d->interrupts,0,channel);
        }
        finish_global_disable(d);
    }
    return result;
}

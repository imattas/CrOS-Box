#include "sata_handshake.h"
static bool valid(const struct sata_handshake *h){
    return h && h->initialized && h->generation && h->phase>=SATA_HANDSHAKE_RESET &&
        h->phase<=SATA_HANDSHAKE_NEEDS_ALIGN && h->span<=12 && h->receiver.initialized &&
        h->receiver.last_time==h->time &&
        h->retry_wait>=SATA_RETRY_NONE && h->retry_wait<=SATA_RETRY_COMWAKE &&
        (h->retry_wait==SATA_RETRY_NONE?h->retry_since==0:h->retry_since<=h->time) &&
        (!h->reset_held || (h->phase==SATA_HANDSHAKE_RESET && h->span<12));
}
bool sata_handshake_init(struct sata_handshake *h,uint64_t now){
    if(!h || h->initialized)return false;
    struct sata_handshake next={.generation=1,.time=now,.initialized=true};
    if(!sata_oob_rx_init(&next.receiver,SATA_OOB_RESET_INIT,now))return false;
    *h=next;return true;
}
bool sata_handshake_restart(struct sata_handshake *h,uint64_t now){
    if(!valid(h) || now<h->time || h->generation==UINT64_MAX)return false;
    struct sata_handshake next={0};
    if(!sata_handshake_init(&next,now))return false;
    next.generation=h->generation+1;*h=next;return true;
}
bool sata_handshake_hold_reset(struct sata_handshake *h,uint64_t generation,bool asserted){
    if(!valid(h) || generation!=h->generation || h->phase!=SATA_HANDSHAKE_RESET || h->span==12)return false;
    h->reset_held=asserted;
    if(asserted){h->retry_wait=SATA_RETRY_NONE;h->retry_since=0;}
    return true;
}

enum sata_handshake_result sata_handshake_step(struct sata_handshake *h,uint64_t generation,bool delivered){
    if(!valid(h) || generation!=h->generation)return SATA_HANDSHAKE_REJECTED;
    if(h->phase==SATA_HANDSHAKE_NEEDS_ALIGN)return SATA_HANDSHAKE_ALIGN_REQUIRED;
    if(h->span==12)return SATA_HANDSHAKE_WAIT;
    enum sata_oob_kind kind=h->phase<=SATA_HANDSHAKE_INIT?SATA_OOB_RESET_INIT:SATA_OOB_WAKE;
    if(h->receiver.kind!=kind)return SATA_HANDSHAKE_REJECTED;
    struct sata_oob_span span;
    if(!sata_oob_tx_span(kind,6,h->span,&span))return SATA_HANDSHAKE_REJECTED;
    /* Continue COMRESET across six-burst boundaries without the finite
     * generator's negating gap. SATA 3.0 7.5.1.2/Table 51: 480 Gen1 UI idle. */
    if(h->reset_held && h->span==11)span.ticks=960;
    if(h->time>UINT64_MAX-span.ticks)return SATA_HANDSHAKE_REJECTED;
    struct sata_handshake next=*h;
    bool active=delivered && span.active;
    if(!sata_oob_rx_sample(&next.receiver,next.receiver.generation,next.time,active))
        return SATA_HANDSHAKE_REJECTED;
    next.qualified|=next.receiver.detected;
    next.time+=span.ticks;
    if(!sata_oob_rx_sample(&next.receiver,next.receiver.generation,next.time,active))
        return SATA_HANDSHAKE_REJECTED;
    next.qualified|=next.receiver.detected;
    next.span++;
    if(next.qualified && (h->phase==SATA_HANDSHAKE_INIT || h->phase==SATA_HANDSHAKE_DEVICE_WAKE)){
        next.retry_wait=SATA_RETRY_NONE;next.retry_since=0;
    }
    /* SATA 3.0 Tables 51/52: peer response follows detected OOB negation;
     * all six transmitted bursts and final quiet are consumed here. */
    if(next.span==12 && next.reset_held)next.span=0;
    else if(next.span==12 && next.qualified && !next.receiver.detected){
        next.phase++;next.span=0;next.qualified=false;
        if(next.phase!=SATA_HANDSHAKE_NEEDS_ALIGN){
            next.receiver=(struct sata_oob_rx){0};
            if(!sata_oob_rx_init(&next.receiver,next.phase<=SATA_HANDSHAKE_INIT?
                SATA_OOB_RESET_INIT:SATA_OOB_WAKE,next.time))return SATA_HANDSHAKE_REJECTED;
        }
    }
    *h=next;return SATA_HANDSHAKE_ADVANCED;
}

bool sata_handshake_idle(struct sata_handshake *h,uint64_t generation,uint64_t now){
    if(!valid(h) || generation!=h->generation || now<h->time || h->span!=12 ||
       h->phase==SATA_HANDSHAKE_NEEDS_ALIGN || h->reset_held || h->qualified ||
       h->receiver.active || h->receiver.detected)return false;
    struct sata_handshake next=*h;
    if(!sata_oob_rx_sample(&next.receiver,next.receiver.generation,now,false))return false;
    next.time=now;*h=next;return true;
}

enum sata_retry_status sata_handshake_retry_status(const struct sata_handshake *h,uint64_t generation,uint64_t interval){
    if(!valid(h) || generation!=h->generation || interval<SATA_RETRY_MIN_TICKS)return SATA_RETRY_INVALID;
    if(h->retry_wait==SATA_RETRY_NONE)return SATA_RETRY_INACTIVE;
    return h->time-h->retry_since>=interval?SATA_RETRY_DUE:SATA_RETRY_WAIT;
}

bool sata_handshake_retry_begin(struct sata_handshake *h,uint64_t generation,enum sata_retry_wait wait){
    if(!valid(h) || generation!=h->generation || h->reset_held)return false;
    bool host=wait==SATA_RETRY_COMINIT?h->phase==SATA_HANDSHAKE_RESET:
        wait==SATA_RETRY_COMWAKE && h->phase==SATA_HANDSHAKE_HOST_WAKE;
    bool response=wait==SATA_RETRY_COMINIT?h->phase==SATA_HANDSHAKE_INIT:
        wait==SATA_RETRY_COMWAKE && h->phase==SATA_HANDSHAKE_DEVICE_WAKE;
    if(!host && !(response && !h->qualified))return false;
    if(h->retry_wait!=SATA_RETRY_NONE)return h->retry_wait==wait;
    h->retry_wait=wait;h->retry_since=h->time;return true;
}

#include "sata_handshake.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
    struct sata_handshake h={0};assert(sata_handshake_init(&h,0));
    unsigned phases=0,assertions=0;uint64_t last=0;
    for(unsigned i=0;i<48;i++){
        enum sata_handshake_phase before=h.phase;
        assert(sata_handshake_step(&h,h.generation,true)==SATA_HANDSHAKE_ADVANCED);
        assert(h.time>last);last=h.time;
        if(h.receiver.detected && h.span==8)assertions++;
        if(h.phase!=before)phases++;
        if(i<47)assert(h.phase!=SATA_HANDSHAKE_NEEDS_ALIGN);
    }
    assert(phases==4 && assertions==4 && h.phase==SATA_HANDSHAKE_NEEDS_ALIGN);
    assert(h.time==24684); /* Two reset/init trains and two wake trains. */
    struct sata_handshake saved=h;
    assert(sata_handshake_step(&h,h.generation,true)==SATA_HANDSHAKE_ALIGN_REQUIRED);
    assert(!memcmp(&h,&saved,sizeof h));
    uint64_t old=h.generation;assert(sata_handshake_restart(&h,h.time));
    saved=h;assert(sata_handshake_step(&h,old,true)==SATA_HANDSHAKE_REJECTED);
    assert(!memcmp(&h,&saved,sizeof h));
    /* A missing wire or loss of burst four leaves no four-burst run. */
    for(unsigned phase=0;phase<4;phase++)for(unsigned missing=0;missing<2;missing++){
        struct sata_handshake bad={0};assert(sata_handshake_init(&bad,100));
        for(unsigned i=0;i<phase*12;i++)
            assert(sata_handshake_step(&bad,1,true)==SATA_HANDSHAKE_ADVANCED);
        for(unsigned i=0;i<12;i++)
            assert(sata_handshake_step(&bad,1,missing?i!=6:false)==SATA_HANDSHAKE_ADVANCED);
        assert((unsigned)bad.phase==phase && !bad.qualified);
        saved=bad;
        assert(sata_handshake_step(&bad,1,true)==SATA_HANDSHAKE_WAIT);
        assert(!memcmp(&saved,&bad,sizeof bad));
    }
    /* Losing an end burst can legitimately leave enough consecutive bursts. */
    for(unsigned lost=0;lost<=10;lost+=10){
        struct sata_handshake good={0};assert(sata_handshake_init(&good,0));
        for(unsigned i=0;i<12;i++)
            assert(sata_handshake_step(&good,1,i!=lost)==SATA_HANDSHAKE_ADVANCED);
        assert(good.phase==SATA_HANDSHAKE_INIT);
    }
    /* Restart discards both partial burst count and latched qualification. */
    for(unsigned steps=4;steps<=8;steps+=4){
        struct sata_handshake mid={0};assert(sata_handshake_init(&mid,0));
        for(unsigned i=0;i<steps;i++)
            assert(sata_handshake_step(&mid,1,true)==SATA_HANDSHAKE_ADVANCED);
        assert(mid.receiver.bursts==steps/2 && mid.qualified==(steps==8));
        old=mid.generation;assert(sata_handshake_restart(&mid,mid.time));
        assert(!mid.qualified && !mid.receiver.bursts && mid.span==0);
        saved=mid;assert(sata_handshake_step(&mid,old,true)==SATA_HANDSHAKE_REJECTED);
        assert(!memcmp(&saved,&mid,sizeof mid));
    }
    h.generation=UINT64_MAX;saved=h;
    assert(!sata_handshake_restart(&h,h.time));
    assert(!memcmp(&saved,&h,sizeof h));
    struct sata_handshake overflow={0};assert(sata_handshake_init(&overflow,UINT64_MAX-10));
    saved=overflow;assert(sata_handshake_step(&overflow,1,true)==SATA_HANDSHAKE_REJECTED);
    assert(!memcmp(&saved,&overflow,sizeof saved));
    assert(!sata_handshake_restart(&overflow,overflow.time-1));
    puts("SATA reset/init/wake handshake requires timed detection and negation; ALIGN remains explicit");
}

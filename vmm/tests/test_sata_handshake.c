#include "sata_handshake.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void retry_clock(void){
    for(unsigned failed_phase=0;failed_phase<4;failed_phase++){
        struct sata_handshake h={0};assert(sata_handshake_init(&h,100));
        assert(sata_handshake_retry_status(&h,1,SATA_RETRY_MIN_TICKS)==SATA_RETRY_INACTIVE);
        uint64_t origin=0;
        for(unsigned i=0;i<failed_phase*12;i++){
            assert(sata_handshake_step(&h,1,true)==SATA_HANDSHAKE_ADVANCED);
            if(i==11 || i==35){
                origin=h.time;
                assert(sata_handshake_retry_begin(&h,1,i==11?SATA_RETRY_COMINIT:SATA_RETRY_COMWAKE));
            }
        }
        for(unsigned i=0;i<12;i++)assert(sata_handshake_step(&h,1,false)==SATA_HANDSHAKE_ADVANCED);
        if(!(failed_phase&1)){
            origin=h.time;
            assert(sata_handshake_retry_status(&h,1,SATA_RETRY_MIN_TICKS)==SATA_RETRY_INACTIVE);
            assert(sata_handshake_retry_begin(&h,1,failed_phase==0?SATA_RETRY_COMINIT:SATA_RETRY_COMWAKE));
        }
        assert(h.retry_since==origin);
        assert(sata_handshake_retry_begin(&h,1,failed_phase<2?SATA_RETRY_COMINIT:SATA_RETRY_COMWAKE));
        assert(h.retry_since==origin);
        assert(h.retry_wait==(failed_phase<2?SATA_RETRY_COMINIT:SATA_RETRY_COMWAKE));
        assert(sata_handshake_retry_status(&h,1,SATA_RETRY_MIN_TICKS)==SATA_RETRY_WAIT);
        struct sata_handshake before=h;
        assert(sata_handshake_retry_status(&h,2,SATA_RETRY_MIN_TICKS)==SATA_RETRY_INVALID);
        assert(sata_handshake_retry_status(&h,1,SATA_RETRY_MIN_TICKS-1)==SATA_RETRY_INVALID);
        assert(!memcmp(&before,&h,sizeof h));
        assert(sata_handshake_idle(&h,1,origin+SATA_RETRY_MIN_TICKS-1));
        assert(sata_handshake_retry_status(&h,1,SATA_RETRY_MIN_TICKS)==SATA_RETRY_WAIT);
        assert(sata_handshake_idle(&h,1,h.time+1));before=h;
        assert(sata_handshake_retry_status(&h,1,SATA_RETRY_MIN_TICKS)==SATA_RETRY_DUE);
        assert(sata_handshake_retry_status(&h,1,2*SATA_RETRY_MIN_TICKS)==SATA_RETRY_WAIT);
        assert(!memcmp(&before,&h,sizeof h));
        assert(sata_handshake_idle(&h,1,UINT64_MAX));
        assert(sata_handshake_retry_status(&h,1,SATA_RETRY_MIN_TICKS)==SATA_RETRY_DUE);
        assert(sata_handshake_restart(&h,h.time));
        assert(sata_handshake_retry_status(&h,2,SATA_RETRY_MIN_TICKS)==SATA_RETRY_INACTIVE);
    }
    /* HP2 entry can precede completion of COMRESET transmission (Table51
     * note3). A missing peer must time out from release, not final quiet. */
    struct sata_handshake delayed={0};assert(sata_handshake_init(&delayed,0));
    assert(sata_handshake_hold_reset(&delayed,1,true));
    for(unsigned i=0;i<24;i++)assert(sata_handshake_step(&delayed,1,false)==SATA_HANDSHAKE_ADVANCED);
    assert(sata_handshake_hold_reset(&delayed,1,false));
    uint64_t entry=delayed.time;
    assert(sata_handshake_retry_begin(&delayed,1,SATA_RETRY_COMINIT));
    for(unsigned i=0;i<12;i++)assert(sata_handshake_step(&delayed,1,false)==SATA_HANDSHAKE_ADVANCED);
    assert(delayed.time>entry && delayed.retry_since==entry);
    assert(sata_handshake_retry_begin(&delayed,1,SATA_RETRY_COMINIT));
    assert(delayed.retry_since==entry);
    assert(sata_handshake_idle(&delayed,1,entry+SATA_RETRY_MIN_TICKS));
    assert(sata_handshake_retry_status(&delayed,1,SATA_RETRY_MIN_TICKS)==SATA_RETRY_DUE);
    /* Qualification cancels the missing-signal timer before negation. */
    struct sata_handshake h={0};assert(sata_handshake_init(&h,0));
    assert(sata_handshake_hold_reset(&h,1,true));
    for(unsigned i=0;i<24;i++){
        assert(sata_handshake_step(&h,1,true)==SATA_HANDSHAKE_ADVANCED);
        assert(sata_handshake_retry_status(&h,1,SATA_RETRY_MIN_TICKS)==SATA_RETRY_INACTIVE);
    }
    assert(!sata_handshake_retry_begin(&h,1,SATA_RETRY_COMINIT));
    assert(sata_handshake_hold_reset(&h,1,false));
    uint64_t released=h.time;
    assert(sata_handshake_retry_begin(&h,1,SATA_RETRY_COMINIT));
    for(unsigned phase=0;phase<4;phase++)for(unsigned i=0;i<12;i++){
        assert(sata_handshake_step(&h,1,true)==SATA_HANDSHAKE_ADVANCED);
        if(phase==0)assert(h.retry_since==released); /* Entry precedes remaining train. */
        if(phase==2 && i==11)assert(sata_handshake_retry_begin(&h,1,SATA_RETRY_COMWAKE));
        if((phase==1 || phase==3) && h.qualified){
            assert(h.retry_wait==SATA_RETRY_NONE);
            assert(sata_handshake_retry_status(&h,1,SATA_RETRY_MIN_TICKS)==SATA_RETRY_INACTIVE);
        }
    }
    assert(h.phase==SATA_HANDSHAKE_NEEDS_ALIGN && h.retry_wait==SATA_RETRY_NONE);
    struct sata_handshake before=h;
    assert(!sata_handshake_retry_begin(&h,1,SATA_RETRY_COMINIT));
    assert(!memcmp(&before,&h,sizeof h));
    assert(sata_handshake_restart(&h,h.time));
    before=h;
    assert(!sata_handshake_retry_begin(&h,1,SATA_RETRY_COMINIT));
    assert(!sata_handshake_retry_begin(&h,2,SATA_RETRY_COMWAKE));
    assert(!sata_handshake_retry_begin(&h,2,SATA_RETRY_NONE));
    assert(!memcmp(&before,&h,sizeof h));
    assert(sata_handshake_retry_begin(&h,2,SATA_RETRY_COMINIT));
    assert(sata_handshake_hold_reset(&h,2,true));
    assert(sata_handshake_retry_status(&h,2,SATA_RETRY_MIN_TICKS)==SATA_RETRY_INACTIVE);
}
int main(void){
    retry_clock();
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
        assert(sata_handshake_idle(&bad,1,bad.time+1000));
        assert(bad.phase==saved.phase && bad.generation==saved.generation && !bad.qualified);
    }
    /* Quiet time after each failed exchange is explicit scheduler work.
     * Waiting does not qualify an OOB signal or manufacture a peer response. */
    for(unsigned phase=0;phase<4;phase++){
        struct sata_handshake wait={0};assert(sata_handshake_init(&wait,100));
        for(unsigned i=0;i<phase*12;i++)assert(sata_handshake_step(&wait,1,true)==SATA_HANDSHAKE_ADVANCED);
        saved=wait;assert(!sata_handshake_idle(&wait,1,wait.time+1));
        assert(!memcmp(&wait,&saved,sizeof wait));
        for(unsigned i=0;i<12;i++)assert(sata_handshake_step(&wait,1,false)==SATA_HANDSHAKE_ADVANCED);
        saved=wait;
        assert(!sata_handshake_idle(&wait,2,wait.time+30000000));
        assert(!sata_handshake_idle(&wait,1,wait.time-1));
        assert(!memcmp(&wait,&saved,sizeof wait));
        assert(sata_handshake_idle(&wait,1,wait.time+30000000));
        assert(wait.time==saved.time+30000000 && wait.receiver.last_time==wait.time);
        assert(wait.phase==saved.phase && wait.span==12 && wait.generation==1);
        assert(!wait.qualified && !wait.receiver.active && !wait.receiver.detected);
        saved=wait;assert(sata_handshake_idle(&wait,1,wait.time));
        assert(!memcmp(&wait,&saved,sizeof wait));
        assert(sata_handshake_step(&wait,1,true)==SATA_HANDSHAKE_WAIT);
        assert(!memcmp(&wait,&saved,sizeof wait));
        assert(sata_handshake_restart(&wait,wait.time));
        assert(wait.generation==2 && wait.phase==SATA_HANDSHAKE_RESET);
        for(unsigned i=0;i<48;i++)assert(sata_handshake_step(&wait,2,true)==SATA_HANDSHAKE_ADVANCED);
        saved=wait;assert(!sata_handshake_idle(&wait,2,wait.time+1));
        assert(!memcmp(&wait,&saved,sizeof wait));
    }
    struct sata_handshake active={0};assert(sata_handshake_init(&active,0));
    assert(sata_handshake_step(&active,1,true)==SATA_HANDSHAKE_ADVANCED);
    assert(active.receiver.active);saved=active;
    assert(!sata_handshake_idle(&active,1,active.time+100));
    assert(!memcmp(&saved,&active,sizeof active));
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
    /* Held COMRESET has no negating gap at each six-burst boundary.
     * Release at every possible span boundary finishes a multiple of six. */
    for(unsigned release=0;release<36;release++){
        struct sata_handshake held={0};assert(sata_handshake_init(&held,0));
        assert(sata_handshake_hold_reset(&held,1,true));
        for(unsigned i=0;i<release;i++){
            assert(sata_handshake_step(&held,1,true)==SATA_HANDSHAKE_ADVANCED);
            assert(held.phase==SATA_HANDSHAKE_RESET);
            struct sata_handshake quiet_before=held;
            assert(!sata_handshake_idle(&held,1,held.time+1));
            assert(!memcmp(&quiet_before,&held,sizeof held));
            if(i>=7)assert(held.receiver.detected);
            assert(held.time==(uint64_t)((i+1)/2)*1280+((i+1)%2)*320);
        }
        uint64_t release_time=held.time;
        assert(sata_handshake_hold_reset(&held,1,false));
        assert(held.time==release_time); /* A control write cannot clock the wire. */
        unsigned remaining=12-(release%12);
        for(unsigned i=0;i<remaining;i++){
            assert(sata_handshake_step(&held,1,true)==SATA_HANDSHAKE_ADVANCED);
            assert(held.phase==(i+1==remaining?SATA_HANDSHAKE_INIT:SATA_HANDSHAKE_RESET));
        }
        assert(held.time==(uint64_t)((release/12)+1)*7680+616);
        saved=held;assert(!sata_handshake_hold_reset(&held,1,true));
        assert(!memcmp(&saved,&held,sizeof held));
        for(unsigned i=0;i<36;i++)assert(sata_handshake_step(&held,1,true)==SATA_HANDSHAKE_ADVANCED);
        assert(held.phase==SATA_HANDSHAKE_NEEDS_ALIGN);
    }
    struct sata_handshake held={0};assert(sata_handshake_init(&held,0));
    assert(sata_handshake_hold_reset(&held,1,true));saved=held;
    assert(!sata_handshake_hold_reset(&held,2,false));assert(!memcmp(&saved,&held,sizeof held));
    for(unsigned i=0;i<36;i++)assert(sata_handshake_step(&held,1,false)==SATA_HANDSHAKE_ADVANCED);
    assert(!held.qualified && !held.receiver.detected && held.phase==SATA_HANDSHAKE_RESET);
    assert(sata_handshake_hold_reset(&held,1,false));
    for(unsigned i=0;i<12;i++)assert(sata_handshake_step(&held,1,false)==SATA_HANDSHAKE_ADVANCED);
    assert(sata_handshake_step(&held,1,true)==SATA_HANDSHAKE_WAIT);
    saved=held;assert(!sata_handshake_hold_reset(&held,1,true));
    assert(!memcmp(&saved,&held,sizeof held));
    assert(sata_handshake_restart(&held,held.time));assert(!held.reset_held);
    assert(sata_handshake_hold_reset(&held,held.generation,true));
    assert(sata_handshake_restart(&held,held.time));assert(!held.reset_held);
    struct sata_handshake held_overflow={0};
    assert(sata_handshake_init(&held_overflow,UINT64_MAX-8000));
    assert(sata_handshake_hold_reset(&held_overflow,1,true));
    for(unsigned i=0;i<13;i++)assert(sata_handshake_step(&held_overflow,1,true)==SATA_HANDSHAKE_ADVANCED);
    assert(held_overflow.time==UINT64_MAX && held_overflow.reset_held);
    saved=held_overflow;
    assert(sata_handshake_step(&held_overflow,1,true)==SATA_HANDSHAKE_REJECTED);
    assert(!memcmp(&saved,&held_overflow,sizeof saved));
    h.generation=UINT64_MAX;saved=h;
    assert(!sata_handshake_restart(&h,h.time));
    assert(!memcmp(&saved,&h,sizeof h));
    struct sata_handshake overflow={0};assert(sata_handshake_init(&overflow,UINT64_MAX-10));
    saved=overflow;assert(sata_handshake_step(&overflow,1,true)==SATA_HANDSHAKE_REJECTED);
    assert(!memcmp(&saved,&overflow,sizeof saved));
    assert(!sata_handshake_restart(&overflow,overflow.time-1));
    puts("SATA reset/init/wake handshake requires timed detection and negation; ALIGN remains explicit");
}

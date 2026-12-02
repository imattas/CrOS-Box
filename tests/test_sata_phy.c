#include "sata_phy.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void oob(struct sata_phy *p){
    assert(sata_phy_init(p,0));
    for(unsigned i=0;i<48;i++)assert(sata_phy_step(p,1,3)==SATA_PHY_PROGRESS);
    assert(!sata_phy_ready(p) && p->time==24684);
}
int main(void){
    /* SATA 3.0 4.1.84/14.1.3: offline is host PHY disable, not ATA reset.
     * Cover interruption of each digital initialization boundary and ready. */
    for(unsigned stop=0;stop<=55;stop++){
        struct sata_phy off={0};assert(sata_phy_init(&off,100));
        for(unsigned i=0;i<stop;i++)assert(sata_phy_step(&off,1,3)==
            (i==54?SATA_PHY_READY:SATA_PHY_PROGRESS));
        struct sata_phy before=off;
        assert(!sata_phy_offline(&off,2,off.time));
        assert(!sata_phy_offline(&off,1,off.time-1));
        assert(!memcmp(&off,&before,sizeof off));
        assert(sata_phy_offline(&off,1,off.time));
        assert(off.handshake.generation==2 && !off.host_tx.active);
        assert(off.device_ready==before.device_ready &&
            !memcmp(&off.device_tx,&before.device_tx,sizeof off.device_tx));
        uint32_t status=0;assert(sata_phy_status(&off,&status) && status==4);
        assert(!sata_phy_ready(&off));before=off;
        assert(!sata_phy_hold_reset(&off,2,true));
        assert(sata_phy_step(&off,1,3)==SATA_PHY_REJECTED);
        for(unsigned delivered=0;delivered<4;delivered++)
            assert(sata_phy_step(&off,2,delivered)==SATA_PHY_WAIT);
        assert(!memcmp(&off,&before,sizeof off));
        assert(sata_phy_offline(&off,2,off.time)); /* Idempotent. */
        assert(!memcmp(&off,&before,sizeof off));
        assert(sata_phy_restart(&off,off.time));
        assert(off.handshake.generation==3);
        assert(sata_phy_step(&off,2,3)==SATA_PHY_REJECTED);
        for(unsigned i=0;i<55;i++)assert(sata_phy_step(&off,3,3)==
            (i==54?SATA_PHY_READY:SATA_PHY_PROGRESS));
        assert(sata_phy_status(&off,&status) && status==0x113);
        off.handshake.generation=UINT64_MAX;before=off;
        assert(!sata_phy_offline(&off,UINT64_MAX,off.time));
        assert(!memcmp(&off,&before,sizeof off));
    }
    assert(!sata_phy_offline(NULL,1,0));
    struct sata_phy uninitialized={0};assert(!sata_phy_offline(&uninitialized,1,0));
    struct sata_phy held={0};assert(sata_phy_init(&held,0));
    assert(sata_phy_hold_reset(&held,1,true));
    for(unsigned i=0;i<24;i++){
        assert(sata_phy_step(&held,1,3)==SATA_PHY_PROGRESS);
        uint32_t status=~0u;assert(sata_phy_status(&held,&status) && status==0);
        assert(!sata_phy_ready(&held) && !held.host_tx.active && !held.device_tx.active);
    }
    struct sata_phy held_before=held;
    assert(!sata_phy_hold_reset(&held,2,false));assert(!memcmp(&held,&held_before,sizeof held));
    assert(sata_phy_hold_reset(&held,1,false));assert(held.time==15360);
    for(unsigned i=0;i<55;i++)assert(sata_phy_step(&held,1,3)==(i==54?SATA_PHY_READY:SATA_PHY_PROGRESS));
    assert(held.time==15360+25244 && sata_phy_ready(&held));
    held_before=held;assert(!sata_phy_hold_reset(&held,1,true));
    assert(!memcmp(&held,&held_before,sizeof held));
    assert(sata_phy_restart(&held,held.time));assert(!held.handshake.reset_held);
    assert(sata_phy_hold_reset(&held,held.handshake.generation,true));
    assert(sata_phy_restart(&held,held.time));assert(!held.handshake.reset_held);
    struct sata_phy p={0};oob(&p);
    struct sata_phy aligning=p;
    assert(!sata_phy_idle(&p,1,p.time+1));assert(!memcmp(&aligning,&p,sizeof p));
    for(unsigned i=0;i<7;i++){
        assert(sata_phy_step(&p,1,3)==(i==6?SATA_PHY_READY:SATA_PHY_PROGRESS));
        assert(sata_phy_ready(&p)==(i==6));
        assert(p.device_tx.word==(i<4?SATA_PHY_ALIGN:SATA_PHY_SYNC));
        assert(p.device_tx.control==1);
        assert(p.host_tx.word==(i?SATA_PHY_ALIGN:SATA_PHY_D10));
    }
    assert(p.time==25244);
    for(unsigned i=0;i<258;i++){
        assert(sata_phy_step(&p,1,3)==SATA_PHY_READY);
        assert(p.host_tx.word==(i%256<2?SATA_PHY_ALIGN:SATA_PHY_SYNC));
    }
    struct sata_phy saved=p;
    assert(sata_phy_step(&p,1,1)==SATA_PHY_UNSUPPORTED);
    assert(!memcmp(&saved,&p,sizeof p));
    assert(sata_phy_restart(&p,p.time));
    saved=p;assert(sata_phy_step(&p,1,3)==SATA_PHY_REJECTED);
    assert(!memcmp(&saved,&p,sizeof p) && !sata_phy_ready(&p));
    struct sata_phy interrupted={0};oob(&interrupted);
    struct sata_phy device_loss={0};oob(&device_loss);
    for(unsigned i=0;i<2;i++)assert(sata_phy_step(&device_loss,1,3)==SATA_PHY_PROGRESS);
    assert(device_loss.device_ready && !device_loss.host_ready);saved=device_loss;
    assert(sata_phy_step(&device_loss,1,2)==SATA_PHY_UNSUPPORTED);
    assert(!memcmp(&saved,&device_loss,sizeof saved));
    for(unsigned i=0;i<5;i++)assert(sata_phy_step(&interrupted,1,3)==SATA_PHY_PROGRESS);
    assert(interrupted.sync_count==1);
    assert(sata_phy_step(&interrupted,1,1)==SATA_PHY_PROGRESS);
    assert(!interrupted.sync_count);
    for(unsigned i=0;i<3;i++)assert(sata_phy_step(&interrupted,1,3)==
        (i==2?SATA_PHY_READY:SATA_PHY_PROGRESS));
    struct sata_phy timeout={0};oob(&timeout);
    for(unsigned i=0;i<32768;i++){
        assert(sata_phy_step(&timeout,1,1)==(i==32767?SATA_PHY_RESTARTED:SATA_PHY_PROGRESS));
        if(i==2046)assert(!timeout.device_error);
        if(i==2047)assert(timeout.device_error);
        assert(!sata_phy_ready(&timeout));
    }
    assert(timeout.handshake.generation==2 && timeout.handshake.phase==SATA_HANDSHAKE_RESET);
    struct sata_phy no_host={0};oob(&no_host);
    for(unsigned i=0;i<2048;i++)assert(sata_phy_step(&no_host,1,2)==SATA_PHY_PROGRESS);
    assert(no_host.host_locked && no_host.device_error && !sata_phy_ready(&no_host));
    saved=no_host;assert(sata_phy_step(&no_host,1,4)==SATA_PHY_REJECTED);
    assert(!memcmp(&saved,&no_host,sizeof saved));
    no_host.time=UINT64_MAX-79;saved=no_host;
    assert(sata_phy_step(&no_host,1,3)==SATA_PHY_REJECTED);
    assert(!memcmp(&saved,&no_host,sizeof saved));
    no_host.handshake.generation=UINT64_MAX;saved=no_host;
    assert(!sata_phy_restart(&no_host,no_host.time));
    assert(!memcmp(&saved,&no_host,sizeof saved));
    struct sata_phy absent={0};assert(sata_phy_init(&absent,0));
    for(unsigned i=0;i<12;i++)assert(sata_phy_step(&absent,1,0)==SATA_PHY_PROGRESS);
    saved=absent;assert(sata_phy_step(&absent,1,3)==SATA_PHY_WAIT);
    assert(!memcmp(&saved,&absent,sizeof saved) && !sata_phy_ready(&absent));
    for(unsigned phase=1;phase<4;phase++){
        struct sata_phy stalled={0};assert(sata_phy_init(&stalled,0));
        for(unsigned i=0;i<phase*12;i++)assert(sata_phy_step(&stalled,1,3)==SATA_PHY_PROGRESS);
        for(unsigned i=0;i<12;i++)assert(sata_phy_step(&stalled,1,0)==SATA_PHY_PROGRESS);
        uint32_t before_status,after_status;assert(sata_phy_status(&stalled,&before_status));
        assert(sata_phy_idle(&stalled,1,stalled.time+30000000));
        assert(sata_phy_status(&stalled,&after_status) && before_status==after_status);
        assert(!sata_phy_ready(&stalled) && stalled.handshake.generation==1);
        if(phase>=2)assert(after_status==1);
    }
    /* Propagate explicit idle clocks through PHY and handshake together. */
    assert(sata_phy_idle(&absent,1,absent.time+30000000));
    assert(absent.time==saved.time+30000000 && absent.handshake.time==absent.time);
    assert(!sata_phy_ready(&absent));
    uint32_t det;assert(sata_phy_status(&absent,&det) && det==0);
    saved=absent;
    assert(!sata_phy_idle(&absent,2,absent.time+1));
    assert(!sata_phy_idle(&absent,1,absent.time-1));
    assert(!memcmp(&saved,&absent,sizeof absent));
    assert(sata_phy_idle(&absent,1,UINT64_MAX));
    assert(absent.time==UINT64_MAX && absent.handshake.receiver.last_time==UINT64_MAX);
    saved=absent;assert(sata_phy_idle(&absent,1,UINT64_MAX));
    assert(!memcmp(&saved,&absent,sizeof absent));
    struct sata_phy recover={0};assert(sata_phy_init(&recover,0));
    saved=recover;assert(!sata_phy_idle(&recover,1,1));
    assert(!memcmp(&saved,&recover,sizeof recover));
    for(unsigned i=0;i<12;i++)assert(sata_phy_step(&recover,1,0)==SATA_PHY_PROGRESS);
    assert(sata_phy_idle(&recover,1,recover.time+30000000));
    assert(sata_phy_restart(&recover,recover.time));
    for(unsigned i=0;i<55;i++)assert(sata_phy_step(&recover,2,3)==
        (i==54?SATA_PHY_READY:SATA_PHY_PROGRESS));
    saved=recover;assert(!sata_phy_idle(&recover,2,recover.time+1));
    assert(!memcmp(&saved,&recover,sizeof recover));
    assert(sata_phy_offline(&recover,2,recover.time));saved=recover;
    assert(!sata_phy_idle(&recover,3,recover.time+1));
    assert(!memcmp(&saved,&recover,sizeof recover));
    puts("Gen1 decoded ALIGN/SYNC negotiation, paired idle ALIGN, loss and timeout tests passed");
}

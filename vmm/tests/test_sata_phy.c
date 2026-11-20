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
    puts("Gen1 decoded ALIGN/SYNC negotiation, paired idle ALIGN, loss and timeout tests passed");
}

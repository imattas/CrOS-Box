#include "sata_phy.h"
static bool valid(const struct sata_phy *p){
    return p && p->handshake.initialized && p->handshake.generation &&
        p->time>=p->handshake.time && p->host_wait_words<=32768 &&
        p->device_align_words<=2048 && p->sync_count<=3 &&
        (!p->host_ready || (p->host_locked && p->sync_count==3)) &&
        !(p->device_ready && p->device_error);
}
bool sata_phy_init(struct sata_phy *p,uint64_t now){
    if(!p || p->handshake.initialized)return false;
    struct sata_phy next={.time=now};
    if(!sata_handshake_init(&next.handshake,now))return false;
    *p=next;return true;
}
bool sata_phy_restart(struct sata_phy *p,uint64_t now){
    if(!valid(p) || now<p->time)return false;
    struct sata_phy next={.handshake=p->handshake,.time=now};
    if(!sata_handshake_restart(&next.handshake,now))return false;
    *p=next;return true;
}
bool sata_phy_hold_reset(struct sata_phy *p,uint64_t generation,bool asserted){
    return valid(p) && !p->offline && sata_handshake_hold_reset(&p->handshake,generation,asserted);
}
bool sata_phy_offline(struct sata_phy *p,uint64_t generation,uint64_t now){
    if(!valid(p) || generation!=p->handshake.generation || now<p->time)return false;
    if(p->offline)return now==p->time;
    if(generation==UINT64_MAX)return false;
    struct sata_phy next=*p;
    next.offline=true;next.time=now;next.handshake.generation++;
    next.handshake.reset_held=false;next.host_ready=false;next.host_locked=false;
    next.sync_count=0;next.host_tx=(struct sata_phy_word){0};
    *p=next;return true;
}
bool sata_phy_ready(const struct sata_phy *p){
    return valid(p) && !p->offline && p->handshake.phase==SATA_HANDSHAKE_NEEDS_ALIGN &&
        p->host_ready && p->device_ready;
}
bool sata_phy_status(const struct sata_phy *p,uint32_t *sstatus){
    if(!valid(p) || !sstatus || p->handshake.phase<SATA_HANDSHAKE_RESET ||
       p->handshake.phase>SATA_HANDSHAKE_NEEDS_ALIGN)return false;
    if(p->offline){*sstatus=4;return true;}
    bool present=p->handshake.phase>=SATA_HANDSHAKE_HOST_WAKE ||
        (p->handshake.phase==SATA_HANDSHAKE_INIT && p->handshake.qualified);
    *sstatus=sata_phy_ready(p)?0x113u:present?1u:0u;return true;
}
static struct sata_phy_word word(uint32_t v){
    return (struct sata_phy_word){v,v==SATA_PHY_D10?0:1,true};
}
static bool align(struct sata_phy_word w){return w.active && w.control==1 && w.word==SATA_PHY_ALIGN;}
static bool nonalign(struct sata_phy_word w){
    return w.active && w.control==1 && (w.word&255)==0x7c;
}
enum sata_phy_result sata_phy_step(struct sata_phy *p,uint64_t generation,unsigned delivered){
    if(!valid(p) || generation!=p->handshake.generation || delivered>3)return SATA_PHY_REJECTED;
    if(p->offline)return SATA_PHY_WAIT;
    struct sata_phy next=*p;
    if(p->handshake.phase!=SATA_HANDSHAKE_NEEDS_ALIGN){
        unsigned direction=(p->handshake.phase==SATA_HANDSHAKE_RESET ||
            p->handshake.phase==SATA_HANDSHAKE_HOST_WAKE)?1:2;
        enum sata_handshake_result r=sata_handshake_step(&next.handshake,generation,(delivered&direction)!=0);
        if(r==SATA_HANDSHAKE_WAIT)return SATA_PHY_WAIT;
        if(r!=SATA_HANDSHAKE_ADVANCED)return SATA_PHY_REJECTED;
        next.time=next.handshake.time;*p=next;return SATA_PHY_PROGRESS;
    }
    if((p->device_ready && !(delivered&1)) || (p->host_ready && !(delivered&2)))
        return SATA_PHY_UNSUPPORTED;
    if(p->time>UINT64_MAX-80)return SATA_PHY_REJECTED;
    /* SATA 3.0 7.6: first two Link-layer words and every 256-word cycle are
     * paired ALIGN. Initialization ALIGN from the PHY precedes that cycle. */
    next.host_tx=word(!p->host_locked?SATA_PHY_D10:!p->host_ready || p->host_idle<2?
        SATA_PHY_ALIGN:SATA_PHY_SYNC);
    next.device_tx=p->device_error?(struct sata_phy_word){0}:
        word(!p->device_ready || p->device_idle<2?SATA_PHY_ALIGN:SATA_PHY_SYNC);
    struct sata_phy_word to_host=next.device_tx,to_device=next.host_tx;
    if(!(delivered&1))to_device.active=false;
    if(!(delivered&2))to_host.active=false;
    next.time+=80;
    if(!p->host_locked){
        next.host_wait_words++;
        if(align(to_host))next.host_locked=true;
    }else if(!p->host_ready){
        next.sync_count=nonalign(to_host)?p->sync_count+1:0;
        if(next.sync_count==3)next.host_ready=true;
    }
    if(!p->device_ready && !p->device_error){
        next.device_align_words++;
        if(align(to_device))next.device_ready=true;
        else if(next.device_align_words==2048)next.device_error=true;
    }
    if(p->host_ready)next.host_idle++;
    if(p->device_ready)next.device_idle++;
    /* Tables 51/52: no lower speed in this single-rate profile. Device waits
     * in DR_Error; host retries if it never acquired ALIGN by its deadline. */
    if(!next.host_locked && next.host_wait_words==32768){
        if(!sata_phy_restart(&next,next.time))return SATA_PHY_REJECTED;
        *p=next;return SATA_PHY_RESTARTED;
    }
    *p=next;return sata_phy_ready(p)?SATA_PHY_READY:SATA_PHY_PROGRESS;
}

bool sata_phy_idle(struct sata_phy *p,uint64_t generation,uint64_t now){
    if(!valid(p) || p->offline || generation!=p->handshake.generation || now<p->time)return false;
    struct sata_phy next=*p;
    if(!sata_handshake_idle(&next.handshake,generation,now))return false;
    next.time=now;*p=next;return true;
}

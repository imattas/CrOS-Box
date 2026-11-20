#include "sata_oob.h"
static bool kind_valid(enum sata_oob_kind k){return k==SATA_OOB_RESET_INIT || k==SATA_OOB_WAKE;}
static uint64_t minimum(enum sata_oob_kind k){return k==SATA_OOB_WAKE?105:525;}
static uint64_t maximum(enum sata_oob_kind k){return k==SATA_OOB_WAKE?525:1575;}
/* SATA 3.0 7.5.1/Table 49 and 7.5.1.2/4: 160 UI burst; 480/160 UI idle.
 * Receive off intervals: 175..525 ns reset/init, 35..175 ns wake. */
bool sata_oob_tx_span(enum sata_oob_kind k,uint32_t bursts,uint64_t index,struct sata_oob_span *out){
    if(!out || !kind_valid(k) || bursts<6 || bursts%6 || index>=2*(uint64_t)bursts)return false;
    bool active=(index&1)==0;
    uint64_t ticks=active?320:index==2*(uint64_t)bursts-1?maximum(k)+1:k==SATA_OOB_WAKE?320:960;
    *out=(struct sata_oob_span){active,ticks};return true;
}
static bool valid(const struct sata_oob_rx *r){
    return r && r->initialized && kind_valid(r->kind) && r->generation &&
        r->edge_time<=r->last_time && r->bursts<=4 && r->detected==(r->bursts==4);
}
bool sata_oob_rx_init(struct sata_oob_rx *r,enum sata_oob_kind k,uint64_t now){
    if(!r || r->initialized || !kind_valid(k))return false;
    *r=(struct sata_oob_rx){.kind=k,.generation=1,.last_time=now,.edge_time=now,.initialized=true};return true;
}
bool sata_oob_rx_reset(struct sata_oob_rx *r,uint64_t now){
    if(!valid(r) || now<r->last_time || r->generation==UINT64_MAX)return false;
    *r=(struct sata_oob_rx){.kind=r->kind,.generation=r->generation+1,
        .last_time=now,.edge_time=now,.initialized=true};return true;
}
bool sata_oob_rx_sample(struct sata_oob_rx *r,uint64_t generation,uint64_t now,bool active){
    if(!valid(r) || generation!=r->generation || now<r->last_time ||
       (r->sampled && active!=r->active && now==r->edge_time))return false;
    struct sata_oob_rx next=*r;
    uint64_t elapsed=now-r->edge_time;
    if(!r->active && (elapsed>maximum(r->kind) || (active && elapsed<minimum(r->kind))))
        next.bursts=0;
    if(r->active && !active && next.bursts<4)next.bursts++;
    if(active!=r->active)next.edge_time=now;
    next.active=active;next.detected=next.bursts==4;next.last_time=now;next.sampled=true;
    *r=next;return true;
}

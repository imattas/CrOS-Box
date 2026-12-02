#include "e1000_rx_dma.h"
#include <string.h>
static uint64_t le64(const uint8_t *p) {
    uint64_t v=0;for(unsigned i=0;i<8;i++)v|=(uint64_t)p[i]<<(8*i);return v;
}
static void put16(uint8_t *p,uint16_t v) {p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static bool overlap(uint64_t a,uint64_t n,uint64_t b,uint64_t k) {
    return a<=b?b-a<n:a-b<k; /* no end-address overflow */
}
bool e1000_rx_dma(struct guest_memory *m,struct e1000_rx_ring *r,bool enabled,
                  bool master,const uint8_t *packet,size_t length,const struct e1000_rx_metadata *meta) {
    if(!m || !m->data || !r || !meta || !packet || !enabled || !master ||
       !length || length>65535 || (meta->status&0x13) || (meta->errors&0x1e) ||
       (!(meta->status&8) && meta->vlan_tci) ||
       ((meta->errors&0x40) && !(meta->status&0x40)) ||
       ((meta->errors&0x20) && !(meta->status&0x20)))return false;
    if(overlap((uintptr_t)packet,length,(uintptr_t)m->data,m->size))return false;
    if((r->base&15) || !r->bytes || (r->bytes&127) || r->bytes>0xfff80)return false;
    unsigned size=r->buffer_size;
    if(size!=256 && size!=512 && size!=1024 && size!=2048 &&
       size!=4096 && size!=8192 && size!=16384)return false;
    unsigned count=r->bytes/16;
    if(r->head>=count || r->tail>=count)return false;
    unsigned available=(r->tail+count-r->head)%count;
    unsigned needed=(unsigned)((length+size-1)/size);
    if(needed>available)return false;
    uint8_t *ring=guest_ptr(m,r->base,r->bytes);if(!ring)return false;
    /* <=256 entries: supported max packet 65535, smallest buffer 256. */
    struct {uint8_t *desc,*buffer;uint64_t address;uint16_t bytes;} plan[256];
    size_t remaining=length;
    for(unsigned i=0;i<needed;i++) {
        uint8_t *d=ring+16*((r->head+i)%count);
        uint64_t address=le64(d);
        unsigned bytes=remaining<size?(unsigned)remaining:size;
        uint8_t *buffer=guest_ptr(m,address,bytes);
        if(!address || !buffer || (d[12]&1) || overlap(address,bytes,r->base,r->bytes))return false;
        for(unsigned j=0;j<i;j++)
            if(overlap(address,bytes,plan[j].address,plan[j].bytes))return false;
        plan[i].desc=d;plan[i].buffer=buffer;plan[i].address=address;
        plan[i].bytes=(uint16_t)bytes;remaining-=bytes;
    }
    /* All vCPUs stopped: no guest observes intermediate host stores. No
     * modeled transaction can fail after RAM preflight; not PCI bus atomicity. */
    size_t offset=0;
    for(unsigned i=0;i<needed;i++) {
        memcpy(plan[i].buffer,packet+offset,plan[i].bytes);offset+=plan[i].bytes;
    }
    for(unsigned i=0;i<needed;i++) {
        uint8_t *d=plan[i].desc;put16(d+8,plan[i].bytes);
        if(i==0)put16(d+10,meta->checksum);
        bool last=i+1==needed;
        if(last) {d[13]=meta->errors;put16(d+14,(meta->status&8)?meta->vlan_tci:0);}
        d[12]=last?(uint8_t)(meta->status|3):1;
        r->head=(uint16_t)((r->head+1)%count);
    }
    return true;
}

#include "e1000_tx_dma.h"
#include <stdlib.h>
#include <string.h>

static uint16_t rd16(const uint8_t *p) { uint16_t v; memcpy(&v,p,2); return v; }
static uint64_t rd64(const uint8_t *p) { uint64_t v; memcpy(&v,p,8); return v; }
static bool overlap(uint64_t a,uint64_t n,uint64_t b,uint64_t k) {
    return a<=b ? b-a<n : a-b<k;
}

bool e1000_tx_dma(struct guest_memory *m,struct e1000_tx_ring *r,bool enabled,
                  bool master,e1000_tx_sink sink,void *ctx) {
    if(!m || !m->data || !r || !sink || !enabled || !master ||
       (r->base&15) || !r->bytes || (r->bytes&15) || r->bytes>0xfff80u)
        return false;
    unsigned count=r->bytes/16;
    if(r->head>=count || r->tail>=count)return false;
    if(r->head==r->tail)return true;

    /* Plan one packet. Legacy descriptors use EOP to delimit a frame. */
    uint8_t *packet=malloc(65535); if(!packet)return false;
    uint16_t indices[4096]; unsigned used=0; size_t total=0; bool eop=false;
    unsigned cursor=r->head;
    while(cursor!=r->tail) {
        if(used==sizeof(indices)/sizeof(indices[0])){free(packet);return false;}
        uint8_t *d=guest_ptr(m,r->base+16u*cursor,16); if(!d){free(packet);return false;}
        uint64_t address=rd64(d); uint16_t length=rd16(d+8); uint8_t command=d[11];
        /* 82540 legacy data descriptors: EOP/IFCS/IC/RS/RPS/IDE are the
         * supported command bits in this serialized path. DEXT/VLE and
         * checksum/segmentation modes require separate descriptor semantics. */
        if(!address || !length || (d[12]&1) || (command&~0x9fu))
            {free(packet);return false;}
        if(total>65535u-length || overlap(address,length,r->base,r->bytes))
            {free(packet);return false;}
        uint8_t *src=guest_ptr(m,address,length); if(!src){free(packet);return false;}
        for(unsigned i=0;i<used;i++) {
            uint8_t *old=guest_ptr(m,r->base+16u*indices[i],16);
            uint64_t olda=rd64(old); uint16_t oldn=rd16(old+8);
            if(overlap(address,length,olda,oldn)){free(packet);return false;}
        }
        memcpy(packet+total,src,length); total+=length; indices[used++]=(uint16_t)cursor;
        eop=(command&1)!=0;
        cursor=(cursor+1)%count;
        if(eop)break;
    }
    if(!eop || !total || !sink(ctx,packet,total)){free(packet);return false;}
    for(unsigned i=0;i<used;i++) {
        uint8_t *d=guest_ptr(m,r->base+16u*indices[i],16);
        d[12]|=1; /* DD: packet was accepted by the external sink. */
    }
    r->head=cursor; free(packet); return true;
}

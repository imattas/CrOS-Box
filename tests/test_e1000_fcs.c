#include "e1000_fcs.h"
#include "e1000_rx_completion.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t frame[1523],ram[4096];
static unsigned asserted;
static void line(void *p,bool high) {
    (void)p;if(high){asserted++;assert(ram[140]==3);}
}
static void vector(size_t data,uint32_t crc) {
    for(size_t i=0;i<data;i++)frame[i]=(uint8_t)i;
    for(unsigned i=0;i<4;i++)frame[data+i]=(uint8_t)(crc>>(8*i));
}
int main(void) {
    /* Independent Python zlib.crc32(bytes(i%256 for i in range(n))) vectors. */
    const size_t lengths[]={60,1518};const uint32_t crc[]={0xb0ec7fee,0x697cfcc4};
    struct e1000_fcs_result out;
    for(unsigned v=0;v<2;v++)for(unsigned strip=0;strip<2;strip++)
    for(unsigned sbp=0;sbp<2;sbp++) {
        size_t n=lengths[v]+4;vector(lengths[v],crc[v]);
        uint8_t copy[1523];memcpy(copy,frame,sizeof copy);
        assert(e1000_receive_fcs(frame,n,strip,sbp,&out));
        assert(out.crc_valid && out.passes_crc && !out.errors && out.length==n-4*strip);
        assert(!memcmp(copy,frame,sizeof copy));
        /* Every individual data and FCS bit must be covered by the check. */
        for(size_t bit=0;bit<n*8;bit++) {
            frame[bit/8]^=(uint8_t)(1u<<(bit%8));
            assert(e1000_receive_fcs(frame,n,strip,sbp,&out));
            assert(!out.crc_valid && out.passes_crc==(sbp!=0));
            assert(out.errors==(sbp?1:0) && out.length==n-4*strip);
            frame[bit/8]^=(uint8_t)(1u<<(bit%8));
        }
    }
    vector(60,crc[0]);
    for(size_t n=0;n<64;n++) {
        memset(&out,0xa5,sizeof out);struct e1000_fcs_result before=out;
        assert(!e1000_receive_fcs(frame,n,true,false,&out));
        assert(!memcmp(&before,&out,sizeof out));
    }
    assert(!e1000_receive_fcs(frame,1523,true,false,&out));
    assert(!e1000_receive_fcs(NULL,64,true,false,&out));
    assert(!e1000_receive_fcs(frame,64,true,false,NULL));
    /* Real DMA retains/omits exactly the FCS bytes. Bad CRC never becomes a
     * completion unless SBP explicitly admits it; CE reaches the descriptor. */
    for(unsigned strip=0;strip<2;strip++)for(unsigned sbp=0;sbp<2;sbp++)
    for(unsigned corrupt=0;corrupt<2;corrupt++) {
        vector(60,crc[0]);if(corrupt)frame[40]^=1;
        memset(ram,0,sizeof ram);ram[128]=0;ram[129]=4;asserted=0;
        struct guest_memory mem={ram,sizeof ram};
        struct e1000_rx_ring ring={128,128,256,0,1};
        struct e1000_interrupt irq;
        struct e1000_rx_notification notify={0,0,0};
        assert(e1000_interrupt_init(&irq,0x80,line,NULL));
        assert(e1000_receive_fcs(frame,64,strip,sbp,&out));
        if(out.passes_crc) {
            struct e1000_rx_metadata meta={0,0,0,out.errors};
            assert(e1000_rx_complete(&mem,&ring,true,true,frame,out.length,&meta,&notify,&irq));
            assert(asserted==1 && irq.causes==0x80 && ring.head==1);
            assert(ram[136]==out.length && ram[141]==(corrupt?1:0));
            assert(!memcmp(ram+1024,frame,out.length));
            for(size_t i=out.length;i<64;i++)assert(ram[1024+i]==0);
        } else assert(!asserted && !irq.causes && !ring.head && !ram[140]);
    }
    puts("E1000 FCS validation, SBP/SECRC and real completion tests passed");
}

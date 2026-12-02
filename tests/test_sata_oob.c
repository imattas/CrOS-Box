#include "sata_oob.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void){
    for(unsigned kind=0;kind<2;kind++){
        struct sata_oob_rx rx={0};assert(sata_oob_rx_init(&rx,kind,0));
        uint64_t time=0;
        for(unsigned i=0;i<12;i++){
            struct sata_oob_span span;
            assert(sata_oob_tx_span(kind,6,i,&span));
            assert(span.active==(i%2==0));
            assert(sata_oob_rx_sample(&rx,rx.generation,time,span.active));
            if(i<7)assert(!rx.detected);
            if(i>=7)assert(rx.detected);
            assert(span.ticks==(i%2==0?320u:i==11?(kind?526u:1576u):(kind?320u:960u)));
            time+=span.ticks;
        }
        assert(sata_oob_rx_sample(&rx,rx.generation,time,false));
        assert(!rx.detected && rx.bursts==0);
        struct sata_oob_span span;
        assert(!sata_oob_tx_span(kind,6,12,&span));
        assert(!sata_oob_tx_span(kind,5,0,&span));
        assert(!sata_oob_tx_span(kind,7,0,&span));
        struct sata_oob_rx before=rx;
        assert(!sata_oob_rx_sample(&rx,rx.generation,time-1,true));
        assert(!memcmp(&before,&rx,sizeof rx));
        uint64_t stale=rx.generation;
        assert(sata_oob_rx_reset(&rx,time));
        before=rx;assert(!sata_oob_rx_sample(&rx,stale,time+1,true));
        assert(!memcmp(&before,&rx,sizeof rx));
    }
    /* Wrong spacing must never qualify the other signal. */
    for(unsigned kind=0;kind<2;kind++){
        struct sata_oob_rx rx={0};assert(sata_oob_rx_init(&rx,kind,0));
        uint64_t time=0;
        for(unsigned i=0;i<12;i++){
            struct sata_oob_span span;assert(sata_oob_tx_span(!kind,6,i,&span));
            assert(sata_oob_rx_sample(&rx,rx.generation,time,span.active));
            assert(!rx.detected);time+=span.ticks;
        }
    }
    /* Exact receive thresholds, both sides of each boundary, and no polling
     * shortcut: idle/active samples alone cannot fabricate missing edges. */
    for(unsigned kind=0;kind<2;kind++){
        uint64_t low=kind?105:525,high=kind?525:1575;
        uint64_t gaps[]={low-1,low,high,high+1};
        for(unsigned g=0;g<4;g++){
            struct sata_oob_rx rx={0};assert(sata_oob_rx_init(&rx,kind,0));
            uint64_t time=0;
            for(unsigned pulse=0;pulse<4;pulse++){
                assert(sata_oob_rx_sample(&rx,1,time,true));
                assert(sata_oob_rx_sample(&rx,1,time+100,true));
                assert(sata_oob_rx_sample(&rx,1,time+320,false));
                time+=320+gaps[g];
            }
            assert(rx.detected==(g==1 || g==2));
            assert(sata_oob_rx_sample(&rx,1,rx.edge_time+high+1,false));
            assert(!rx.detected && !rx.bursts);
        }
        struct sata_oob_rx rx={0};assert(sata_oob_rx_init(&rx,kind,0));
        assert(sata_oob_rx_sample(&rx,1,0,true));
        struct sata_oob_rx before=rx;
        assert(!sata_oob_rx_sample(&rx,1,0,false));
        assert(!memcmp(&before,&rx,sizeof rx));
        assert(sata_oob_rx_sample(&rx,1,UINT64_MAX,true));
        assert(!rx.detected && !rx.bursts);
        rx.generation=UINT64_MAX;before=rx;
        assert(!sata_oob_rx_reset(&rx,UINT64_MAX));
        assert(!memcmp(&before,&rx,sizeof rx));
    }
    puts("SATA OOB digital timing, qualification, negation and stale samples passed");
}

#include "ahci_receive.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static struct ahci_receive port(void) {
    struct ahci_receive p={0};
    p.generation=1;p.tfd=0x80;p.signature=UINT32_MAX;
    p.update_signature=true;p.slot=3;p.ci=0x88;
    p.command_list=0x400;p.fis_base=0x1000;p.address64=true;
    p.transferred=512;
    return p;
}
static void response(uint8_t f[20],uint8_t status,bool irq) {
    memset(f,0,20);f[0]=0x34;f[1]=irq?0x40:0;
    f[2]=status;f[3]=1;f[4]=1;f[12]=1;
}
static uint32_t u32(const uint8_t *p) {
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
int main(void) {
    struct guest_memory m={calloc(1,0x2000),0x2000};assert(m.data);
    uint8_t f[20];response(f,0x40,true);
    struct ahci_receive p=port();
    /* Stopped reception owns a copy; FRE gates DMA, not signature receipt. */
    assert(ahci_receive_d2h(&p,1,false,f,20)==AHCI_RECEIVE_ACCEPTED);
    assert(p.pending && p.signature==0x101 && p.tfd==0x80 && !p.update_signature);
    memset(f,0xff,20);
    assert(ahci_receive_publish(&p,&m,1,false)==AHCI_RECEIVE_DEFERRED);
    assert(m.data[0x1040]==0 && p.tfd==0x80);
    response(f,0x40,true);
    assert(ahci_receive_d2h(&p,1,false,f,20)==AHCI_RECEIVE_BUSY);
    assert(ahci_receive_publish(&p,&m,1,true)==AHCI_RECEIVE_PUBLISHED);
    assert(!p.pending && p.tfd==0x140 && !memcmp(m.data+0x1040,f,20));
    assert(p.ci==0x88 && p.interrupt_status==0); /* stopped path has no completion IRQ */
    assert(ahci_receive_publish(&p,&m,1,true)==AHCI_RECEIVE_REJECTED);

    p=port();memset(m.data,0,m.size);
    assert(ahci_receive_d2h(&p,1,false,f,20)==AHCI_RECEIVE_ACCEPTED);
    assert(ahci_receive_publish(&p,&m,1,false)==AHCI_RECEIVE_DEFERRED);
    p.fis_base=0x1800; /* FRE still clear: software may configure its buffer. */
    assert(ahci_receive_publish(&p,&m,1,true)==AHCI_RECEIVE_PUBLISHED);
    assert(!memcmp(m.data+0x1840,f,20) && m.data[0x1040]==0 && p.signature==0x101);

    /* Running command: real RFIS and PRDBC writes precede CI completion. */
    p=port();assert(ahci_receive_d2h(&p,1,true,f,20)==AHCI_RECEIVE_ACCEPTED);
    assert(p.tfd==0x80 && p.signature==UINT32_MAX && p.ci==0x88);
    assert(ahci_receive_publish(&p,&m,1,false)==AHCI_RECEIVE_UNSUPPORTED);
    assert(ahci_receive_publish(&p,&m,1,true)==AHCI_RECEIVE_PUBLISHED);
    assert(p.tfd==0x140 && p.signature==0x101 && p.ci==0x80 && p.slot==32);
    assert(p.interrupt_status==1 && u32(m.data+0x464)==512);
    assert(!memcmp(m.data+0x1040,f,20));

    /* No taskfile ownership: acknowledge but don't publish or update. */
    p=port();p.tfd=0x40;struct ahci_receive before=p;
    assert(ahci_receive_d2h(&p,1,false,f,20)==AHCI_RECEIVE_IGNORED);
    assert(!memcmp(&p,&before,sizeof(p)));
    p.tfd=8;assert(ahci_receive_d2h(&p,1,false,f,20)==AHCI_RECEIVE_ACCEPTED);

    /* Error completion preserves CI/PRDBC and reports fatal taskfile state. */
    memset(m.data,0x5a,m.size);p=port();response(f,0x41,true);
    assert(ahci_receive_d2h(&p,1,true,f,20)==AHCI_RECEIVE_ACCEPTED);
    assert(ahci_receive_publish(&p,&m,1,true)==AHCI_RECEIVE_PUBLISHED);
    assert(p.fatal_taskfile && p.interrupt_status==(1u<<30) && p.ci==0x88);
    assert(p.signature==UINT32_MAX && u32(m.data+0x464)==0x5a5a5a5a);
    assert(ahci_receive_d2h(&p,1,true,f,20)==AHCI_RECEIVE_UNSUPPORTED);

    /* BSY/DRQ retained: no command retirement or DHRS, even with I set. */
    p=port();response(f,0x48,true);
    assert(ahci_receive_d2h(&p,1,true,f,20)==AHCI_RECEIVE_ACCEPTED);
    assert(ahci_receive_publish(&p,&m,1,true)==AHCI_RECEIVE_PUBLISHED);
    assert(p.ci==0x88 && p.slot==3 && !p.interrupt_status && p.signature==0x101);
    p=port();response(f,0x40,false);p.update_signature=false;p.signature=0x12345678;
    assert(ahci_receive_d2h(&p,1,true,f,20)==AHCI_RECEIVE_ACCEPTED);
    assert(ahci_receive_publish(&p,&m,1,true)==AHCI_RECEIVE_PUBLISHED);
    assert(!p.interrupt_status && p.signature==0x12345678);

    /* Bad destinations fail before DMA, TFD, CI or interrupt changes. */
    p=port();p.fis_base=0x2000;
    assert(ahci_receive_d2h(&p,1,true,f,20)==AHCI_RECEIVE_ACCEPTED);before=p;
    uint8_t saved[0x2000];memcpy(saved,m.data,sizeof(saved));
    assert(ahci_receive_publish(&p,&m,1,true)==AHCI_RECEIVE_DMA_FAULT);
    assert(!memcmp(&p,&before,sizeof(p)) && !memcmp(saved,m.data,sizeof(saved)));
    p.fis_base=0x1001;
    assert(ahci_receive_publish(&p,&m,1,true)==AHCI_RECEIVE_DMA_FAULT);
    p.fis_base=0x1000;p.command_list=0x2000;
    assert(ahci_receive_publish(&p,&m,1,true)==AHCI_RECEIVE_DMA_FAULT);
    assert(!memcmp(saved,m.data,sizeof(saved)));

    p=port();p.fis_base=0x400; /* aliased list/FIS storage is unsupported */
    assert(ahci_receive_d2h(&p,1,true,f,20)==AHCI_RECEIVE_ACCEPTED);
    assert(ahci_receive_publish(&p,&m,1,true)==AHCI_RECEIVE_UNSUPPORTED);
    assert(!memcmp(saved,m.data,sizeof(saved)));

    /* Full 256-byte destination must fit; upper halves ignored only for S64A=0. */
    p=port();p.fis_base=UINT64_C(0x100001000);p.command_list=UINT64_C(0x100000400);
    p.address64=false;
    assert(ahci_receive_d2h(&p,1,true,f,20)==AHCI_RECEIVE_ACCEPTED);
    assert(ahci_receive_publish(&p,&m,1,true)==AHCI_RECEIVE_PUBLISHED);
    p=port();p.fis_base=UINT64_C(0xfffffffffffff000);
    assert(ahci_receive_d2h(&p,1,false,f,20)==AHCI_RECEIVE_ACCEPTED);
    assert(ahci_receive_publish(&p,&m,1,true)==AHCI_RECEIVE_DMA_FAULT);
    p=port();struct guest_memory short_mem={m.data,0x10f0};
    assert(ahci_receive_d2h(&p,1,false,f,20)==AHCI_RECEIVE_ACCEPTED);
    assert(ahci_receive_publish(&p,&short_mem,1,true)==AHCI_RECEIVE_DMA_FAULT);

    /* Invalid/stale input does not transfer ownership. New reset discards FIFO. */
    p=port();before=p;
    assert(ahci_receive_d2h(&p,0,false,f,20)==AHCI_RECEIVE_REJECTED);
    assert(ahci_receive_d2h(&p,1,false,f,19)==AHCI_RECEIVE_REJECTED);
    f[1]=1;assert(ahci_receive_d2h(&p,1,false,f,20)==AHCI_RECEIVE_UNSUPPORTED);
    assert(!memcmp(&p,&before,sizeof(p)));response(f,0x40,false);
    assert(ahci_receive_d2h(&p,1,false,f,20)==AHCI_RECEIVE_ACCEPTED);
    assert(!ahci_receive_invalidate(&p,1));assert(ahci_receive_invalidate(&p,2));
    assert(!p.pending && p.generation==2);
    memcpy(saved,m.data,sizeof(saved));
    assert(ahci_receive_publish(&p,&m,1,true)==AHCI_RECEIVE_REJECTED);
    assert(!memcmp(saved,m.data,sizeof(saved)));
    response(f,0x40,true);f[5]=0x14;f[6]=0xeb;
    assert(ahci_receive_d2h(&p,2,false,f,20)==AHCI_RECEIVE_ACCEPTED);before=p;
    assert(ahci_receive_publish(&p,&m,1,true)==AHCI_RECEIVE_REJECTED);
    assert(!memcmp(&p,&before,sizeof(p)) && !memcmp(saved,m.data,sizeof(saved)));
    assert(ahci_receive_publish(&p,&m,2,true)==AHCI_RECEIVE_PUBLISHED);
    assert(!memcmp(m.data+0x1040,f,20) && p.signature==0xeb140101);
    response(f,0x40,false);
    p=port();p.slot=32;
    assert(ahci_receive_d2h(&p,1,true,f,20)==AHCI_RECEIVE_UNSUPPORTED);
    p=port();p.interrupt_status=0x20;p.tfd=8;
    response(f,0x40,true);
    assert(ahci_receive_d2h(&p,1,true,f,20)==AHCI_RECEIVE_ACCEPTED);
    assert(ahci_receive_publish(&p,&m,1,true)==AHCI_RECEIVE_PUBLISHED);
    assert(p.interrupt_status==0x21);
    p=port();p.generation=UINT64_MAX;before=p;
    assert(!ahci_receive_invalidate(&p,0));assert(!memcmp(&p,&before,sizeof(p)));
    const unsigned reserved[]={11,14,15,16,17,18,19};
    for(unsigned i=0;i<sizeof(reserved)/sizeof(reserved[0]);i++) {
        p=port();before=p;response(f,0x40,false);f[reserved[i]]=1;
        assert(ahci_receive_d2h(&p,1,false,f,20)==AHCI_RECEIVE_UNSUPPORTED);
        assert(!memcmp(&p,&before,sizeof(p)));
    }
    free(m.data);puts("AHCI D2H receive ownership and publication tests passed");return 0;
}

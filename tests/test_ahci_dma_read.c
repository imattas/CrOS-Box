#include "ahci_dma_read.h"
#include "ahci_interrupt.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static void prepare(struct guest_memory *m,struct ahci_receive *p){
    memset(m->data,0,m->size);
    put32(m->data+0x400,5|(2u<<16));put32(m->data+0x404,0xdeadbeef);put32(m->data+0x408,0x1000);
    uint8_t *f=m->data+0x1000;f[0]=0x27;f[1]=0x80;f[2]=0x25;f[4]=1;f[7]=0x40;f[12]=1;
    put32(f+128,0x2000);put32(f+140,255|0x80000000u);
    put32(f+144,0x3000);put32(f+156,511|0x80000000u);
    memset(m->data+0x2000,0xcc,256);memset(m->data+0x3000,0xcc,512);
    *p=(struct ahci_receive){.generation=8,.command_list=0x400,.fis_base=0x800,
        .address64=true,.slot=0,.ci=3,.tfd=0x40};
}
int main(void){
    FILE *f=tmpfile();assert(f);uint8_t media[1024];
    for(unsigned i=0;i<sizeof media;i++)media[i]=(uint8_t)(i*7+3);
    assert(fwrite(media,1,sizeof media,f)==sizeof media && !fflush(f));
    struct disk_backend disk={fileno(f),sizeof media,false};struct ata_device d;
    assert(ata_device_init(&d,&disk));
    assert(ata_device_control(&d,false,4)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_control(&d,false,0)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_run_diagnostics(&d,d.generation));
    assert(ata_device_accept_reset(&d,d.generation));
    struct guest_memory m={calloc(1,0x4000),0x4000};assert(m.data);
    struct ahci_receive p;prepare(&m,&p);
    struct ahci_interrupt irq={0};uint32_t *sources[32]={&p.interrupt_status};
    uint32_t masks[32]={0x7dc0007f};assert(ahci_interrupt_init(&irq,1,sources,masks));
    assert(ahci_interrupt_enable(&irq,0,0x21));
    assert(ahci_dma_read(&p,&d,&m,8,d.generation)==AHCI_DMA_READ_COMPLETE);
    assert(!memcmp(m.data+0x2000,media+512,256));
    assert(!memcmp(m.data+0x3000,media+768,256));
    for(unsigned i=256;i<512;i++)assert(m.data[0x3000+i]==0xcc);
    assert(p.ci==2 && p.slot==32 && p.transferred==512 && p.tfd==0x40);
    assert(m.data[0x404]==0 && m.data[0x405]==2 && m.data[0x406]==0 && m.data[0x407]==0);
    const uint8_t expected_fis[20]={0x34,0x40,0x40,0,0,0,0,0x40};
    assert(!memcmp(m.data+0x840,expected_fis,sizeof expected_fis));
    assert(p.interrupt_status==0x21);ahci_interrupt_sync(&irq);
    assert(ahci_interrupt_line(&irq,true,false));
    /* A valid request beyond the virtual disk's capacity is a real ATA
     * taskfile error (IDNF), not a successful transfer or a host-side stop.
     * It must not expose data or modify the backing disk. */
    prepare(&m,&p);m.data[0x1004]=2; /* Two-sector disk, LBA 2 is out of range. */
    uint8_t range_before[512];memcpy(range_before,m.data+0x2000,sizeof range_before);
    assert(ahci_dma_read(&p,&d,&m,8,d.generation)==AHCI_DMA_READ_DEVICE_ERROR);
    const uint8_t idnf_fis[20]={0x34,0x40,0x41,0x10};
    assert(!memcmp(m.data+0x840,idnf_fis,sizeof idnf_fis));
    assert(p.tfd==0x1041 && p.fatal_taskfile && p.ci==3 && p.slot==0);
    assert(p.interrupt_status==(UINT32_C(1)<<30));
    assert(!memcmp(m.data+0x2000,range_before,sizeof range_before));
    prepare(&m,&p);m.data[0x1002]=0x24;m.data[0x1004]=2;
    assert(ahci_pio_read(&p,&d,&m,8,d.generation)==AHCI_DMA_READ_DEVICE_ERROR);
    assert(!memcmp(m.data+0x840,idnf_fis,sizeof idnf_fis));
    assert(p.tfd==0x1041 && p.fatal_taskfile && p.ci==3 && p.slot==0);
    assert(p.interrupt_status==(UINT32_C(1)<<30));
    /* The second IOC descriptor is only partially consumed: it must not fire. */
    prepare(&m,&p);put32(m.data+0x108c,255);
    assert(ahci_dma_read(&p,&d,&m,8,d.generation)==AHCI_DMA_READ_COMPLETE);
    assert(p.interrupt_status==1);
    prepare(&m,&p);put32(m.data+0x108c,255);put32(m.data+0x109c,255|0x80000000u);
    assert(ahci_dma_read(&p,&d,&m,8,d.generation)==AHCI_DMA_READ_COMPLETE);
    assert(p.interrupt_status==0x21); /* IOC on exactly consumed final PRD */
    prepare(&m,&p);put32(m.data+0x108c,255);put32(m.data+0x109c,511);
    assert(ahci_dma_read(&p,&d,&m,8,d.generation)==AHCI_DMA_READ_COMPLETE);
    assert(p.interrupt_status==1); /* No IOC: D2H interrupt only. */
    for(unsigned which=0;which<8;which++){
        prepare(&m,&p);
        struct ata_device previous_device=d;
        if(which==1)p.fis_base=0x400; /* aliases command list */
        if(which==2)put32(m.data+0x1080,0x840); /* data aliases received FIS */
        if(which==3)m.data[0x1002]=0x35; /* not this dispatcher */
        if(which==4)p.fis_base=0x4000; /* outside RAM */
        if(which==5)p.pending=true;
        if(which==6)d.disk.fd=-1; /* real backend read failure after valid geometry */
        if(which==7)m.data[0x100f]=4; /* SRST is not a command-control field. */
        uint8_t before[0x4000];memcpy(before,m.data,sizeof before);
        struct ahci_receive previous=p;
        enum ahci_dma_read_status status=ahci_dma_read(&p,&d,&m,which?8:7,d.generation);
        assert(status!=AHCI_DMA_READ_COMPLETE);
        assert(!memcmp(before,m.data,sizeof before) && !memcmp(&p,&previous,sizeof p));
        d=previous_device;
    }
    for(unsigned stored=0;stored<2;stored++)for(unsigned incoming=0;incoming<2;incoming++){
        prepare(&m,&p);d.control=(uint8_t)(stored*2);m.data[0x100f]=(uint8_t)(incoming*2);
        assert(ahci_dma_read(&p,&d,&m,8,d.generation)==AHCI_DMA_READ_COMPLETE);
        assert(!memcmp(m.data+0x2000,media+512,256) && !memcmp(m.data+0x3000,media+768,256));
        assert(!memcmp(m.data+0x840,expected_fis,20) && p.interrupt_status==0x21 && p.ci==2);
        assert(d.control==stored*2); /* Ignoring nIEN does not invent a control FIS. */
    }
    prepare(&m,&p);assert(ahci_dma_read(&p,&d,&m,8,d.generation-1)==AHCI_DMA_READ_NOT_READY);
    prepare(&m,&p);m.data[0x1002]=0xc8;
    assert(ahci_dma_read28(&p,&d,&m,8,d.generation)==AHCI_DMA_READ_COMPLETE);
    assert(!memcmp(m.data+0x2000,media+512,256) && !memcmp(m.data+0x840,expected_fis,20));
    prepare(&m,&p);m.data[0x1002]=0xc8;m.data[0x1007]=0x41;
    assert(ahci_dma_read28(&p,&d,&m,8,d.generation)==AHCI_DMA_READ_DEVICE_ERROR);
    assert(m.data[0x2000]==0xcc && p.ci==3 && p.fatal_taskfile &&
           p.interrupt_status==(UINT32_C(1)<<30)); /* DEVICE[3:0] LBA nibble is not truncated. */
    assert(m.data[0x843]==0x10 && m.data[0x842]==0x41);
    prepare(&m,&p);m.data[0x1002]=0xca;put32(m.data+0x400,5|0x40|(2u<<16));
    d.disk.writable=true;
    assert(ahci_dma_write28(&p,&d,&m,8,d.generation)==AHCI_DMA_READ_COMPLETE);
    assert(disk_backend_read(&d.disk,512,media,512));
    for(unsigned i=0;i<512;i++)assert(media[i]==0xcc);
    assert(p.transferred==512 && p.ci==2 && p.interrupt_status==0x21);
    /* Zero COUNT is 256 sectors in the non-EXT protocol, not 65,536. */
    assert(!fseek(f,0,SEEK_SET));
    for(unsigned sector=0;sector<256;sector++){
        memset(media,(int)sector,512);assert(fwrite(media,1,512,f)==512);
    }
    assert(!fflush(f));d.disk.size=256*512;
    m.size=0x24000;uint8_t *larger=realloc(m.data,m.size);assert(larger);m.data=larger;
    prepare(&m,&p);m.data[0x1002]=0xc8;m.data[0x1004]=0;m.data[0x100c]=0;
    put32(m.data+0x400,5|(1u<<16));put32(m.data+0x108c,0x8001ffff);
    assert(ahci_dma_read28(&p,&d,&m,8,d.generation)==AHCI_DMA_READ_COMPLETE);
    for(unsigned i=0;i<256*512;i++)assert(m.data[0x2000+i]==(uint8_t)(i/512));
    assert(p.transferred==256*512 && p.interrupt_status==0x21 && p.ci==2);
    prepare(&m,&p);m.data[0x1002]=0xc8;m.data[0x100d]=1;
    assert(ahci_dma_read28(&p,&d,&m,8,d.generation)==AHCI_DMA_READ_UNSUPPORTED);
    assert(p.ci==3 && !p.interrupt_status && m.data[0x2000]==0xcc);
    prepare(&m,&p);m.data[0x1002]=0xca; /* Incorrect header direction. */
    assert(ahci_dma_write28(&p,&d,&m,8,d.generation)==AHCI_DMA_READ_UNSUPPORTED);
    prepare(&m,&p);m.data[0x1002]=0x29;
    assert(ahci_pio_multiple(&p,&d,&m,8,d.generation,0x29)==AHCI_DMA_READ_DEVICE_ERROR);
    assert(p.fatal_taskfile && p.ci==3 && p.interrupt_status==0x40000000 && m.data[0x2000]==0xcc);
    assert(ata_device_set_multiple(&d,d.generation,2)==ATA_DISK_OK);
    const uint8_t ops[]={0x29,0x39,0xce};
    for(unsigned op=0;op<3;op++)for(unsigned sectors=2;sectors<=3;sectors++){
        prepare(&m,&p);m.data[0x1002]=ops[op];m.data[0x1004]=0;m.data[0x100c]=(uint8_t)sectors;
        put32(m.data+0x400,5|(op?0x40:0)|(1u<<16));put32(m.data+0x108c,(sectors*512-1)|0x80000000u);
        if(op)memset(m.data+0x2000,0xa0+op,sectors*512);
        assert(ahci_pio_multiple(&p,&d,&m,8,d.generation,ops[op])==AHCI_DMA_READ_COMPLETE);
        uint8_t actual[1536];assert(disk_backend_read(&d.disk,0,actual,sectors*512));
        assert(!memcmp(actual,m.data+0x2000,sectors*512));
        assert(m.data[0x830]==0 && m.data[0x831]==(sectors==2?4:2)); /* Full block or final partial. */
        assert(!p.pio_active && p.ci==2 && p.transferred==sectors*512);
        if(op)assert(!memcmp(m.data+0x840,expected_fis,20));
    }
    free(m.data);fclose(f);puts("AHCI DMA read dispatch: scatter data, completion, interrupts and rejected-work isolation passed");
    return 0;
}

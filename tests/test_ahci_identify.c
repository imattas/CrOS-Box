#include "ahci_pci.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8));}
static unsigned word(const uint8_t *p,unsigned n){return p[n*2]|((unsigned)p[n*2+1]<<8);}
static void command(struct guest_memory *m,uint8_t op,uint8_t feature,uint8_t count){
    memset(m->data+0x400,0,32);memset(m->data+0x1000,0,144);
    put32(m->data+0x400,5|(op==0xec?1u<<16:0));put32(m->data+0x408,0x1000);
    uint8_t *f=m->data+0x1000;f[0]=0x27;f[1]=0x80;f[2]=op;f[3]=feature;f[7]=0xa0;f[12]=count;
    if(op==0xec){put32(f+128,0x2000);put32(f+140,0x800001ff);}
}
int main(void){
    FILE *file=tmpfile();assert(file);uint8_t media[512];memset(media,0x39,512);
    assert(fwrite(media,1,512,file)==512 && !fflush(file));
    struct disk_backend disk={fileno(file),512,true};struct ata_device d;
    assert(ata_device_init(&d,&disk) && ata_device_set_serial(&d,"CROSBOX-IDENTIFY-1"));
    assert(ata_device_control(&d,false,4)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_control(&d,false,0)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_run_diagnostics(&d,d.generation) && ata_device_accept_reset(&d,d.generation));
    struct guest_memory m={calloc(1,0x4000),0x4000};assert(m.data);
    struct ahci_receive r={.slot=32,.tfd=0x40};struct ahci_engine engine={0};
    assert(ahci_engine_init(&engine,&r,&m,&d,1));
    uint32_t *sources[32]={&r.interrupt_status};uint32_t masks[32]={0x7dc0007f};struct ahci_interrupt irq={0};
    assert(ahci_interrupt_init(&irq,1,sources,masks));
    struct ahci_port port={&engine,&irq,0},*ports[32]={&port};struct ahci_hba h={0};
    assert(ahci_hba_init(&h,&irq,ports));struct sata_phy phy={0};assert(sata_phy_init(&phy,0));
    for(unsigned i=0;i<55;i++)assert(sata_phy_step(&phy,1,3)==(i==54?SATA_PHY_READY:SATA_PHY_PROGRESS));
    struct sata_phy *phys[32]={&phy};assert(ahci_hba_bind_phys(&h,phys));
    struct ahci_pci pci={0};assert(ahci_pci_init(&pci,&h,0x1000,0xd0000000));
    assert(ahci_pci_config_write(&pci,4,2,6)==AHCI_PCI_OK);
#define MM(o,v) assert(ahci_pci_mmio_write(&pci,0,UINT64_C(0xd0000000)+(o),4,v)==AHCI_PCI_OK)
    MM(0x100,0x400);MM(0x108,0x800);MM(0x118,0x10);MM(0x118,0x11);
    command(&m,0xec,0xab,0xff); /* Features/count are N/A; always 512 bytes. */
    MM(0x138,1);assert(ahci_pci_step(&pci,0,0).status==AHCI_ISSUE_COMPLETE);
    assert(r.transferred==512 && !r.ci && r.tfd==0x40 && r.interrupt_status==0x22);
    assert(word(m.data+0x2000,60)==1 && word(m.data+0x2000,88)==0x3f);
    assert(m.data[0x404]==0 && m.data[0x405]==2 && m.data[0x82f]==0x40 && m.data[0x840]==0);
    command(&m,0xef,3,0x45);MM(0x138,1);assert(ahci_pci_step(&pci,0,0).status==AHCI_ISSUE_COMPLETE);
    command(&m,0xec,0,0);MM(0x138,1);assert(ahci_pci_step(&pci,0,0).status==AHCI_ISSUE_COMPLETE);
    assert(word(m.data+0x2000,88)==0x203f);uint8_t identity[512];memcpy(identity,m.data+0x2000,512);
    command(&m,0x91,0,1);MM(0x138,1);
    assert(ahci_pci_step(&pci,0,0).status==AHCI_ISSUE_DEVICE_ERROR);
    assert(r.tfd==0x441 && r.fatal_taskfile && r.ci==1 && d.transfer.dma_mode==5);
    MM(0x118,0x10);MM(0x110,UINT32_MAX);MM(8,1);MM(0x118,0x11);
    command(&m,0xec,0,0);MM(0x138,1);assert(ahci_pci_step(&pci,0,0).status==AHCI_ISSUE_COMPLETE);
    assert(!memcmp(identity,m.data+0x2000,512));
    command(&m,0xec,0,0);put32(m.data+0x1080,0x800);MM(0x138,1);
    uint8_t before[0x4000];memcpy(before,m.data,sizeof before);struct ahci_receive saved=r;
    assert(ahci_pci_step(&pci,0,0).status==AHCI_ISSUE_STOP);
    assert(!memcmp(before,m.data,sizeof before) && !memcmp(&r,&saved,sizeof r));
    uint8_t actual[512];assert(disk_backend_read(&disk,0,actual,512) && !memcmp(actual,media,512));
    free(m.data);fclose(file);puts("AHCI IDENTIFY: PCI PIO payload, mode revalidation, legacy ABRT and alias rejection passed");return 0;
}

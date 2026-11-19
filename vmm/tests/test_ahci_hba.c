#include "ahci_hba.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint32_t rd(struct ahci_hba *h,uint32_t a){struct ahci_port_read r=ahci_hba_read(h,a,4);assert(r.status==AHCI_ENGINE_OK);return r.value;}
int main(void){
    FILE *f=tmpfile();assert(f);uint8_t media[512];memset(media,0x59,sizeof media);
    assert(fwrite(media,1,512,f)==512 && !fflush(f));
    struct disk_backend disk={fileno(f),512,false};struct ata_device dev[2];
    struct guest_memory mem={calloc(1,0x8000),0x8000};assert(mem.data);
    struct ahci_receive rx[2]={{.generation=1,.slot=32,.tfd=0x40},{.generation=2,.slot=32,.tfd=0x40}};
    struct ahci_engine eng[2]={0};
    for(unsigned i=0;i<2;i++){
        assert(ata_device_init(&dev[i],&disk));
        assert(ata_device_control(&dev[i],false,4)==ATA_DEVICE_CONTROL_ACCEPTED);
        assert(ata_device_control(&dev[i],false,0)==ATA_DEVICE_CONTROL_ACCEPTED);
        assert(ata_device_run_diagnostics(&dev[i],dev[i].generation));
        assert(ata_device_accept_reset(&dev[i],dev[i].generation)); /* Ready fixture. */
        assert(ahci_engine_init(&eng[i],&rx[i],&mem,&dev[i],1));
    }
    uint32_t *sources[32]={0},masks[32]={0};sources[0]=&rx[0].interrupt_status;sources[31]=&rx[1].interrupt_status;
    masks[0]=masks[31]=0x7dc0007f;struct ahci_interrupt irq={0};
    assert(ahci_interrupt_init(&irq,0x80000001,sources,masks));
    struct ahci_port p0={&eng[0],&irq,0},p31={&eng[1],&irq,31};
    struct ahci_port *ports[32]={0};ports[0]=&p0;ports[31]=&p31;
    struct ahci_hba h={0};struct ahci_hba_host host={0x80000001,true,false};
    ports[31]=NULL;assert(!ahci_hba_init(&h,&irq,ports) && !h.irq);ports[31]=&p31;
    eng[1].device=&dev[0];assert(!ahci_hba_init(&h,&irq,ports) && !h.irq);eng[1].device=&dev[1];
    eng[1].issue.slots=2;assert(!ahci_hba_init(&h,&irq,ports) && !h.irq);eng[1].issue.slots=1;
    rx[1].address64=true;assert(!ahci_hba_init(&h,&irq,ports) && !h.irq);rx[1].address64=false;
    p31.index=30;assert(!ahci_hba_init(&h,&irq,ports) && !h.irq);p31.index=31;
    assert(ahci_hba_init(&h,&irq,ports));assert(!ahci_hba_init(&h,&irq,ports));
#define WR(a,v) assert(ahci_hba_write(&h,&host,a,4,v)==AHCI_ENGINE_OK)
    assert(rd(&h,0x0c)==0x80000001 && rd(&h,4)==0x80000000);
    WR(0x0c,0);assert(rd(&h,0x0c)==0x80000001);
    for(unsigned i=0;i<2;i++){
        uint32_t port=i?0x1080:0x100,clb=0x400+i*0x1000,fb=0x800+i*0x1000;
        uint32_t table=0x3000+i*0x100,data=0x4000+i*0x200;
        WR(port,clb);WR(port+8,fb);WR(port+0x14,1);WR(port+0x18,0x10);WR(port+0x18,0x11);
        put32(mem.data+clb,5|(1u<<16));put32(mem.data+clb+8,table);
        uint8_t *cf=mem.data+table;cf[0]=0x27;cf[1]=0x80;cf[2]=0x25;cf[7]=0x40;cf[12]=1;
        put32(cf+128,data);put32(cf+140,511);WR(port+0x38,1);
    }
    assert(rd(&h,0x138)==1 && rd(&h,0x10b8)==1 && !rd(&h,8));
    host.bus_master=false;assert(ahci_hba_step(&h,&host,0).status==AHCI_ISSUE_WAIT);host.bus_master=true;
    host.active_links=1;assert(ahci_hba_step(&h,&host,31).status==AHCI_ISSUE_WAIT);host.active_links=0x80000001;
    assert(ahci_hba_step(&h,&host,0).status==AHCI_ISSUE_COMPLETE);
    assert(ahci_hba_step(&h,&host,31).status==AHCI_ISSUE_COMPLETE);
    assert(!memcmp(mem.data+0x4000,media,512) && !memcmp(mem.data+0x4200,media,512));
    assert(rd(&h,8)==0x80000001 && !ahci_hba_interrupt(&h,&host));
    WR(4,2);assert(rd(&h,4)==0x80000002 && ahci_hba_interrupt(&h,&host));
    host.pci_interrupt_disabled=true;assert(!ahci_hba_interrupt(&h,&host));host.pci_interrupt_disabled=false;
    WR(8,0xffffffff);assert(rd(&h,8)==0x80000001); /* Sources reassert sticky latch. */
    WR(0x110,1);WR(8,1);assert(rd(&h,8)==0x80000000 && rd(&h,0x1090)==1);
    WR(0x1090,1);assert(rd(&h,8)==0x80000000);WR(8,0x80000000);assert(!rd(&h,8));
    WR(4,0x80000006);assert(rd(&h,4)==0x80000002); /* MRSM RO, AE stays one. */
    struct ahci_hba old=h;
    assert(ahci_hba_write(&h,&host,4,4,1)==AHCI_ENGINE_UNSUPPORTED);
    assert(!memcmp(&old,&h,sizeof h)); /* HR must not also clear IE. */
    assert(ahci_hba_read(&h,0,4).status==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_read(&h,0x10,4).status==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_read(&h,0x180,4).status==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_read(&h,0x1100,4).status==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_read(&h,0x101,4).status==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_write(&h,&host,4,2,2)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_step(&h,&host,32).status==AHCI_ISSUE_INVALID);
    WR(4,0);assert(rd(&h,4)==0x80000000);
    free(mem.data);fclose(f);puts("AHCI global routing: two-port DMA, sticky interrupts, gates and explicit unsupported reset passed");
    return 0;
}

#include "ahci_control.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static struct ahci_command prepare(struct guest_memory *m,uint8_t control,uint16_t flags) {
    memset(m->data+0x400,0,1024);memset(m->data+0x1000,0,128);
    put32(m->data+0x400,5|flags);put32(m->data+0x408,0x1000);
    m->data[0x1000]=0x27;m->data[0x1002]=0x35;m->data[0x100f]=control;
    struct ahci_command c={0};assert(ahci_command_prepare(&c,m,0x400,0,true)==AHCI_COMMAND_OK);
    return c;
}
int main(void){
    FILE *f=tmpfile();assert(f);uint8_t bytes[1024];memset(bytes,0x37,sizeof(bytes));
    assert(fwrite(bytes,1,sizeof(bytes),f)==sizeof(bytes) && !fflush(f));
    struct disk_backend disk={fileno(f),1024,true};struct ata_device d;
    assert(ata_device_init(&d,&disk));
    struct guest_memory m={calloc(1,0x2000),0x2000};assert(m.data);
    struct ahci_receive p={0};p.generation=10;p.command_list=0x400;p.address64=true;
    p.slot=0;p.ci=1;p.tfd=0x140;
    p.transferred=512;
    struct ahci_command c=prepare(&m,12,0x500);
    struct ahci_receive oldp=p;struct ata_device oldd=d;
    assert(ahci_control_transmit(&p,&d,&c,false)==AHCI_CONTROL_BUSY);
    assert(!memcmp(&p,&oldp,sizeof(p)) && !memcmp(&d,&oldd,sizeof(d)));
    assert(ahci_control_transmit(&p,&d,&c,true)==AHCI_CONTROL_ACCEPTED);
    assert(d.phase==ATA_DEVICE_RESET_ASSERTED && d.generation==1 && !d.available);
    assert(p.generation==11 && p.ci==0 && p.slot==32 && !(p.tfd&0x80));
    assert(p.tfd==0x140 && p.update_signature && !p.pending && !p.interrupt_status);
    assert(p.transferred==0);
    assert(!ata_device_run_diagnostics(&d,1));
    ahci_command_release(&c);
    c=prepare(&m,8,0);p.slot=0;p.ci=1;
    assert(ahci_control_transmit(&p,&d,&c,true)==AHCI_CONTROL_ACCEPTED);
    assert(d.phase==ATA_DEVICE_DIAGNOSTICS && p.tfd==0x1c0 && p.ci==1 && p.slot==0);
    assert(p.generation==11 && d.generation==1);
    assert(ata_device_run_diagnostics(&d,1));
    assert(d.phase==ATA_DEVICE_STATUS_PENDING && !d.available && p.tfd==0x1c0 && p.ci==1);
    assert(!p.pending && !p.interrupt_status); /* no fabricated response */
    assert(disk_backend_read(&disk,0,bytes,1024));for(unsigned i=0;i<1024;i++)assert(bytes[i]==0x37);
    ahci_command_release(&c);

    c=prepare(&m,12,0x500);p.pending=true;oldp=p;oldd=d;
    assert(ahci_control_transmit(&p,&d,&c,true)==AHCI_CONTROL_BUSY);
    assert(!memcmp(&p,&oldp,sizeof(p)) && !memcmp(&d,&oldd,sizeof(d)));
    p.pending=false;p.fatal_taskfile=true;
    assert(ahci_control_transmit(&p,&d,&c,true)==AHCI_CONTROL_UNSUPPORTED);
    p.fatal_taskfile=false;p.generation=UINT64_MAX;oldp=p;oldd=d;
    assert(ahci_control_transmit(&p,&d,&c,true)==AHCI_CONTROL_REJECTED);
    assert(!memcmp(&p,&oldp,sizeof(p)) && !memcmp(&d,&oldd,sizeof(d)));
    p.generation=11;d.generation=UINT64_MAX;
    oldp=p;oldd=d;
    assert(ahci_control_transmit(&p,&d,&c,true)==AHCI_CONTROL_REJECTED);
    assert(!memcmp(&p,&oldp,sizeof(p)) && !memcmp(&d,&oldd,sizeof(d)));
    d.generation=1;c.kind=AHCI_FIS_COMMAND;
    assert(ahci_control_transmit(&p,&d,&c,true)==AHCI_CONTROL_UNSUPPORTED);
    c.kind=AHCI_FIS_CONTROL;c.flags|=0x40;
    assert(ahci_control_transmit(&p,&d,&c,true)==AHCI_CONTROL_UNSUPPORTED);
    c.flags=0x500;c.control=0x80;
    assert(ahci_control_transmit(&p,&d,&c,true)==AHCI_CONTROL_UNSUPPORTED);
    c.control=12;c.header_address+=32;
    assert(ahci_control_transmit(&p,&d,&c,true)==AHCI_CONTROL_REJECTED);
    c.header_address-=32;p.slot=32;
    assert(ahci_control_transmit(&p,&d,&c,true)==AHCI_CONTROL_REJECTED);
    p.slot=0;p.ci=0;
    assert(ahci_control_transmit(&p,&d,&c,true)==AHCI_CONTROL_REJECTED);
    p.ci=1;p.command_list=UINT64_C(0x100000400);p.address64=false;
    assert(ahci_control_transmit(&p,&d,&c,true)==AHCI_CONTROL_ACCEPTED);
    assert(p.generation==12 && d.generation==2 && d.phase==ATA_DEVICE_RESET_ASSERTED);
    assert(ahci_receive_publish(&p,&m,11,true)==AHCI_RECEIVE_REJECTED);
    ahci_command_release(&c);
    /* R without C keeps the selected slot busy; unrelated CI bits survive. */
    c=prepare(&m,12,0x100);
    memcpy(m.data+0x400+5*32,m.data+0x400,32);ahci_command_release(&c);
    assert(ahci_command_prepare(&c,&m,0x400,5,true)==AHCI_COMMAND_OK);
    p.slot=5;p.ci=0xa0;p.update_signature=false;p.transferred=4096;
    assert(ahci_control_transmit(&p,&d,&c,true)==AHCI_CONTROL_ACCEPTED);
    assert(p.ci==0xa0 && p.slot==5 && (p.tfd&0x80) && p.update_signature && !p.transferred);
    ahci_command_release(&c);
    /* C without R is transmission acknowledgement, not diagnostic success. */
    c=prepare(&m,8,0x400);
    memcpy(m.data+0x400+5*32,m.data+0x400,32);ahci_command_release(&c);
    assert(ahci_command_prepare(&c,&m,0x400,5,true)==AHCI_COMMAND_OK);
    p.update_signature=false;
    assert(ahci_control_transmit(&p,&d,&c,true)==AHCI_CONTROL_ACCEPTED);
    assert(p.ci==0x80 && p.slot==32 && !(p.tfd&0x80) && !p.update_signature);
    assert(d.phase==ATA_DEVICE_DIAGNOSTICS && !d.available);
    ahci_command_release(&c);free(m.data);fclose(f);
    puts("AHCI control FIS and ATA reset integration tests passed");return 0;
}

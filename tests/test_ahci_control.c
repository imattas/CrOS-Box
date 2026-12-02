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
    /* Real diagnostics feed the reset FIS. FIFO acceptance retires the device
     * transmission; guest taskfile/CI completion waits for actual DMA. */
    p.fis_base=0x800;
    oldp=p;oldd=d;
    assert(ahci_control_reset_response(&p,&d,10,1,true,false)==AHCI_RECEIVE_REJECTED);
    assert(ahci_control_reset_response(&p,&d,11,0,true,false)==AHCI_RECEIVE_REJECTED);
    assert(!memcmp(&p,&oldp,sizeof p) && !memcmp(&d,&oldd,sizeof d));
    p.pending=true;oldp=p;
    assert(ahci_control_reset_response(&p,&d,11,1,true,false)==AHCI_RECEIVE_BUSY);
    assert(!memcmp(&p,&oldp,sizeof p) && !memcmp(&d,&oldd,sizeof d));p.pending=false;
    p.pio_active=true;oldp=p;
    assert(ahci_control_reset_response(&p,&d,11,1,true,false)==AHCI_RECEIVE_BUSY);
    assert(!memcmp(&p,&oldp,sizeof p) && !memcmp(&d,&oldd,sizeof d));p.pio_active=false;
    p.fatal_taskfile=true;oldp=p;
    assert(ahci_control_reset_response(&p,&d,11,1,true,false)==AHCI_RECEIVE_UNSUPPORTED);
    assert(!memcmp(&p,&oldp,sizeof p) && !memcmp(&d,&oldd,sizeof d));p.fatal_taskfile=false;
    assert(ahci_control_reset_response(&p,&d,11,1,true,false)==AHCI_RECEIVE_ACCEPTED);
    const uint8_t good_reset[20]={0x34,0,0x40,1,1,0,0,0,0,0,0,0,1};
    assert(!memcmp(p.fis,good_reset,20) && p.pending && p.ci==1 && p.tfd==0x1c0);
    assert(d.phase==ATA_DEVICE_IDLE && d.available && !p.interrupt_status);
    assert(m.data[0x840]==0);
    oldp=p;oldd=d;
    assert(ahci_control_reset_response(&p,&d,11,1,true,false)==AHCI_RECEIVE_REJECTED);
    assert(!memcmp(&p,&oldp,sizeof p) && !memcmp(&d,&oldd,sizeof d));
    assert(ahci_receive_publish(&p,&m,11,true)==AHCI_RECEIVE_PUBLISHED);
    assert(!memcmp(m.data+0x840,good_reset,20) && p.tfd==0x140 && p.ci==0 && p.slot==32);
    assert(p.signature==0x101 && !p.interrupt_status);
    p.slot=0;p.ci=1; /* Next independently tested control request below. */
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
    ahci_command_release(&c);
    /* Failed real backend diagnostics produce bad reset status, never a ready
     * disk. A stopped receive FIFO can outlive deferred/faulted host DMA. */
    struct disk_backend bad_disk={-1,512,true};struct ata_device bad;
    assert(ata_device_init(&bad,&bad_disk));
    assert(ata_device_control(&bad,false,6)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_control(&bad,false,2)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_run_diagnostics(&bad,bad.generation));
    assert(!bad.reset_result.passed);
    struct ata_device_reset_frame no_irq=ata_device_reset_frame(&bad,bad.generation,false);
    struct ata_device_reset_frame with_irq=ata_device_reset_frame(&bad,bad.generation,true);
    assert(bad.control==2 && no_irq.valid && with_irq.valid);
    assert(no_irq.bytes[1]==0 && with_irq.bytes[1]==0x40);
    assert(bad.phase==ATA_DEVICE_STATUS_PENDING); /* Encoding does not retire. */
    struct ahci_receive stopped={.generation=20,.slot=32,.tfd=0x80,.fis_base=0x800};
    assert(ahci_control_reset_response(&stopped,&bad,20,bad.generation,false,true)==AHCI_RECEIVE_ACCEPTED);
    const uint8_t bad_reset[20]={0x34,0x40,0,0,1,0,0,0,0,0,0,0,1};
    assert(!memcmp(stopped.fis,bad_reset,20) && stopped.signature==0x101 && stopped.tfd==0x80);
    assert(bad.phase==ATA_DEVICE_IDLE && !bad.available);
    oldp=stopped;oldd=bad;
    assert(ahci_receive_publish(&stopped,&m,20,false)==AHCI_RECEIVE_DEFERRED);
    assert(ahci_receive_publish(&stopped,NULL,20,true)==AHCI_RECEIVE_DMA_FAULT);
    assert(!memcmp(&stopped,&oldp,sizeof stopped) && !memcmp(&bad,&oldd,sizeof bad));
    assert(ahci_receive_publish(&stopped,&m,20,true)==AHCI_RECEIVE_PUBLISHED);
    assert(!memcmp(m.data+0x840,bad_reset,20) && stopped.tfd==0 && !stopped.interrupt_status);
    /* R_OK without taskfile ownership still retires a transmitted FIS. */
    assert(ata_device_control(&bad,false,4)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_control(&bad,false,0)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_run_diagnostics(&bad,bad.generation));
    oldp=stopped;
    assert(ahci_control_reset_response(&stopped,&bad,20,bad.generation,false,true)==AHCI_RECEIVE_IGNORED);
    assert(!memcmp(&stopped,&oldp,sizeof stopped) && bad.phase==ATA_DEVICE_IDLE && !bad.available);
    /* A newer receiver epoch cancels an accepted FIFO; old callbacks cannot
     * write it into guest RAM. The reset owner must still reset device/engine
     * domains separately; invalidating a receive token alone is not COMRESET. */
    assert(ata_device_control(&bad,false,4)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_control(&bad,false,0)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_run_diagnostics(&bad,bad.generation));
    stopped.tfd=0x80;
    assert(ahci_control_reset_response(&stopped,&bad,20,bad.generation,false,false)==AHCI_RECEIVE_ACCEPTED);
    assert(ahci_receive_invalidate(&stopped,21));
    uint8_t previous_fis[20];memcpy(previous_fis,m.data+0x840,20);
    assert(ahci_receive_publish(&stopped,&m,20,true)==AHCI_RECEIVE_REJECTED);
    assert(!memcmp(previous_fis,m.data+0x840,20) && !stopped.pending);
    free(m.data);fclose(f);
    puts("AHCI control FIS and ATA reset integration tests passed");return 0;
}

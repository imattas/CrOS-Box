#include "ata_device.h"
#include "ahci_command.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void p32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static enum ata_device_control_result fis(struct ata_device *d,struct guest_memory *m,bool command,uint8_t control){
    memset(m->data+0x400,0,1024);memset(m->data+0x1000,0,128);
    p32(m->data+0x400,5|(control&4?0x500:0));p32(m->data+0x408,0x1000);
    m->data[0x1000]=0x27;m->data[0x1001]=command?0x80:0;
    m->data[0x1002]=0x35;m->data[0x100f]=control;
    struct ahci_command c={0};assert(ahci_command_prepare(&c,m,0x400,0,true)==AHCI_COMMAND_OK);
    enum ata_device_control_result r=ata_device_control(d,c.kind==AHCI_FIS_COMMAND,c.control);
    ahci_command_release(&c);return r;
}
static void reset_to_pending(struct ata_device *d,struct guest_memory *m){
    assert(fis(d,m,false,12)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(fis(d,m,false,8)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_run_diagnostics(d,d->generation));
}
int main(void){
    FILE *f=tmpfile();assert(f);uint8_t bytes[1024];memset(bytes,0x31,sizeof(bytes));
    assert(fwrite(bytes,1,sizeof(bytes),f)==sizeof(bytes));assert(fflush(f)==0);
    struct disk_backend disk={fileno(f),1024,true};struct ata_device d;
    assert(ata_device_init(&d,&disk));
    uint8_t pio_payload[1024];memset(pio_payload,0x9b,sizeof pio_payload);
    assert(ata_device_pio_read(&d,0,0,2,pio_payload,sizeof pio_payload).status==ATA_DISK_NOT_READY);
    struct guest_memory m={calloc(1,65536),65536};assert(m.data);
    p32(m.data+0x2080,0x3000);p32(m.data+0x208c,511);memset(m.data+0x3000,0x77,512);
    struct ahci_prdt dma={0};assert(ahci_prdt_build(&dma,&m,0x2000,1,true));
    struct ata_disk_request write={0x35,1,1,true};
    assert(ata_device_execute(&d,0,&write,&dma).status==ATA_DISK_NOT_READY);
    assert(fis(&d,&m,false,12)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(d.phase==ATA_DEVICE_RESET_ASSERTED && d.generation==1);
    assert(!ata_device_run_diagnostics(&d,1));
    assert(fis(&d,&m,true,0)==ATA_DEVICE_COMMAND_HELD && d.generation==1);
    assert(fis(&d,&m,false,14)==ATA_DEVICE_CONTROL_ACCEPTED && d.generation==2);
    assert(ata_device_execute(&d,2,&write,&dma).status==ATA_DISK_NOT_READY);
    assert(fis(&d,&m,false,10)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(d.phase==ATA_DEVICE_DIAGNOSTICS && d.control==10);
    assert(ata_device_execute(&d,2,&write,&dma).status==ATA_DISK_NOT_READY);
    assert(!ata_device_run_diagnostics(&d,1));assert(ata_device_run_diagnostics(&d,2));
    struct ata_device_reset_result a,b;
    assert(ata_device_peek_reset(&d,&a) && ata_device_peek_reset(&d,&b));
    assert(a.generation==2 && a.passed && a.status==0x40 && a.error==1 && a.count==1 && a.lba==1);
    assert(b.generation==a.generation && b.status==a.status);
    assert(d.phase==ATA_DEVICE_STATUS_PENDING && !ata_device_run_diagnostics(&d,2));
    assert(ata_device_execute(&d,2,&write,&dma).status==ATA_DISK_NOT_READY);
    assert(disk_backend_read(&disk,0,bytes,1024));for(unsigned i=0;i<1024;i++)assert(bytes[i]==0x31);
    assert(!ata_device_accept_reset(&d,1));assert(ata_device_accept_reset(&d,2));
    assert(!ata_device_accept_reset(&d,2) && !ata_device_peek_reset(&d,&b));
    assert(ata_device_execute(&d,1,&write,&dma).status==ATA_DISK_NOT_READY);
    struct ata_disk_result r=ata_device_execute(&d,2,&write,&dma);
    assert(r.status==ATA_DISK_OK && r.bytes_completed==512);
    assert(ata_device_pio_read(&d,1,0,2,pio_payload,sizeof pio_payload).status==ATA_DISK_NOT_READY);
    assert(ata_device_pio_read(&d,2,1,2,pio_payload,sizeof pio_payload).status==ATA_DISK_RANGE);
    assert(ata_device_pio_read(&d,2,UINT64_C(1)<<48,1,pio_payload,512).status==ATA_DISK_RANGE);
    assert(ata_device_pio_read(&d,2,0,0,pio_payload,sizeof pio_payload).status==ATA_DISK_INVALID);
    assert(ata_device_pio_read(&d,2,0,1,pio_payload,511).status==ATA_DISK_INVALID);
    for(unsigned i=0;i<sizeof pio_payload;i++)assert(pio_payload[i]==0x9b);
    struct ata_disk_result pio_read=ata_device_pio_read(&d,2,0,2,pio_payload,sizeof pio_payload);
    assert(pio_read.status==ATA_DISK_OK && pio_read.bytes_completed==1024);
    for(unsigned i=0;i<512;i++)assert(pio_payload[i]==0x31 && pio_payload[512+i]==0x77);
    assert(ata_device_pio_write(&d,1,0,2,pio_payload,1024).status==ATA_DISK_NOT_READY);
    assert(ata_device_pio_write(&d,2,1,2,pio_payload,1024).status==ATA_DISK_RANGE);
    d.disk.writable=false;
    assert(ata_device_pio_write(&d,2,0,2,pio_payload,1024).status==ATA_DISK_READ_ONLY);
    d.disk.writable=true;
    assert(fis(&d,&m,false,8)==ATA_DEVICE_CONTROL_ACCEPTED && d.generation==2);
    assert(fis(&d,&m,true,4)==ATA_DEVICE_NOT_CONTROL && d.phase==ATA_DEVICE_IDLE);
    reset_to_pending(&d,&m);uint64_t stale=d.generation;
    assert(fis(&d,&m,false,12)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(!ata_device_peek_reset(&d,&b) && !ata_device_accept_reset(&d,stale));
    assert(fis(&d,&m,false,8)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(!ata_device_run_diagnostics(&d,stale));assert(ata_device_run_diagnostics(&d,d.generation));
    assert(!ata_device_accept_reset(&d,stale));assert(ata_device_accept_reset(&d,d.generation));
    assert(disk_backend_read(&disk,0,bytes,1024));
    for(unsigned i=0;i<512;i++){assert(bytes[i]==0x31);assert(bytes[512+i]==0x77);}
    struct ata_device before=d;
    assert(fis(&d,&m,false,0x80)==ATA_DEVICE_CONTROL_UNSUPPORTED);
    assert(d.phase==before.phase && d.generation==before.generation && d.control==before.control);
    /* A readable first sector cannot hide a missing end of the backing file. */
    struct ata_device broken;struct disk_backend truncated={disk.fd,2048,false};
    assert(ata_device_init(&broken,&truncated));reset_to_pending(&broken,&m);
    assert(ata_device_peek_reset(&broken,&b) && !b.passed && b.error==0 && b.status==0);
    assert(ata_device_accept_reset(&broken,b.generation));
    assert(ata_device_execute(&broken,b.generation,&write,&dma).status==ATA_DISK_NOT_READY);
    int closed=dup(disk.fd);assert(closed>=0);assert(close(closed)==0);
    struct ata_device closeddev;truncated=(struct disk_backend){closed,1024,false};
    assert(ata_device_init(&closeddev,&truncated));reset_to_pending(&closeddev,&m);
    assert(ata_device_peek_reset(&closeddev,&b) && !b.passed);
    struct ata_device readonly;truncated=(struct disk_backend){disk.fd,1024,false};
    assert(ata_device_init(&readonly,&truncated));reset_to_pending(&readonly,&m);
    assert(ata_device_peek_reset(&readonly,&b) && b.passed);
    assert(ata_device_accept_reset(&readonly,b.generation));
    assert(ata_device_execute(&readonly,b.generation,&write,&dma).status==ATA_DISK_READ_ONLY);
    struct ata_device odd;truncated.size=513;
    assert(ata_device_init(&odd,&truncated));reset_to_pending(&odd,&m);
    assert(ata_device_peek_reset(&odd,&b) && !b.passed);
    /* SET FEATURES changes retained settings, never just a success response. */
    struct ata_device modes;assert(ata_device_init(&modes,&disk));
    assert(ata_device_set_features(&modes,0,3,0x45)==ATA_DISK_NOT_READY);
    reset_to_pending(&modes,&m);
    assert(ata_device_set_features(&modes,modes.generation,3,0x45)==ATA_DISK_NOT_READY);
    assert(ata_device_accept_reset(&modes,modes.generation));
    assert(ata_device_set_features(&modes,modes.generation,3,0x45)==ATA_DISK_OK);
    assert(modes.transfer.dma_kind==0x40 && modes.transfer.dma_mode==5);
    assert(ata_device_set_features(&modes,modes.generation,3,0x22)==ATA_DISK_OK);
    assert(modes.transfer.dma_kind==0x20 && modes.transfer.dma_mode==2);
    assert(ata_device_set_features(&modes,modes.generation,3,0x40)==ATA_DISK_OK);
    assert(modes.transfer.dma_kind==0x40 && modes.transfer.dma_mode==0);
    before=modes;
    assert(ata_device_set_features(&modes,modes.generation,3,0x46)==ATA_DISK_UNSUPPORTED);
    assert(ata_device_set_features(&modes,modes.generation-1,3,0x40)==ATA_DISK_NOT_READY);
    assert(!memcmp(&before,&modes,sizeof(modes)));
    assert(ata_device_set_features(&modes,modes.generation,3,1)==ATA_DISK_OK);
    assert(modes.transfer.pio_mode==0 && !modes.transfer.iordy);
    assert(ata_device_set_features(&modes,modes.generation,3,0)==ATA_DISK_OK);
    assert(modes.transfer.pio_mode==0 && modes.transfer.iordy);
    assert(ata_device_set_features(&modes,modes.generation,3,0x0c)==ATA_DISK_OK);
    assert(modes.transfer.pio_mode==4 && modes.transfer.iordy);
    assert(modes.transfer.dma_kind==0x40 && modes.transfer.dma_mode==0);
    before=modes;reset_to_pending(&modes,&m);
    assert(!memcmp(&modes.transfer,&before.transfer,sizeof(modes.transfer)));
    assert(ata_device_accept_reset(&modes,modes.generation));
    assert(ata_device_set_features(&modes,modes.generation,0xcc,0)==ATA_DISK_OK);
    reset_to_pending(&modes,&m);
    assert(modes.transfer.pio_mode==0 && modes.transfer.dma_kind==0 && modes.transfer.iordy);
    assert(modes.revert_defaults);
    assert(ata_device_accept_reset(&modes,modes.generation));
    assert(ata_device_set_features(&modes,modes.generation,0x66,0)==ATA_DISK_OK);
    assert(!modes.revert_defaults);
    assert(ata_device_set_features(&modes,modes.generation,3,0x20)==ATA_DISK_OK);
    assert(modes.transfer.dma_kind==0x20 && modes.transfer.dma_mode==0);
    before=modes;reset_to_pending(&modes,&m);
    assert(!memcmp(&modes.transfer,&before.transfer,sizeof(modes.transfer)));
    assert(ata_device_accept_reset(&modes,modes.generation));
    assert(ata_device_set_features(&modes,modes.generation,0x02,0)==ATA_DISK_UNSUPPORTED);
    const uint8_t invalid_modes[]={2,7,13,0x10,0x23,0x3f,0x46,0x80,0xff};
    before=modes;
    for(unsigned i=0;i<sizeof(invalid_modes);i++) {
        assert(ata_device_set_features(&modes,modes.generation,3,invalid_modes[i])==ATA_DISK_UNSUPPORTED);
        assert(!memcmp(&before,&modes,sizeof(modes)));
    }
    assert(ata_device_set_features(&modes,modes.generation,3,0x45)==ATA_DISK_OK);
    assert(ata_device_set_features(&modes,modes.generation,0xcc,0)==ATA_DISK_OK);
    modes.generation=UINT64_MAX;before=modes;
    assert(fis(&modes,&m,false,4)==ATA_DEVICE_CONTROL_REJECTED);
    assert(!memcmp(&before,&modes,sizeof(modes)));
    assert(disk_backend_read(&disk,0,bytes,1024));
    for(unsigned i=0;i<512;i++){assert(bytes[i]==0x31);assert(bytes[512+i]==0x77);}
    d.generation=UINT64_MAX;before=d;
    assert(fis(&d,&m,false,4)==ATA_DEVICE_CONTROL_REJECTED);
    assert(d.phase==before.phase && d.control==before.control && d.generation==UINT64_MAX);
    assert(!ata_device_init(NULL,&disk) && !ata_device_init(&d,NULL));
    assert(!ata_device_peek_reset(NULL,&b) && !ata_device_peek_reset(&d,NULL));
    /* COMRESET is a separate held state, not a synthetic SRST toggle. The
     * current virtual profile has no SSP; hardware reset restores settings. */
    struct ata_device hard;assert(ata_device_init(&hard,&disk));
    assert(!ata_device_comreset(&hard,hard.generation,false));
    assert(ata_device_comreset(&hard,0,true));
    uint64_t hg=hard.generation;assert(hg==1 && !hard.available);
    assert(hard.phase==ATA_DEVICE_HARD_RESET_ASSERTED);
    before=hard;assert(ata_device_comreset(&hard,hg,true)); /* Same held level. */
    assert(!memcmp(&before,&hard,sizeof hard));
    assert(!ata_device_comreset(&hard,0,false));
    assert(ata_device_control(&hard,false,0)==ATA_DEVICE_COMMAND_HELD);
    assert(ata_device_control(&hard,false,4)==ATA_DEVICE_COMMAND_HELD);
    assert(ata_device_control(&hard,true,0)==ATA_DEVICE_COMMAND_HELD);
    assert(!ata_device_run_diagnostics(&hard,hg) && !ata_device_accept_reset(&hard,hg));
    assert(ata_device_execute(&hard,hg,&write,&dma).status==ATA_DISK_NOT_READY);
    assert(!memcmp(&before,&hard,sizeof hard));
    assert(ata_device_comreset(&hard,hg,false));
    assert(hard.phase==ATA_DEVICE_DIAGNOSTICS && !hard.available);
    assert(ata_device_run_diagnostics(&hard,hg));
    assert(ata_device_peek_reset(&hard,&b) && b.passed && b.status==0x40 && b.error==1 && b.lba==1 && b.count==1);
    assert(!hard.available && ata_device_accept_reset(&hard,hg));
    assert(ata_device_control(&hard,false,8)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_set_features(&hard,hg,3,0x45)==ATA_DISK_OK);
    assert(ata_device_set_features(&hard,hg,3,0x0c)==ATA_DISK_OK);
    assert(ata_device_set_features(&hard,hg,0xcc,0)==ATA_DISK_OK);
    struct ata_device no_revert=hard;
    assert(ata_device_set_features(&no_revert,hg,0x66,0)==ATA_DISK_OK);
    assert(ata_device_comreset(&no_revert,hg,true));
    assert(!no_revert.transfer.dma_kind && !no_revert.transfer.pio_mode && no_revert.transfer.iordy);
    assert(!no_revert.revert_defaults); /* SRST preservation cannot override COMRESET. */
    assert(ata_device_comreset(&hard,hg,true));
    assert(!hard.transfer.dma_kind && !hard.transfer.pio_mode && hard.transfer.iordy && !hard.revert_defaults);
    assert(hard.generation==hg+1 && !hard.available && !hard.reset_result.passed);
    assert(hard.control==8);
    assert(!ata_device_accept_reset(&hard,hg));
    assert(ata_device_comreset(&hard,hard.generation,false));
    /* A new COMRESET cancels in-progress diagnostics and pending responses. */
    hg=hard.generation;assert(ata_device_comreset(&hard,hg,true));
    assert(!ata_device_run_diagnostics(&hard,hg));hg=hard.generation;
    assert(ata_device_comreset(&hard,hg,false) && ata_device_run_diagnostics(&hard,hg));
    assert(ata_device_comreset(&hard,hg,true) && !ata_device_accept_reset(&hard,hg));
    hg=hard.generation;assert(ata_device_comreset(&hard,hg,false));
    hard.disk.size=1536; /* Actual backing is shorter: no false ready status. */
    assert(ata_device_run_diagnostics(&hard,hg));
    assert(ata_device_peek_reset(&hard,&b) && !b.passed && b.error==0);
    assert(ata_device_accept_reset(&hard,hg) && !hard.available);
    hard.disk=disk;
    for(unsigned control=2;control<=10;control+=8){
        struct ata_device nien=hard;
        assert(ata_device_control(&nien,false,(uint8_t)control)==ATA_DEVICE_CONTROL_ACCEPTED);
        assert(ata_device_comreset(&nien,hg,true));
        assert(nien.control==control && nien.phase==ATA_DEVICE_HARD_RESET_ASSERTED);
        assert(ata_device_comreset(&nien,nien.generation,false));
        assert(ata_device_run_diagnostics(&nien,nien.generation));
        struct ata_device_reset_frame frame=ata_device_reset_frame(&nien,nien.generation,true);
        assert(frame.valid && frame.bytes[1]==0x40 && frame.bytes[2]==0x40);
        assert(ata_device_accept_reset(&nien,nien.generation) && nien.available);
    }
    struct ata_device soft;assert(ata_device_init(&soft,&disk));
    assert(ata_device_control(&soft,false,12)==ATA_DEVICE_CONTROL_ACCEPTED);
    uint64_t sg=soft.generation;assert(soft.phase==ATA_DEVICE_RESET_ASSERTED);
    assert(ata_device_comreset(&soft,sg,true));
    assert(soft.generation==sg+1 && soft.phase==ATA_DEVICE_HARD_RESET_ASSERTED && soft.control==12);
    assert(ata_device_control(&soft,false,8)==ATA_DEVICE_COMMAND_HELD && soft.control==12);
    assert(ata_device_comreset(&soft,soft.generation,false));
    assert(ata_device_run_diagnostics(&soft,soft.generation) && ata_device_accept_reset(&soft,soft.generation));
    assert(soft.available && soft.phase==ATA_DEVICE_IDLE);
    assert(ata_device_pio_read(&soft,sg,0,1,pio_payload,512).status==ATA_DISK_NOT_READY);
    assert(ata_device_pio_read(&soft,soft.generation,0,1,pio_payload,512).status==ATA_DISK_OK);
    for(unsigned i=0;i<512;i++)assert(pio_payload[i]==0x31);
    hard.control=0x80;before=hard;
    assert(!ata_device_comreset(&hard,hg,true) && !memcmp(&before,&hard,sizeof hard));
    hard.control=8;hard.generation=UINT64_MAX;before=hard;
    assert(!ata_device_comreset(&hard,hard.generation,true) && !memcmp(&before,&hard,sizeof hard));
    assert(!ata_device_comreset(NULL,0,true));
    struct ata_device multi=soft;
    assert(multi.multiple_count==0);
    for(unsigned count=1;count<=16;count*=2){
        assert(ata_device_set_multiple(&multi,multi.generation,(uint8_t)count)==ATA_DISK_OK);
        assert(multi.multiple_count==count);
    }
    before=multi;
    assert(ata_device_set_multiple(&multi,multi.generation,3)==ATA_DISK_UNSUPPORTED);
    assert(!memcmp(&multi,&before,sizeof multi));
    assert(ata_device_set_multiple(&multi,multi.generation-1,2)==ATA_DISK_NOT_READY);
    assert(ata_device_control(&multi,false,4)==ATA_DEVICE_CONTROL_ACCEPTED && multi.multiple_count==16);
    assert(ata_device_control(&multi,false,0)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_run_diagnostics(&multi,multi.generation) && ata_device_accept_reset(&multi,multi.generation));
    assert(ata_device_set_features(&multi,multi.generation,0xcc,0)==ATA_DISK_OK);
    assert(ata_device_control(&multi,false,4)==ATA_DEVICE_CONTROL_ACCEPTED && !multi.multiple_count);
    assert(ata_device_control(&multi,false,0)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_run_diagnostics(&multi,multi.generation) && ata_device_accept_reset(&multi,multi.generation));
    assert(ata_device_set_multiple(&multi,multi.generation,2)==ATA_DISK_OK);
    assert(ata_device_set_multiple(&multi,multi.generation,0)==ATA_DISK_OK && !multi.multiple_count);
    assert(ata_device_set_multiple(&multi,multi.generation,8)==ATA_DISK_OK);
    assert(ata_device_comreset(&multi,multi.generation,true) && !multi.multiple_count);
    ahci_prdt_release(&dma);free(m.data);assert(fclose(f)==0);
    puts("ATA device SRST lifecycle, real diagnostics and stale-work rejection passed");return 0;
}

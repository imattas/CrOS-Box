#include "ata_device.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
static unsigned word(const uint8_t *b,unsigned i){return b[i*2]|((unsigned)b[i*2+1]<<8);}
static void ready(struct ata_device *d){
    assert(ata_device_control(d,false,4)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_control(d,false,0)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_run_diagnostics(d,d->generation) && ata_device_accept_reset(d,d->generation));
}
int main(void){
    FILE *f=tmpfile();assert(f);uint8_t sector[512]={0},id[512],before[512];
    assert(fwrite(sector,1,512,f)==512 && !fflush(f));
    struct disk_backend disk={fileno(f),512,true};struct ata_device d;
    assert(ata_device_init(&d,&disk));
    assert(!ata_device_set_serial(&d,""));assert(!ata_device_set_serial(&d,"123456789012345678901"));
    assert(ata_device_set_serial(&d,"CROSBOX0000000000001"));
    assert(!ata_device_set_serial(&d,"replacement"));
    memset(id,0x77,sizeof id);memcpy(before,id,sizeof id);
    assert(ata_device_identify(&d,d.generation,id)!=ATA_DISK_OK && !memcmp(id,before,512));
    ready(&d);assert(ata_device_identify(&d,d.generation,id)==ATA_DISK_OK);
    assert(word(id,0)==0x40 && word(id,2)==0xc837);
    assert(word(id,1)==1 && word(id,3)==1 && word(id,6)==1);
    assert(word(id,60)==1 && word(id,61)==0 && word(id,100)==1 && word(id,106)==0x4000);
    assert(word(id,80)==0 && word(id,81)==0 && word(id,82)==0 && word(id,85)==0);
    assert(word(id,83)==0x7400 && word(id,84)==0x4040 && word(id,86)==0x3400);
    assert(word(id,47)==0x8010 && word(id,59)==0x100 && word(id,63)==7 && word(id,88)==0x3f);
    assert(id[20]=='R' && id[21]=='C'); /* ATA string words, not host string byte order. */
    assert(id[510]==0xa5);unsigned sum=0;for(unsigned i=0;i<512;i++)sum+=id[i];assert(!(sum&255));
    assert(ata_device_set_features(&d,d.generation,3,0x45)==ATA_DISK_OK);
    assert(ata_device_set_multiple(&d,d.generation,8)==ATA_DISK_OK);
    assert(ata_device_identify(&d,d.generation,id)==ATA_DISK_OK);
    assert(word(id,88)==0x203f && word(id,63)==7 && word(id,59)==0x108);
    assert(ata_device_set_features(&d,d.generation,3,0x21)==ATA_DISK_OK);
    assert(ata_device_identify(&d,d.generation,id)==ATA_DISK_OK);
    assert(word(id,88)==0x3f && word(id,63)==0x207);
    assert(ata_device_comreset(&d,d.generation,true));
    assert(ata_device_comreset(&d,d.generation,false));
    assert(ata_device_run_diagnostics(&d,d.generation) && ata_device_accept_reset(&d,d.generation));
    assert(ata_device_identify(&d,d.generation,id)==ATA_DISK_OK);
    assert(word(id,63)==7 && word(id,88)==0x3f && word(id,59)==0x100 && id[20]=='R');
    /* Synthetic geometry boundary: serialization only, not an I/O claim. */
    d.disk.size=(UINT64_C(1)<<28)*512;
    assert(ata_device_identify(&d,d.generation,id)==ATA_DISK_OK);
    assert(word(id,60)==0xffff && word(id,61)==0xfff && word(id,101)==0x1000);
    memcpy(before,id,512);d.disk.size++;
    assert(ata_device_identify(&d,d.generation,id)==ATA_DISK_INVALID && !memcmp(before,id,512));
    d.disk.size=((UINT64_C(1)<<48)-1)*512;
    assert(ata_device_identify(&d,d.generation,id)==ATA_DISK_OK);
    assert(word(id,100)==0xffff && word(id,101)==0xffff && word(id,102)==0xffff && word(id,103)==0);
    memcpy(before,id,512);d.disk.size=(UINT64_C(1)<<48)*512;
    assert(ata_device_identify(&d,d.generation,id)==ATA_DISK_INVALID && !memcmp(before,id,512));
    d.disk.size=512;d.transfer.dma_kind=0x40;d.transfer.dma_mode=6;
    assert(ata_device_identify(&d,d.generation,id)==ATA_DISK_INVALID && !memcmp(before,id,512));
    fclose(f);puts("ATA IDENTIFY: identity, capacity, mode projection, resets and checksum passed");return 0;
}

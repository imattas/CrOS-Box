#include "ata_disk.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void p32(uint8_t *p,uint32_t v){memcpy(p,&v,4);}
int main(void){
    FILE *file=tmpfile();assert(file);uint8_t diskdata[1024];
    memset(diskdata,0x31,512);memset(diskdata+512,0x72,512);
    assert(fwrite(diskdata,1,1024,file)==1024);assert(fflush(file)==0);
    struct disk_backend disk={fileno(file),1024,false};
    struct guest_memory mem={calloc(1,65536),65536};assert(mem.data);
    p32(mem.data+0x1080,0x3000);p32(mem.data+0x108c,511);
    p32(mem.data+0x1090,0x5000);p32(mem.data+0x109c,511);
    struct ahci_prdt plan={0};assert(ahci_prdt_build(&plan,&mem,0x1000,2,true));
    struct ata_disk_request r={0x25,0,2,false};
    struct ata_disk_result result=ata_disk_execute(&disk,&r,&plan);
    assert(result.status==ATA_DISK_OK && result.bytes_completed==1024);
    assert(!memcmp(mem.data+0x3000,diskdata,512));
    assert(!memcmp(mem.data+0x5000,diskdata+512,512));
    r.host_to_device=true;
    assert(ata_disk_execute(&disk,&r,&plan).status==ATA_DISK_INVALID);
    r=(struct ata_disk_request){0x35,1,1,true};
    assert(ata_disk_execute(&disk,&r,&plan).status==ATA_DISK_READ_ONLY);
    disk.writable=true;memset(mem.data+0x3000,0xa9,512);
    result=ata_disk_execute(&disk,&r,&plan);
    assert(result.status==ATA_DISK_OK && result.bytes_completed==512);
    assert(disk_backend_read(&disk,0,diskdata,1024));
    assert(diskdata[0]==0x31 && diskdata[511]==0x31 && diskdata[512]==0xa9 && diskdata[1023]==0xa9);
    r=(struct ata_disk_request){0xea,0,0,false};
    assert(ata_disk_execute(&disk,&r,NULL).status==ATA_DISK_OK);
    r.command=0xe7;assert(ata_disk_execute(&disk,&r,NULL).status==ATA_DISK_OK);
    r.command=0xec;assert(ata_disk_execute(&disk,&r,NULL).status==ATA_DISK_UNSUPPORTED);
    r=(struct ata_disk_request){0x25,1,2,false};
    assert(ata_disk_execute(&disk,&r,&plan).status==ATA_DISK_RANGE);
    r.lba=UINT64_C(1)<<48;assert(ata_disk_execute(&disk,&r,&plan).status==ATA_DISK_RANGE);
    r.lba=0;r.sector_count=0;assert(ata_disk_execute(&disk,&r,&plan).status==ATA_DISK_RANGE);
    r.sector_count=1;assert(ata_disk_execute(&disk,&r,NULL).status==ATA_DISK_INVALID);
    struct ahci_prdt empty={0};assert(ata_disk_execute(&disk,&r,&empty).status==ATA_DISK_INVALID);
    /* An incomplete host read must not publish even the successfully read prefix. */
    disk.size=2048;r.lba=1;r.sector_count=2;
    memset(mem.data+0x3000,0xcc,512);memset(mem.data+0x5000,0xdd,512);
    result=ata_disk_execute(&disk,&r,&plan);
    assert(result.status==ATA_DISK_IO && result.bytes_completed==0);
    for(unsigned i=0;i<512;i++){assert(mem.data[0x3000+i]==0xcc);assert(mem.data[0x5000+i]==0xdd);}
    int closed=dup(disk.fd);assert(closed>=0);assert(close(closed)==0);disk.fd=closed;
    r.command=0xea;assert(ata_disk_execute(&disk,&r,NULL).status==ATA_DISK_IO);
    r=(struct ata_disk_request){0x35,0,1,true};
    assert(ata_disk_execute(&disk,&r,&plan).status==ATA_DISK_IO);
    ahci_prdt_release(&plan);free(mem.data);assert(fclose(file)==0);
    puts("ATA DMA EXT real disk transfers and failure propagation passed");return 0;
}

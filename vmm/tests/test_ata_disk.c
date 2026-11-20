#include "ata_disk.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
/* Compile an additional executor instance with only its flush dependency
 * replaced. Real file writes and PRDT reads remain in use. This permits a
 * flush-after-write failure without adding fault hooks to production code. */
static unsigned flush_calls;
static bool reject_flush(const struct disk_backend *disk){(void)disk;flush_calls++;return false;}
#define ata_disk_execute ata_disk_execute_flush_probe
#define disk_backend_flush reject_flush
#include "../src/ata_disk.c"
#undef disk_backend_flush
#undef ata_disk_execute
static void p32(uint8_t *p,uint32_t v){memcpy(p,&v,4);}
static void verify_zero_count(void){
    FILE *f=tmpfile();assert(f);
    uint8_t block[65536];memset(block,0x6b,sizeof block);
    /* Advertised range exceeds backing data by exactly one final sector. */
    for(unsigned i=0;i<511;i++)assert(fwrite(block,1,sizeof block,f)==sizeof block);
    assert(fwrite(block,1,sizeof block-512,f)==sizeof block-512);assert(fflush(f)==0);
    struct disk_backend d={fileno(f),UINT64_C(65536)*512,false};
    struct ata_disk_request r={0x42,0,0,false};
    struct ata_disk_result result=ata_disk_execute(&d,&r,NULL);
    assert(result.status==ATA_DISK_IO && result.bytes_completed==0);
    assert(fseek(f,0,SEEK_END)==0);assert(fwrite(block,1,512,f)==512);assert(fflush(f)==0);
    result=ata_disk_execute(&d,&r,NULL);
    assert(result.status==ATA_DISK_OK && result.bytes_completed==0);
    r.command=0x40;r.lba=65536-256;
    assert(ata_disk_execute(&d,&r,NULL).status==ATA_DISK_OK);
    r.lba++;assert(ata_disk_execute(&d,&r,NULL).status==ATA_DISK_RANGE);
    assert(fclose(f)==0);
}
int main(void){
    FILE *file=tmpfile();assert(file);uint8_t diskdata[1024];
    memset(diskdata,0x31,512);memset(diskdata+512,0x72,512);
    assert(fwrite(diskdata,1,1024,file)==1024);assert(fflush(file)==0);
    struct disk_backend disk={fileno(file),1024,false};
    struct guest_memory mem={calloc(1,65536),65536};assert(mem.data);
    p32(mem.data+0x1080,0x3000);p32(mem.data+0x108c,511);
    p32(mem.data+0x1090,0x5000);p32(mem.data+0x109c,511);
    struct ahci_prdt plan={0};assert(ahci_prdt_build(&plan,&mem,0x1000,2,true));
    for(unsigned op=0x40;op<=0x42;op+=2){
        struct ata_disk_request verify={(uint8_t)op,0,2,false};
        struct ata_disk_result v=ata_disk_execute(&disk,&verify,NULL);
        assert(v.status==ATA_DISK_OK && v.bytes_completed==0);
        memset(mem.data+0x3000,0x53,512);
        v=ata_disk_execute(&disk,&verify,&plan);
        assert(v.status==ATA_DISK_OK && v.bytes_completed==0);
        for(unsigned i=0;i<512;i++)assert(mem.data[0x3000+i]==0x53);
        verify.host_to_device=true;assert(ata_disk_execute(&disk,&verify,NULL).status==ATA_DISK_INVALID);
        verify.host_to_device=false;verify.lba=1;
        assert(ata_disk_execute(&disk,&verify,NULL).status==ATA_DISK_RANGE);
        verify.lba=(UINT64_C(1)<<(op==0x40?28:48))-1;
        struct disk_backend huge=disk;huge.size=UINT64_MAX;
        assert(ata_disk_execute(&huge,&verify,NULL).status==ATA_DISK_RANGE);
        verify.lba=0;verify.sector_count=256;
        if(op==0x40)assert(ata_disk_execute(&disk,&verify,NULL).status==ATA_DISK_INVALID);
    }
    verify_zero_count();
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
    memset(mem.data+0x3000,0xb6,512);r=(struct ata_disk_request){0x3d,0,1,true};
    result=ata_disk_execute_flush_probe(&disk,&r,&plan);
    assert(flush_calls==1 && result.status==ATA_DISK_IO && result.bytes_completed==0);
    assert(disk_backend_read(&disk,0,diskdata,512));
    for(unsigned i=0;i<512;i++)assert(diskdata[i]==0xb6); /* Write happened; completion must still fail. */
    result=ata_disk_execute(&disk,&r,&plan);
    assert(result.status==ATA_DISK_OK && result.bytes_completed==512);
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
    r=(struct ata_disk_request){0x42,0,1,false};
    assert(ata_disk_execute(&disk,&r,NULL).status==ATA_DISK_IO);
    r=(struct ata_disk_request){0x35,0,1,true};
    assert(ata_disk_execute(&disk,&r,&plan).status==ATA_DISK_IO);
    ahci_prdt_release(&plan);free(mem.data);assert(fclose(file)==0);
    puts("ATA DMA EXT transfers, READ VERIFY ranges and backend failure propagation passed");return 0;
}

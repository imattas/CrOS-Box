#include "nvme.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void p16(uint8_t *p,unsigned o,uint16_t v){memcpy(p+o,&v,2);}
static void p32(uint8_t *p,unsigned o,uint32_t v){memcpy(p+o,&v,4);}
static void p64(uint8_t *p,unsigned o,uint64_t v){memcpy(p+o,&v,8);}
static uint16_t g16(uint8_t *p,unsigned o){uint16_t v;memcpy(&v,p+o,2);return v;}
static void submit(struct nvme_device *d,uint8_t *command,unsigned slot,unsigned q) {
    memcpy(d->memory->data+(q?0x4000:0x1000)+slot*64,command,64);
    nvme_mmio_write(d,0x1000+q*8,4,(slot+1)%8);
}
int main(void){
    struct guest_memory m={calloc(1,1024*1024),1024*1024};assert(m.data);
    FILE *disk=tmpfile();assert(disk);uint8_t sector[512];memset(sector,0x5a,sizeof sector);
    assert(fwrite(sector,1,512,disk)==512);fflush(disk);
    struct nvme_device d;nvme_init(&d,&m,fileno(disk),512,NULL,NULL);
    assert((nvme_config_read(&d,8,4)>>8)==0x010802);
    nvme_config_write(&d,0x10,4,0xffffffff);
    assert(nvme_config_read(&d,0x10,4)==0xffffc000);
    nvme_config_write(&d,0x10,4,0xe0000000);
    assert(nvme_config_read(&d,0x10,4)==0xe0000000);
    assert(nvme_copy_to_guest(&d,0x8ff0,0xa000,sector,512)==0);
    assert(m.data[0x8fff]==0x5a && m.data[0xa000]==0x5a && m.data[0xa1ef]==0x5a);
    memset(m.data+0x8ff0,0,16);
    assert(nvme_copy_to_guest(&d,0x8ff0,UINT64_MAX-4095,sector,512)<0);
    assert(m.data[0x8ff0]==0); /* validate all DMA ranges before writing any */
    uint8_t transfer[8208];memset(transfer,0x6b,sizeof transfer);
    p64(m.data,0x7100,0xb000);p64(m.data,0x7108,0xd000);
    assert(nvme_copy_to_guest(&d,0x8ff0,0x7100,transfer,sizeof transfer)==0);
    assert(m.data[0x8fff]==0x6b && m.data[0xbfff]==0x6b && m.data[0xdfff]==0x6b);
    memset(m.data+0x8ff0,0,16);p64(m.data,0x7108,UINT64_MAX-4095);
    assert(nvme_copy_to_guest(&d,0x8ff0,0x7100,transfer,sizeof transfer)<0);
    assert(m.data[0x8ff0]==0); /* A bad final entry must not partially DMA. */
    p64(m.data,0x7ff8,0x7000);p64(m.data,0x7000,0xb000);p64(m.data,0x7008,0xd000);
    assert(nvme_copy_to_guest(&d,0x8ff0,0x7ff8,transfer,sizeof transfer)==0);
    assert(nvme_copy_to_guest(&d,0x8ff0,0x7101,transfer,sizeof transfer)<0);
    assert(nvme_copy_to_guest(&d,0x8ff0,0xb100,transfer,32)<0); /* Direct PRP2 still page aligned. */
    nvme_mmio_write(&d,0x24,4,0x00070007);
    nvme_mmio_write(&d,0x28,8,0x1000);nvme_mmio_write(&d,0x30,8,0x2000);
    nvme_mmio_write(&d,0x14,4,0x00460001);
    assert(nvme_mmio_read(&d,0x1c,4)==1);
    uint8_t c[64]={0};c[0]=6;p16(c,2,42);p64(c,24,0x8000);p32(c,40,1);
    submit(&d,c,0,0);
    assert(g16(m.data+0x2000,12)==42 && g16(m.data+0x2000,14)==1);
    assert(!memcmp(m.data+0x8000+24,"CrOS-Box",8));
    nvme_mmio_write(&d,0x1004,4,1);
    memset(c,0,64);c[0]=5;p64(c,24,0x5000);p32(c,40,0x00070001);p32(c,44,3);
    submit(&d,c,1,0);assert(g16(m.data+0x2010,14)==1);nvme_mmio_write(&d,0x1004,4,2);
    memset(c,0,64);c[0]=1;p64(c,24,0x4000);p32(c,40,0x00070001);p32(c,44,0x00010001);
    submit(&d,c,2,0);assert(g16(m.data+0x2020,14)==1);nvme_mmio_write(&d,0x1004,4,3);
    memset(c,0,64);c[0]=2;p32(c,4,1);p64(c,24,0x9000);
    submit(&d,c,0,1);assert(g16(m.data+0x5000,14)==1 && m.data[0x9000]==0x5a);
    nvme_mmio_write(&d,0x100c,4,1);
    c[0]=1;submit(&d,c,1,1);assert((g16(m.data+0x5010,14)>>1)==0x20);
    nvme_mmio_write(&d,0x100c,4,2);
    c[0]=2;p64(c,40,1);submit(&d,c,2,1);assert((g16(m.data+0x5020,14)>>1)==0x80);
    nvme_mmio_write(&d,0x100c,4,3);
    p64(c,40,0);p64(c,24,UINT64_MAX-255);submit(&d,c,3,1);
    assert((g16(m.data+0x5030,14)>>1)==2);
    nvme_mmio_write(&d,0x100c,4,4);
    d.writable=true;
    memset(m.data+0x9000,0xa7,512);p64(c,24,0x9000);c[0]=1;
    submit(&d,c,4,1);assert((g16(m.data+0x5040,14)>>1)==0);
    nvme_mmio_write(&d,0x100c,4,5);
    rewind(disk);assert(fread(sector,1,512,disk)==512);
    for(unsigned i=0;i<512;i++)assert(sector[i]==0xa7);
    p64(c,24,UINT64_MAX-255);submit(&d,c,5,1);
    assert((g16(m.data+0x5050,14)>>1)==2);nvme_mmio_write(&d,0x100c,4,6);
    p64(c,24,0x9000);p64(c,40,1);submit(&d,c,6,1);
    assert((g16(m.data+0x5060,14)>>1)==0x80);nvme_mmio_write(&d,0x100c,4,7);
    assert(d.writes==1);d.writable=false;
    memset(c,0,64);p32(c,40,1);submit(&d,c,3,0);
    nvme_mmio_write(&d,0x1004,4,4);
    c[0]=1;p64(c,24,0x4000);p32(c,40,0x00010001);p32(c,44,0x00010001);
    submit(&d,c,4,0);nvme_mmio_write(&d,0x1004,4,5);
    memset(c,0,64);c[0]=2;p16(c,2,123);p32(c,4,1);p64(c,24,0x9000);
    submit(&d,c,0,1);
    assert(g16(m.data+0x5070,12)==123 && g16(m.data+0x5070,14)==1);
    nvme_mmio_write(&d,0x1008,4,9999);assert(nvme_mmio_read(&d,0x1c,4)&2);
    nvme_mmio_write(&d,0x14,4,0);assert(nvme_mmio_read(&d,0x1c,4)==0);
    fclose(disk);free(m.data);puts("NVMe protocol, read-only and DMA tests passed");
}

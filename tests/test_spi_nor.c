#include "spi_nor.h"
#include "amd_spi.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
struct store { bool fail; unsigned calls; size_t offset,length; };
static bool status_commit(void *ctx,uint8_t first,uint8_t second) {
    struct store *s=ctx;s->calls++;s->offset=first;s->length=second;return !s->fail;
}
static bool commit(void *ctx,size_t offset,const uint8_t *data,size_t length) {
    struct store *s=ctx;assert(data);s->calls++;s->offset=offset;s->length=length;return !s->fail;
}
static bool command(struct spi_nor *n,uint8_t op,const uint8_t *tx,size_t nt,uint8_t *rx,size_t nr) {
    return spi_nor_transfer(n,op,tx,nt,rx,nr);
}
int main(void) {
    uint8_t *bytes=malloc(SPI_NOR_SIZE);assert(bytes);memset(bytes,0xff,SPI_NOR_SIZE);
    struct store st={0};struct spi_nor n;spi_nor_init(&n,bytes,commit,&st);
    uint8_t pp[]={0,0,0xff,0x55,0xaa};
    assert(!command(&n,2,pp,sizeof pp,NULL,0));assert(bytes[255]==0xff && !st.calls);
    assert(command(&n,6,NULL,0,NULL,0));uint8_t status;
    assert(command(&n,5,NULL,0,&status,1) && status==2);
    assert(command(&n,2,pp,sizeof pp,NULL,0));
    assert(bytes[255]==0x55 && bytes[0]==0xaa && bytes[256]==0xff);
    assert(st.offset==0 && st.length==256 && st.calls==1);
    assert(command(&n,5,NULL,0,&status,1) && status==0);
    pp[3]=0xff;pp[4]=0x0f;
    assert(command(&n,6,NULL,0,NULL,0));assert(command(&n,2,pp,sizeof pp,NULL,0));
    assert(bytes[255]==0x55 && bytes[0]==0x0a); /* Programming cannot restore ones. */
    uint8_t address[]={0,0,0};uint8_t read[2];
    assert(command(&n,3,address,3,read,2) && read[0]==0x0a && read[1]==0xff);
    uint8_t last[]={0xff,0xff,0xff};bytes[SPI_NOR_SIZE-1]=0x31;
    assert(command(&n,3,last,3,read,2) && read[0]==0x31 && read[1]==0x0a);
    st.fail=true;assert(command(&n,6,NULL,0,NULL,0));
    assert(!command(&n,0x20,address,3,NULL,0));assert(bytes[0]==0x0a);
    st.fail=false;assert(!command(&n,3,address,3,read,2)); /* Backing state is uncertain. */
    spi_nor_init(&n,bytes,commit,&st);assert(command(&n,6,NULL,0,NULL,0));
    assert(command(&n,0x20,address,3,NULL,0));
    assert(bytes[0]==0xff && bytes[255]==0xff && st.length==4096);
    assert(!command(&n,0x20,address,3,NULL,0)); /* WEL consumed. */
    assert(command(&n,6,NULL,0,NULL,0));assert(command(&n,4,NULL,0,NULL,0));
    assert(!command(&n,2,pp,sizeof pp,NULL,0));
    assert(!command(&n,0x01,address,1,NULL,0)); /* No fake status/protection support. */
    assert(!command(&n,3,address,2,read,2));assert(!command(&n,6,NULL,1,NULL,0));
    spi_nor_init(&n,bytes,NULL,NULL);assert(command(&n,6,NULL,0,NULL,0));
    assert(!command(&n,2,pp,sizeof pp,NULL,0)); /* No persistence backend means read-only. */
    /* Drive real NOR storage through the exact SPI100 MMIO transaction path. */
    spi_nor_init(&n,bytes,commit,&st);struct amd_spi spi;amd_spi_init(&spi,spi_nor_transfer,&n);
    assert(amd_spi_write(&spi,0x45,1,6));assert(amd_spi_write(&spi,0x47,1,0x80));
    assert(amd_spi_write(&spi,0x45,1,2));assert(amd_spi_write(&spi,0x48,1,4));
    assert(amd_spi_write(&spi,0x80,4,0x5a100000)); /* 24-bit address 0x10, byte 0x5a. */
    assert(amd_spi_write(&spi,0x47,1,0x80));assert(bytes[0x10]==0x5a);
    assert(amd_spi_write(&spi,0x45,1,3));assert(amd_spi_write(&spi,0x48,1,3));
    assert(amd_spi_write(&spi,0x4b,1,1));assert(amd_spi_write(&spi,0x47,1,0x80));
    uint64_t value;assert(amd_spi_read(&spi,0x83,1,&value));assert(value==0x5a);
    assert(spi.commands==3 && spi.errors==0);
    /* W25Q-compatible block protection must gate real data changes. */
    spi_nor_init(&n,bytes,commit,&st);n.commit_status=status_commit;
    uint8_t sr[]={0x24,0}; /* BP=1, bottom 256KiB. */
    assert(!command(&n,1,sr,2,NULL,0));
    assert(command(&n,6,NULL,0,NULL,0));assert(command(&n,1,sr,2,NULL,0));
    assert(command(&n,5,NULL,0,&status,1) && status==0x24);
    assert(command(&n,6,NULL,0,NULL,0));assert(!command(&n,2,pp,sizeof pp,NULL,0));
    uint8_t upper[]={4,0,0,0x12};assert(command(&n,2,upper,4,NULL,0));
    sr[1]=0x40;assert(command(&n,6,NULL,0,NULL,0));assert(command(&n,1,sr,2,NULL,0));
    assert(command(&n,6,NULL,0,NULL,0));assert(!command(&n,2,upper,4,NULL,0));
    assert(command(&n,2,pp,sizeof pp,NULL,0)); /* CMP protects complement. */
    sr[0]=0x9c;sr[1]=0;assert(command(&n,6,NULL,0,NULL,0));assert(command(&n,1,sr,2,NULL,0));
    n.wp_asserted=true;sr[0]=0;assert(command(&n,6,NULL,0,NULL,0));
    assert(!command(&n,1,sr,2,NULL,0));assert(n.status1==0x9c);
    n.wp_asserted=false;assert(command(&n,1,sr,2,NULL,0));assert(n.status1==0);
    /* Unsupported OTP lock modes are rejected rather than advertised as enforced. */
    sr[1]=1;assert(command(&n,6,NULL,0,NULL,0));assert(!command(&n,1,sr,2,NULL,0));
    sr[1]=0;st.fail=true;assert(!command(&n,1,sr,2,NULL,0));assert(n.backing_fault);
    free(bytes);puts("SPI NOR write-enable, page wrap, erase and failed-persistence tests passed");
}

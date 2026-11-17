#include "amd_spi.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct probe { unsigned calls,tx,rx; uint8_t opcode,bytes[71]; bool fail; struct amd_spi *spi; };
static bool transfer(void *ctx,uint8_t opcode,const uint8_t *tx,size_t nt,uint8_t *rx,size_t nr) {
    struct probe *p=ctx;p->calls++;p->opcode=opcode;p->tx=(unsigned)nt;p->rx=(unsigned)nr;
    uint64_t status;assert(amd_spi_read(p->spi,0x4c,4,&status));assert(status&0x80000000);
    memcpy(p->bytes,tx,nt);
    if(p->fail)return false;
    for(size_t i=0;i<nr;i++)rx[i]=(uint8_t)(0xa0+i);
    return true;
}
static void write_reg(struct amd_spi *s,unsigned off,unsigned n,uint64_t value) {
    assert(amd_spi_write(s,off,n,value));
}
static uint64_t read_reg(struct amd_spi *s,unsigned off,unsigned n) {
    uint64_t value=0;assert(amd_spi_read(s,off,n,&value));return value;
}
int main(void) {
    struct probe p={0};struct amd_spi s;amd_spi_init(&s,transfer,&p);
    p.spi=&s;
    assert((read_reg(&s,0,4)&0xc00000)==0xc00000);
    write_reg(&s,0x45,1,0x03);write_reg(&s,0x48,1,3);write_reg(&s,0x4b,1,4);
    write_reg(&s,0x80,4,0x00030201);
    write_reg(&s,0x47,1,0x80);
    assert(p.calls==1 && p.opcode==3 && p.tx==3 && p.rx==4);
    assert(p.bytes[0]==1 && p.bytes[1]==2 && p.bytes[2]==3);
    assert(read_reg(&s,0x83,4)==0xa3a2a1a0);
    assert(!(read_reg(&s,0x47,1)&0x80));
    assert(!(read_reg(&s,0,4)&0x80200000));
    assert(!(read_reg(&s,0x4c,4)&0x80000000));
    /* The exact transfer buffer boundary is legal; one byte past is not. */
    write_reg(&s,0x48,1,0);write_reg(&s,0x4b,1,71);write_reg(&s,0x47,1,0x80);
    assert(p.calls==2 && read_reg(&s,0xc6,1)==(uint8_t)(0xa0+70));
    write_reg(&s,0x4b,1,72);write_reg(&s,0x47,1,0x80);
    assert(p.calls==2 && (read_reg(&s,0,4)&0x200000));
    write_reg(&s,0x48,1,70);write_reg(&s,0x4b,1,2);write_reg(&s,0x47,1,0x80);
    assert(p.calls==2);
    /* Failed backend commands must neither replace receive data nor look successful. */
    write_reg(&s,0x48,1,0);write_reg(&s,0x4b,1,1);p.fail=true;
    uint64_t before=read_reg(&s,0x80,1);write_reg(&s,0x47,1,0x80);
    assert(p.calls==3 && read_reg(&s,0x80,1)==before && (read_reg(&s,0,4)&0x200000));
    p.fail=false;write_reg(&s,0x47,1,0x80);assert(!(read_reg(&s,0,4)&0x200000));
    /* MMIO cannot wrap around the register array or use unsupported widths. */
    uint64_t value;
    assert(!amd_spi_read(&s,255,2,&value));assert(!amd_spi_write(&s,~0u,4,0));
    assert(!amd_spi_write(&s,0,3,0));assert(!amd_spi_read(&s,0,0,&value));
    amd_spi_init(&s,NULL,NULL);write_reg(&s,0x47,1,0x80);
    assert(read_reg(&s,0,4)&0x200000);
    puts("AMD SPI100 transfer, failure and MMIO boundary tests passed");
}

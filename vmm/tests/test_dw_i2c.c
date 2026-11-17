#include "dw_i2c.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct backend { unsigned starts, stops, aborts, writes, reads; bool irq, nack; uint8_t value; };
static bool bus(void *ctx, enum dw_i2c_event e, uint8_t address, uint8_t *v) {
    struct backend *b=ctx;
    if(e==DW_I2C_START_READ || e==DW_I2C_START_WRITE){b->starts++;return address==0x50&&!b->nack;}
    if(e==DW_I2C_STOP){b->stops++;return true;}
    if(e==DW_I2C_ABORT){b->aborts++;return true;}
    if(e==DW_I2C_WRITE){b->writes++;b->value=*v;return !b->nack;}
    b->reads++;*v=b->value++;return !b->nack;
}
static void irq(void *ctx,bool level){((struct backend*)ctx)->irq=level;}
static void wr(struct dw_i2c *d,unsigned a,uint32_t v){assert(dw_i2c_write(d,a,4,v));}
static uint32_t rd(struct dw_i2c *d,unsigned a){uint64_t v=0;assert(dw_i2c_read(d,a,4,&v));return (uint32_t)v;}
static void setup(struct dw_i2c *d,struct backend *b){
    memset(b,0,sizeof *b);dw_i2c_init(d,bus,irq,b);
    wr(d,0,0x65);wr(d,4,0x50);wr(d,0x30,0x254);wr(d,0x6c,1);
}
int main(void){
    struct dw_i2c d;struct backend b;setup(&d,&b);
    assert(rd(&d,0xfc)==0x44570140);assert(rd(&d,0x74)==0);
    assert(b.irq);wr(&d,0x30,0x244);assert(!b.irq);
    wr(&d,0x10,0x12);assert(b.writes==1 && b.starts==1);
    wr(&d,0x10,0x500); /* repeated START + read */
    wr(&d,0x10,0x300); /* read + STOP */
    assert(b.starts==2 && b.reads==2 && b.stops==1 && b.irq);
    assert(rd(&d,0x78)==2);assert(rd(&d,0x10)==0x12);assert(rd(&d,0x10)==0x13);
    assert(rd(&d,0x2c)==0x200);rd(&d,0x60);assert(!b.irq);
    rd(&d,0x10);assert(rd(&d,0x34)&1);rd(&d,0x44);assert(!(rd(&d,0x34)&1));
    /* A missing slave must abort, flush RX, and require explicit clearing. */
    wr(&d,0x6c,0);wr(&d,4,0x51);wr(&d,0x6c,1);wr(&d,0x10,0x300);
    assert(rd(&d,0x80)==1 && (rd(&d,0x2c)&0x40));
    unsigned reads=b.reads;wr(&d,0x10,0x300);assert(b.reads==reads);
    rd(&d,0x54);assert(rd(&d,0x80)==0);
    /* Data NACK differs from address NACK. */
    setup(&d,&b);wr(&d,0x10,1);b.nack=true;wr(&d,0x10,2);
    assert(rd(&d,0x80)==8 && b.aborts==1);
    /* Bounded RX FIFO, overflow flag, no corruption. */
    setup(&d,&b);for(unsigned i=0;i<65;i++)wr(&d,0x10,0x100);
    assert(rd(&d,0x78)==64 && (rd(&d,0x34)&2));
    wr(&d,0x6c,0);assert(rd(&d,0x78)==0 && !b.irq && b.aborts==1);
    reads=b.reads;wr(&d,0x10,0x300);assert(b.reads==reads);
    uint64_t out=123;assert(!dw_i2c_read(&d,1,4,&out)&&out==123);
    assert(!dw_i2c_write(&d,0x100,4,1));assert(!dw_i2c_read(&d,0,8,&out));
    /* An unconnected bus is an address NACK, never a successful dummy TPM. */
    dw_i2c_init(&d,NULL,NULL,NULL);wr(&d,0x6c,1);wr(&d,0x10,0x300);
    assert(rd(&d,0x80)==1 && rd(&d,0x78)==0);
    /* RX threshold is strictly greater-than; live RX_FULL clears on drain. */
    setup(&d,&b);wr(&d,0x30,4);wr(&d,0x38,1);
    wr(&d,0x10,0x100);assert(!b.irq);
    wr(&d,0x10,0x300);assert(b.irq);
    rd(&d,0x10);assert(!b.irq);
    /* Disabled-only configuration writes cannot retarget an active transfer. */
    wr(&d,4,0x51);assert(rd(&d,4)==0x50);
    /* AMDI0010 ACCESS_INTR_MASK workaround: a synchronous error can arise
     * under TX_EMPTY's existing IRQ. Mask-toggle must create a fresh edge. */
    setup(&d,&b);assert(b.irq);b.nack=true;wr(&d,0x10,0x200);
    assert(b.irq && (rd(&d,0x2c)&0x40));
    wr(&d,0x30,0);assert(!b.irq);wr(&d,0x30,0x254);assert(b.irq);
    puts("DesignWare I2C transfers, repeated START, NACK, IRQ and FIFO tests passed");
    return 0;
}

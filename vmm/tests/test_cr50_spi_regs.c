#include "cr50_spi_regs.h"
#include "cr50_spi.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned calls;
static bool engine_failure;
static bool execute(void *ctx,const uint8_t *cmd,size_t n,uint8_t *out,size_t *size) {
    (void)ctx;assert(n==10 && cmd[9]==0xff);assert(*size>=10);calls++;
    if(engine_failure)return false;
    /* Explicit test-engine TPM_RC_COMMAND_CODE, not a successful TPM command. */
    const uint8_t response[]={0x80,1,0,0,0,10,0,0,1,0x43};
    memcpy(out,response,10);*size=10;return true;
}
static void transfer(struct cr50_spi *s,bool reading,uint16_t reg,uint8_t *b,size_t n) {
    uint8_t out,header[]={(uint8_t)((reading?0x80:0)|(n-1)),0xd4,(uint8_t)(reg>>8),(uint8_t)reg};
    assert(cr50_spi_select(s));
    for(size_t i=0;i<4;i++)assert(cr50_spi_clock(s,header[i],&out));
    assert(cr50_spi_clock(s,0,&out)&&out==1);
    for(size_t i=0;i<n;i++){assert(cr50_spi_clock(s,reading?0:b[i],&out));if(reading)b[i]=out;}
    assert(cr50_spi_release(s));
}
int main(void) {
    struct cr50 d;struct cr50_spi_regs r;struct cr50_spi s;uint8_t b[65]={0};
    cr50_init(&d,execute,NULL);cr50_spi_regs_init(&r,&d);
    cr50_spi_init(&s,cr50_spi_regs_read,cr50_spi_regs_write,&r);
    b[0]=0xcc;assert(!cr50_spi_regs_read(&r,8,b,4)&&b[0]==0xcc);
    transfer(&s,true,0xf00,b,4);assert(!memcmp(b,"\xe0\x1a\x28\0",4));
    transfer(&s,true,8,b,4);assert(!memcmp(b,"\xe0\x1a\x28\0",4));
    transfer(&s,true,0,b,1);transfer(&s,true,8,b,4);assert(!memcmp(b,"\x80\x1a\x28\0",4));
    for(unsigned i=0;i<3;i++){
        memset(b,i==0?0:i==1?0x0f:0xff,4);transfer(&s,false,8,b,4);
        transfer(&s,true,8,b,4);assert(!memcmp(b,"\x80\x1a\x28\0",4));
    }
    /* Framing reset preserves the separate register snapshot. */
    cr50_spi_init(&s,cr50_spi_regs_read,cr50_spi_regs_write,&r);
    transfer(&s,true,8,b,4);assert(b[0]==0x80&&b[1]==0x1a);
    b[0]=2;transfer(&s,false,0,b,1);assert(d.locality);
    b[0]=0x40;transfer(&s,false,0x18,b,1);assert(d.state==CR50_READY);
    const uint8_t cmd[]={0x80,1,0,0,0,10,0,0,1,0xff};memcpy(b,cmd,10);
    transfer(&s,false,0x24,b,10);assert(d.command_size==10&&calls==0);
    b[0]=0x20;transfer(&s,false,0x18,b,1);assert(calls==1&&d.state==CR50_RESPONSE);
    transfer(&s,true,0x18,b,1);assert(b[0]&0x10);
    transfer(&s,true,0x24,b,10);assert(b[8]==1&&b[9]==0x43&&d.response_pos==10);
    transfer(&s,true,8,b,4);assert(!memcmp(b,"\x80\1\0\0",4));
    struct cr50 old=d;struct cr50_spi_regs saved=r;
    const uint32_t bad[]={0x1000,0xf90,0x10,0x09,0xffffffff};
    for(size_t i=0;i<sizeof bad/sizeof bad[0];i++) {
        b[0]=0xcc;assert(!cr50_spi_regs_read(&r,bad[i],b,4)&&b[0]==0xcc);
        assert(!cr50_spi_regs_write(&r,bad[i],b,4));
    }
    assert(!cr50_spi_regs_read(&r,8,b,1));assert(!cr50_spi_regs_write(&r,8,b,1));
    assert(!cr50_spi_regs_read(&r,0x24,b,64));assert(!cr50_spi_regs_write(&r,0x24,b,65));
    assert(!cr50_spi_regs_read(&r,0,NULL,1));assert(!cr50_spi_regs_write(&r,0,NULL,1));
    assert(!memcmp(&d,&old,sizeof d));assert(!memcmp(&r,&saved,sizeof r));
    b[0]=0x40;transfer(&s,false,0x18,b,1);transfer(&s,false,0x18,b,1);
    old=d;memset(b,0,10);assert(!cr50_spi_regs_write(&r,0x24,b,10));
    assert(!memcmp(&d,&old,sizeof d));
    cr50_spi_regs_init(&r,&d);assert(!cr50_spi_regs_read(&r,8,b,4));assert(!memcmp(&d,&old,sizeof d));
    assert(!cr50_spi_regs_read(NULL,0,b,1));assert(!cr50_spi_regs_write(NULL,0,b,1));
    cr50_spi_regs_init(&r,NULL);assert(!cr50_spi_regs_read(&r,0,b,1));
    for(unsigned fail=0;fail<2;fail++) {
        cr50_init(&d,fail?execute:NULL,NULL);cr50_spi_regs_init(&r,&d);
        b[0]=2;assert(cr50_spi_regs_write(&r,0,b,1));
        b[0]=0x40;assert(cr50_spi_regs_write(&r,0x18,b,1));
        assert(cr50_spi_regs_write(&r,0x24,cmd,10));old=d;
        engine_failure=fail!=0;b[0]=0x20;
        assert(!cr50_spi_regs_write(&r,0x18,b,1));
        if(fail){assert(d.fault);assert(!cr50_spi_regs_read(&r,0,b,1));}
        else assert(!memcmp(&d,&old,sizeof d));
    }
    cr50_init(&d,NULL,NULL);cr50_spi_regs_init(&r,&d);
    transfer(&s,true,0x14,b,4);assert(!memcmp(b,"\x15\x06\0\x30",4));
    transfer(&s,true,0xf04,b,1);assert(b[0]==0);
    transfer(&s,true,0x18,b,4);assert(!memcmp(b,"\x80\x3f\0\4",4)&&!d.locality);
    b[0]=2;transfer(&s,false,0,b,1);b[0]=0x40;transfer(&s,false,0x18,b,1);
    /* Full 2048-byte command accumulated through maximum-size SPI writes. */
    memset(b,0x5a,64);memcpy(b,"\x80\1\0\0\x08\0\0\0\1\x7a",10);
    transfer(&s,false,0x24,b,63);assert(d.command_size==63);
    transfer(&s,false,0x24,b,1);assert(d.command_size==64);
    for(unsigned i=1;i<32;i++)transfer(&s,false,0x24,b,64);
    assert(d.command_size==2048);old=d;
    assert(!cr50_spi_regs_write(&r,0x24,b,1));assert(!memcmp(&d,&old,sizeof d));
    transfer(&s,true,0x18,b,1);assert(!(b[0]&8));
    /* Wider register backend must not enlarge the I2C transport frame. */
    cr50_init(&d,NULL,NULL);uint8_t use=2,ready[4]={0x40};
    assert(cr50_write(&d,0,&use,1));assert(cr50_write(&d,1,ready,4));
    struct cr50_i2c i2c;cr50_i2c_init(&i2c,&d,NULL,NULL);
    assert(cr50_i2c_begin(&i2c,false));assert(cr50_i2c_put(&i2c,5));
    memset(b,0,64);memcpy(b,"\x80\1\0\0\x08\0",6);
    for(unsigned i=0;i<62;i++)assert(cr50_i2c_put(&i2c,b[i]));
    assert(!cr50_i2c_put(&i2c,0));assert(cr50_i2c_end(&i2c));assert(d.command_size==62);
    cr50_spi_regs_init(&r,&d);
    const uint8_t version[]="fixture-version";
    saved=r;
    assert(!cr50_spi_regs_set_version(&r,NULL,1));
    assert(!cr50_spi_regs_set_version(&r,version,0));
    assert(!cr50_spi_regs_set_version(&r,version,sizeof version-1));
    assert(!memcmp(&r,&saved,sizeof r));
    assert(cr50_spi_regs_set_version(&r,version,sizeof version));
    assert(!cr50_spi_regs_set_version(&r,version,sizeof version));
    transfer(&s,true,0xf90,b,4);assert(!memcmp(b,"fixt",4));
    transfer(&s,true,0xf90,b,4);assert(!memcmp(b,"ure-",4));
    b[0]=0xa5;transfer(&s,false,0xf90,b,1);
    transfer(&s,true,8,b,4);assert(!memcmp(b,"ure-",4));
    transfer(&s,true,0xf90,b,4);assert(!memcmp(b,"fixt",4));
    transfer(&s,true,0xf90,b,16);assert(!memcmp(b,"ure-version\0\0\0\0\0",16));
    transfer(&s,true,0xf90,b,4);assert(!memcmp(b,"\0\0\0\0",4));assert(r.version_cursor==15);
    /* Header fetch consumes stream data even if the master aborts payload. */
    b[0]=0;transfer(&s,false,0xf90,b,1);assert(cr50_spi_select(&s));
    uint8_t h[]={0x83,0xd4,0x0f,0x90},rx;
    for(unsigned i=0;i<4;i++)assert(cr50_spi_clock(&s,h[i],&rx));
    assert(!cr50_spi_release(&s));assert(r.version_cursor==4);
    transfer(&s,true,0xf90,b,4);assert(!memcmp(b,"ure-",4));
    old=d;cr50_spi_regs_init(&r,&d);assert(!memcmp(&d,&old,sizeof d));
    assert(!cr50_spi_regs_read(&r,0xf90,b,4));
    uint8_t longest[81];memset(longest,'v',sizeof longest);longest[79]=0;longest[80]=0;
    assert(!cr50_spi_regs_set_version(&r,longest,81));
    assert(cr50_spi_regs_set_version(&r,longest,80));
    transfer(&s,true,0xf90,b,64);for(unsigned i=0;i<64;i++)assert(b[i]=='v');
    transfer(&s,true,0xf90,b,16);for(unsigned i=0;i<15;i++)assert(b[i]=='v');assert(b[15]==0);
    saved=r;assert(!cr50_spi_regs_read(&r,0xf90,b,65));
    assert(!cr50_spi_regs_write(&r,0xf90,b,4));assert(!memcmp(&r,&saved,sizeof r));
    assert(!cr50_spi_regs_set_version(NULL,version,sizeof version));
    puts("Cr50 SPI register snapshot, TIS FIFO effects and explicit bounds passed");
}

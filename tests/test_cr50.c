#include "cr50.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct engine { unsigned calls; bool fail,bad; };
static bool execute(void *ctx,const uint8_t *cmd,size_t n,uint8_t *out,size_t *size) {
    struct engine *e=ctx;e->calls++;assert(n==10 && cmd[0]==0x80);
    if(e->fail)return false;
    /* Test fixture only: TPM_RC_COMMAND_CODE, not fabricated successful TPM. */
    const uint8_t response[]={0x80,1,0,0,0,10,0,0,1,0x43};
    assert(*size>=sizeof response);memcpy(out,response,sizeof response);*size=sizeof response;
    if(e->bad)out[5]=11;
    return true;
}
static uint32_t status(struct cr50 *d){uint8_t b[4];assert(cr50_read(d,1,b,4));return b[0]|((uint32_t)b[1]<<8)|((uint32_t)b[2]<<16)|((uint32_t)b[3]<<24);}
static bool control(struct cr50 *d,uint8_t bit){uint8_t b[]={bit,0,0,0};return cr50_write(d,1,b,4);}
static void acquire(struct cr50 *d){uint8_t b=2;assert(cr50_write(d,0,&b,1));}
static void pin(void *ctx,bool high){*(bool*)ctx=high;}
int main(void) {
    struct cr50 d;struct engine e={0};cr50_init(&d,execute,&e);
    uint8_t b[70]={0};assert(cr50_read(&d,0,b,1)&&b[0]==0x80);
    assert(cr50_read(&d,6,b,4)&&!memcmp(b,"\xe0\x1a\x28\0",4));
    assert(!control(&d,0x40));acquire(&d);
    assert(cr50_read(&d,0,b,1)&&b[0]==0xa0);
    assert(status(&d)==0x04003f80);assert(control(&d,0x40));
    const uint8_t cmd[]={0x80,1,0,0,0,10,0,0,1,0xff};
    assert(cr50_write(&d,5,cmd,5));assert(status(&d)&8);
    assert(!control(&d,0x20)&&e.calls==0);
    assert(cr50_write(&d,5,cmd+5,5));assert(!(status(&d)&8));
    assert(control(&d,0x20)&&e.calls==1);assert(status(&d)&0x10);
    assert(((status(&d)>>8)&0xffff)==10);
    assert(cr50_read(&d,5,b,4));assert(((status(&d)>>8)&0xffff)==6);
    assert(control(&d,2));assert(((status(&d)>>8)&0xffff)==10);
    assert(!cr50_read(&d,5,b,11));assert(cr50_read(&d,5,b,10));
    assert(b[8]==1&&b[9]==0x43&&!(status(&d)&0x10));
    /* First READY cancels response state; second READY arms a new command. */
    assert(control(&d,0x40));assert(!(status(&d)&0x40));assert(control(&d,0x40));
    uint8_t release=0x20;assert(cr50_write(&d,0,&release,1));assert(!d.locality);
    assert(!cr50_read(&d,0x10,b,1));assert(!cr50_write(&d,1,b,3));
    /* Missing engine never yields a TPM response or a claimed execution. */
    cr50_init(&d,NULL,NULL);acquire(&d);assert(control(&d,0x40));
    assert(cr50_write(&d,5,cmd,10));assert(!control(&d,0x20));assert(!(status(&d)&0x10));
    /* Oversized frame rejected before backend invocation. */
    assert(control(&d,0x40));assert(control(&d,0x40));
    uint8_t too_large[]={0x80,1,0,0,0x10,0};
    assert(!cr50_write(&d,5,too_large,6)&&d.command_size==0);
    /* A backend failure or malformed response is latched, never hidden. */
    for(unsigned i=0;i<2;i++) {
        e.fail=i==0;e.bad=i==1;cr50_init(&d,execute,&e);acquire(&d);assert(control(&d,0x40));
        assert(cr50_write(&d,5,cmd,10));assert(!control(&d,0x20)&&d.fault);
        assert(!cr50_read(&d,6,b,4));assert(!control(&d,0x40));
    }
    /* Stock driver's separate write-register / wait-ready / read sequence. */
    cr50_init(&d,NULL,NULL);struct cr50_i2c t;bool high=false;
    cr50_i2c_init(&t,&d,pin,&high);assert(high);
    assert(cr50_i2c_begin(&t,false));assert(cr50_i2c_put(&t,6));assert(cr50_i2c_end(&t));assert(!high);
    assert(cr50_i2c_begin(&t,true));assert(high);
    for(unsigned i=0;i<4;i++)assert(cr50_i2c_get(&t,b+i));
    assert(!memcmp(b,"\xe0\x1a\x28\0",4));assert(!cr50_i2c_get(&t,b));assert(cr50_i2c_end(&t));
    assert(cr50_i2c_begin(&t,false));assert(cr50_i2c_put(&t,0));assert(cr50_i2c_put(&t,2));
    cr50_i2c_abort(&t);assert(!d.locality); /* no partial write committed */
    assert(cr50_i2c_begin(&t,false));assert(cr50_i2c_put(&t,0));assert(cr50_i2c_put(&t,2));
    assert(cr50_i2c_end(&t)&&d.locality&&!high);
    assert(cr50_i2c_begin(&t,false));assert(!cr50_i2c_put(&t,0x10));cr50_i2c_abort(&t);
    assert(cr50_i2c_begin(&t,false));assert(cr50_i2c_put(&t,1));assert(cr50_i2c_put(&t,0x40));
    assert(!cr50_i2c_end(&t)&&t.rejected==1);assert(high); /* short status write */
    assert(control(&d,0x40));assert(cr50_write(&d,5,cmd,10));
    assert(cr50_i2c_begin(&t,false));assert(cr50_i2c_put(&t,1));
    assert(cr50_i2c_put(&t,0x20));assert(cr50_i2c_put(&t,0));assert(cr50_i2c_put(&t,0));
    assert(!cr50_i2c_put(&t,0));cr50_i2c_abort(&t);assert(!(status(&d)&0x10));
    /* Full-capacity multi-burst command, with the final overrun rejected. */
    assert(control(&d,0x40));assert(control(&d,0x40));
    uint8_t large[CR50_FIFO_SIZE]={0x80,1,0,0,8,0};
    for(size_t pos=0;pos<sizeof large;) {
        size_t size=sizeof large-pos;if(size>62)size=62;
        assert(cr50_write(&d,5,large+pos,size));pos+=size;
        assert(!!(status(&d)&8)==(pos<sizeof large));
    }
    assert(!cr50_write(&d,5,large,1)&&d.command_size==CR50_FIFO_SIZE);
    puts("Cr50 locality, framing, burst, retry, I2C readiness and engine-failure tests passed");
}

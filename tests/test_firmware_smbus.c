#include "firmware_platform.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
int main(void) {
    uint8_t *ram=calloc(1,0x1000000);struct firmware_platform *p=calloc(1,sizeof *p);
    assert(ram && p && firmware_platform_init(p,ram,0x1000000,0));
    struct x86_fw_bus b=firmware_platform_bus(p);uint32_t v=99;uint8_t byte=99;
    assert(b.read(p,0xfed80300,&v,4) && v==0);
    assert(!b.in(p,0xb00,1,&v));
    v=0xb10;assert(b.write(p,0xfed80300,&v,4));
    assert(!b.wrmsr(p,0xc00110e0,0x300));
    assert(b.out(p,0xcd6,1,1) && b.in(p,0xcd7,1,&v) && v==0xb);
    assert(b.in(p,0xb00,1,&v) && v==0);
    assert(b.out(p,0xb0e,1,41));
    assert(b.read(p,0xfed80a0e,&byte,1) && byte==41);
    p->smbus.host_status=0x1e;p->smbus.asf_status=0x9e;
    byte=2;assert(b.write(p,0xfed80a00,&byte,1));
    assert(b.in(p,0xb00,1,&v) && v==0x1c);
    assert(b.in(p,0xb20,1,&v) && v==0x9e);
    assert(b.out(p,0xb20,1,0xff) && p->smbus.asf_status==0);
    assert(!b.out(p,0xb21,1,0x1f));
    assert(!b.in(p,0xb00,2,&v));
    assert(!b.read(p,0xfed80a00,&v,4));
    v=0xb12;assert(!b.write(p,0xfed80300,&v,4) && p->lpc.pm_decode==0xb10);
    assert(b.out(p,0xcd6,1,1) && b.out(p,0xcd7,1,0xc));
    assert(!b.in(p,0xb00,1,&v) && b.in(p,0xc00,1,&v) && v==0x1c);
    assert(b.out(p,0xcd6,1,4) && b.out(p,0xcd7,1,0));
    byte=99;assert(!b.read(p,0xfed80a00,&byte,1) && byte==99);
    assert(b.out(p,0xc00,1,0xff) && !p->smbus.host_status);
    assert(b.out(p,0xcd7,1,2));
    assert(b.read(p,0xfed80a00,&byte,1) && byte==0);
    assert(b.out(p,0xcd6,1,0) && b.out(p,0xcd7,1,0));
    assert(!b.in(p,0xc00,1,&v));
    assert(b.read(p,0xfed80a0e,&byte,1) && byte==41);
    v=0;assert(b.write(p,0xfed80300,&v,4));
    assert(!b.wrmsr(p,0xc00110e0,0x300)); /* Changed controller has no S3 retention contract. */
    p->paused=true;assert(!b.in(p,0xcd7,1,&v) && !b.write(p,0xfed80a0e,&byte,1));
    free(p);free(ram);puts("Firmware SMBus alias, decode, relocation and S3 rejection passed");
}

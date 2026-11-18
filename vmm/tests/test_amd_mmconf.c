#include "amd_mmconf.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
struct endpoint { unsigned calls,bus,device,function,offset,size;uint32_t value;bool reject; };
static bool read_config(void *ctx,unsigned bus,unsigned device,unsigned function,unsigned offset,unsigned size,uint32_t *value) {
    struct endpoint *e=ctx;e->calls++;e->bus=bus;e->device=device;e->function=function;e->offset=offset;e->size=size;
    *value=e->value;return !e->reject;
}
static bool write_config(void *ctx,unsigned bus,unsigned device,unsigned function,unsigned offset,unsigned size,uint32_t value) {
    struct endpoint *e=ctx;if(e->reject)return false;
    e->calls++;e->bus=bus;e->device=device;e->function=function;e->offset=offset;e->size=size;e->value=value;return true;
}
int main(void) {
    struct amd_mmconf m;amd_mmconf_init(&m);
    uint8_t bytes[4]={1,2,3,4};uint64_t base=55,size=66;
    assert(m.value==0 && !amd_mmconf_window(&m,&base,&size) && base==55 && size==66);
    assert(!amd_mmconf_read(&m,0,bytes,4) && bytes[0]==1);
    struct endpoint e={.value=0x12345678};m.context=&e;m.read=read_config;m.write=write_config;
    for(unsigned range=0;range<=8;range++) {
        assert(amd_mmconf_configure(&m,UINT64_C(0x100000000)|(range<<2)|1));
        assert(amd_mmconf_window(&m,&base,&size) && base==UINT64_C(0x100000000) && size==(UINT64_C(1)<<(20+range)));
        uint64_t address=base+size-4;
        assert(amd_mmconf_read(&m,address,bytes,4));
        assert(e.bus==(1u<<range)-1 && e.device==31 && e.function==7 && e.offset==4092 && e.size==4);
        assert(bytes[0]==0x78 && bytes[3]==0x12);
        unsigned calls=e.calls;
        assert(!amd_mmconf_read(&m,base-1,bytes,1));
        assert(!amd_mmconf_read(&m,base+size,bytes,1) && e.calls==calls);
    }
    assert(amd_mmconf_configure(&m,0xf8000019));
    uint64_t address=UINT64_C(0xf8000000)+(17u<<20)+(5u<<15)+(3u<<12)+0xabc;
    assert(amd_mmconf_read(&m,address,bytes,4));
    assert(e.bus==17 && e.device==5 && e.function==3 && e.offset==0xabc);
    const uint8_t data[]={0xef,0xbe,0xad,0xde};
    for(unsigned width=1;width<=4;width*=2) {
        assert(amd_mmconf_write(&m,address,data,width));
        assert(e.value==(width==1?0xef:width==2?0xbeef:0xdeadbeef));
        assert(e.size==width);
    }
    unsigned calls=e.calls;
    for(unsigned width=0;width<=8;width++)if(width!=1 && width!=2 && width!=4)
        assert(!amd_mmconf_read(&m,address,bytes,width));
    assert(!amd_mmconf_write(&m,address+1,data,2));
    assert(!amd_mmconf_read(&m,0xfbffffff,bytes,2));
    assert(!amd_mmconf_read(&m,UINT64_MAX,bytes,4));
    assert(!amd_mmconf_read(&m,address,NULL,4) && !amd_mmconf_write(&m,address,NULL,4));
    assert(e.calls==calls);
    const uint64_t invalid[]={2,0xf8000041,0xf8000025,UINT64_C(0x1000000000001),0xf8100019};
    for(unsigned i=0;i<sizeof invalid/sizeof *invalid;i++) {
        uint64_t before=m.value;
        assert(!amd_mmconf_configure(&m,invalid[i]) && m.value==before);
    }
    e.reject=true;memset(bytes,0xaa,sizeof bytes);uint32_t previous=e.value;
    assert(!amd_mmconf_read(&m,address,bytes,4) && bytes[0]==0xaa && bytes[3]==0xaa);
    assert(!amd_mmconf_write(&m,address,data,4) && e.value==previous);
    assert(amd_mmconf_configure(&m,0xf8000018));calls=e.calls;
    assert(!amd_mmconf_read(&m,address,bytes,4) && e.calls==calls);
    assert(m.context==&e && m.read==read_config);
    puts("AMD MMIO configuration register, BDF decoding and rejection tests passed");
}

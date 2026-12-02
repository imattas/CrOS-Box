#include "amd_fch_lpc.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned calls;static uint8_t post;
static bool reject_endpoint;
static bool endpoint(void *ctx,uint8_t value) {
    (void)ctx;if(reject_endpoint)return false;
    calls++;post=value;return true;
}
int main(void) {
    struct amd_fch_lpc d;amd_fch_lpc_init(&d);d.port80=endpoint;
    uint32_t value=99;uint8_t byte=99;
    assert(amd_fch_lpc_resume_ready(&d));
    assert(amd_fch_lpc_mmio_read(&d,0xfed80304,&value,4) && value==2);
    for(unsigned index=4;index<8;index++) {
        assert(amd_fch_lpc_out(&d,0xcd6,1,index));
        assert(amd_fch_lpc_in(&d,0xcd7,1,&value) && value==(index==4?2u:0u));
        if(index>4) {
            assert(!amd_fch_lpc_out(&d,0xcd7,1,1));
            assert(amd_fch_lpc_out(&d,0xcd7,1,0));
        }
    }
    uint32_t control=1;assert(!amd_fch_lpc_mmio_write(&d,0xfed80304,&control,4)); /* BIOSRAM absent. */
    control=2;assert(!amd_fch_lpc_mmio_write(&d,0xfed80305,&control,2));
    assert(!amd_fch_lpc_mmio_read(&d,0xfed80304,&value,3));
    struct amd_fch_lpc preserved=d;
    control=3;assert(!amd_fch_lpc_mmio_write(&d,0xfed80304,&control,1));
    assert(!memcmp(&d,&preserved,sizeof d));
    uint16_t half=2;assert(amd_fch_lpc_mmio_write(&d,0xfed80304,&half,2));
    byte=2;assert(amd_fch_lpc_mmio_write(&d,0xfed80304,&byte,1));
    assert(d.acpi_mmio_decode==2);
    control=0;assert(amd_fch_lpc_mmio_write(&d,0xfed80304,&control,4));
    value=99;assert(!amd_fch_lpc_mmio_read(&d,0xfed80304,&value,4) && value==99);
    assert(!amd_fch_lpc_mmio_read(&d,0xfed803ec,&byte,1));
    control=2;assert(!amd_fch_lpc_mmio_write(&d,0xfed80304,&control,4));
    assert(!amd_fch_lpc_resume_ready(&d));
    assert(amd_fch_lpc_out(&d,0xcd6,1,4) && amd_fch_lpc_out(&d,0xcd7,1,2));
    assert(amd_fch_lpc_resume_ready(&d));
    value=99;assert(amd_fch_lpc_mmio_read(&d,0xfed80306,&value,2) && !(value&0xffff));
    assert(amd_fch_lpc_out(&d,0xcd6,1,0xec));
    assert(amd_fch_lpc_in(&d,0xcd7,1,&value) && !value);
    assert(amd_fch_lpc_mmio_read(&d,0xfed803ec,&byte,1) && !byte);
    assert(!amd_fch_lpc_out(&d,0x80,1,0xa0) && !calls);
    assert(amd_fch_lpc_out(&d,0xcd7,1,1));
    assert(amd_fch_lpc_mmio_read(&d,0xfed803ec,&byte,1) && byte==1);
    assert(!amd_fch_lpc_out(&d,0x80,1,0xa0) && !calls); /* Decode still disabled. */
    assert(amd_fch_lpc_config_write(&d,0,0x14,3,0x4a,1,0x20));
    assert(amd_fch_lpc_config_read(&d,0,0x14,3,0x48,4,&value) && value==0x200000);
    d.port80=NULL;assert(!amd_fch_lpc_out(&d,0x80,1,0xa0) && !calls);
    d.port80=endpoint;reject_endpoint=true;struct amd_fch_lpc rejected=d;
    assert(!amd_fch_lpc_out(&d,0x80,1,0xa0) && !calls && !memcmp(&d,&rejected,sizeof d));
    reject_endpoint=false;
    assert(amd_fch_lpc_out(&d,0x80,1,0xa0) && calls==1 && post==0xa0);
    byte=0;assert(amd_fch_lpc_mmio_write(&d,0xfed803ec,&byte,1));
    assert(amd_fch_lpc_in(&d,0xcd7,1,&value) && !value);
    assert(!amd_fch_lpc_out(&d,0x80,1,0xa2) && calls==1);
    assert(!amd_fch_lpc_resume_ready(&d));
    struct amd_fch_lpc before=d;
    assert(!amd_fch_lpc_out(&d,0xcd7,2,1));
    assert(!amd_fch_lpc_out(&d,0xcd7,1,2)); /* A20 pin behavior unsupported. */
    assert(!amd_fch_lpc_out(&d,0xcd7,1,4)); /* AB bypass unsupported. */
    assert(!amd_fch_lpc_config_write(&d,0,0x14,3,0x48,4,1));
    assert(!amd_fch_lpc_config_write(&d,0,0x14,3,0x44,4,0x40)); /* UART unimplemented. */
    assert(!amd_fch_lpc_config_write(&d,0,0x14,3,0xa0,4,0xfec10002)); /* SPI routing unimplemented. */
    assert(!memcmp(&d,&before,sizeof d));
    const unsigned regs[]={0x44,0x4c,0x60,0x90};
    for(unsigned i=0;i<sizeof regs/sizeof *regs;i++) {
        assert(amd_fch_lpc_config_write(&d,0,0x14,3,regs[i],4,0));
        assert(amd_fch_lpc_config_read(&d,0,0x14,3,regs[i],4,&value) && !value);
        assert(!amd_fch_lpc_config_write(&d,0,0x14,3,regs[i],4,UINT32_MAX));
    }
    value=99;assert(!amd_fch_lpc_config_read(&d,0,0x14,0,0x48,4,&value) && value==99);
    assert(!amd_fch_lpc_config_read(&d,0,0x14,3,0x49,4,&value) && value==99);
    assert(!amd_fch_lpc_config_read(&d,0,0x14,3,0,4,&value) && value==99);
    assert(!amd_fch_lpc_config_read(&d,0,0x14,3,0x48,0,&value));
    assert(!amd_fch_lpc_config_read(&d,0,0x14,3,0x48,8,&value));
    assert(!amd_fch_lpc_mmio_read(&d,0xfed803ec,&byte,2));
    assert(amd_fch_lpc_out(&d,0xcd6,1,0xed));
    assert(!amd_fch_lpc_in(&d,0xcd7,1,&value) && value==99);
    assert(!amd_fch_lpc_out(&d,0xcd7,1,0));
    assert(amd_fch_lpc_config_write(&d,0,0x14,3,0x48,4,0));
    assert(amd_fch_lpc_resume_ready(&d));
    puts("FCH indexed/MMIO alias, PCI decode, controller gating and rejection passed");
}

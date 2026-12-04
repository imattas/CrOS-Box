#include "firmware_platform.h"
#include "amd_pstate.h"
#include <string.h>

static bool configure_pm_decode(void *context,uint32_t value) {
    struct firmware_platform *p=context;
    /* Reset, legacy IO, clocking and other PM00 functions need real backends. */
    return !p->paused && !(value&~UINT32_C(0xff10));
}
static bool smbus_mmio(uint32_t address) {
    return address>=0xfed80900 && address<0xfed80b00;
}
static bool smbus_io(const struct firmware_platform *p,uint16_t port) {
    uint32_t base=p->lpc.pm_decode&0xff00;
    return (p->lpc.pm_decode&0x10) && port>=base && port-base<0x40;
}
static bool spi_contains(const struct firmware_platform *p,uint32_t address) {
    uint32_t base=p->lpc.spi_bar&AMD_FCH_SPI_BASE_MASK;
    return p->nor.bytes && base && address>=base && address-base<256;
}
static bool configure_prefetch(void *context,uint32_t value) {
    struct firmware_platform *p=context;
    if(p->paused || (value&~UINT32_C(0x01800000)))return false;
    unsigned enabled=((value>>24)&1)|((value>>22)&2);
    return firmware_rom_configure(&p->rom,enabled);
}
static bool spi_overlaps(const struct firmware_platform *p,uint64_t base,uint64_t size) {
    uint32_t spi_base=p->lpc.spi_bar&AMD_FCH_SPI_BASE_MASK;
    return p->nor.bytes && ((spi_base && base<(uint64_t)spi_base+256 && base+size>spi_base) ||
        ((p->lpc.spi_bar&2) && base+size>UINT64_C(0xff000000)));
}
static bool configure_spi(void *context,uint32_t value) {
    struct firmware_platform *p=context;uint64_t config_base,config_size;
    if(p->paused || !p->nor.bytes)return false;
    uint32_t base=value&AMD_FCH_SPI_BASE_MASK;
    if((value&2) && (p->memory.size>UINT64_C(0xff000000) || (base && (uint64_t)base+256>UINT64_C(0xff000000)) ||
       ((p->lapic.bar&0x800) && (p->lapic.bar&AMD_APIC_BASE_MASK)+4096>UINT64_C(0xff000000)) ||
       (amd_mmconf_window(&p->mmconf,&config_base,&config_size) && config_base+config_size>UINT64_C(0xff000000))))return false;
    if(!base)return true;
    uint64_t end=(uint64_t)base+256;
    return base>=p->memory.size && end<=UINT64_C(0x100000000) &&
        !(base<UINT64_C(0xfed90000) && end>UINT64_C(0xfed80000)) &&
        !((p->lapic.bar&0x800) && base<(p->lapic.bar&AMD_APIC_BASE_MASK)+4096 && end>(p->lapic.bar&AMD_APIC_BASE_MASK)) &&
        !(amd_mmconf_window(&p->mmconf,&config_base,&config_size) && base<config_base+config_size && end>config_base);
}
static bool mmio_read(void *context,uint32_t address,void *bytes,size_t size) {
    struct firmware_platform *p=context;
    if(address>=0xfed80000 && address<0xfed90000 && !(p->lpc.acpi_mmio_decode&2))return false;
    if(smbus_mmio(address)) {
        uint32_t value;
        if(!bytes || size!=1 || !amd_smbus_read(&p->smbus,address<0xfed80a00,address&255,1,&value))return false;
        *(uint8_t *)bytes=(uint8_t)value;return true;
    }
    if(spi_contains(p,address)) {
        uint64_t value;
        if(!bytes || size>8 || !amd_spi_read(&p->spi,address-(p->lpc.spi_bar&AMD_FCH_SPI_BASE_MASK),(unsigned)size,&value))return false;
        for(size_t i=0;i<size;i++)((uint8_t *)bytes)[i]=(uint8_t)(value>>(8*i));
        return true;
    }
    if(address>=0xfed80300 && address<0xfed80400)return amd_fch_lpc_mmio_read(&p->lpc,address,bytes,size);
    if(amd_lapic_contains(&p->lapic,address))return amd_lapic_read(&p->lapic,address,bytes,size);
    if(amd_mmconf_contains(&p->mmconf,address))return amd_mmconf_read(&p->mmconf,address,bytes,size);
    return amd_pm_read(&p->pm,address,bytes,size);
}
static bool mmio_write(void *context,uint32_t address,const void *bytes,size_t size) {
    struct firmware_platform *p=context;
    if(address>=0xfed80000 && address<0xfed90000 && !(p->lpc.acpi_mmio_decode&2))return false;
    if(smbus_mmio(address)) {
        return bytes && size==1 && amd_smbus_write(&p->smbus,address<0xfed80a00,address&255,1,*(const uint8_t *)bytes);
    }
    if(spi_contains(p,address)) {
        if(!bytes || size>8)return false;
        uint64_t value=0;for(size_t i=0;i<size;i++)value|=(uint64_t)((const uint8_t *)bytes)[i]<<(8*i);
        if(!amd_spi_write(&p->spi,address-(p->lpc.spi_bar&AMD_FCH_SPI_BASE_MASK),(unsigned)size,value))return false;
        p->spi_touched=true;return true;
    }
    if(address>=0xfed80300 && address<0xfed80400)return amd_fch_lpc_mmio_write(&p->lpc,address,bytes,size);
    if(amd_lapic_contains(&p->lapic,address))return amd_lapic_write(&p->lapic,address,bytes,size);
    if(amd_mmconf_contains(&p->mmconf,address))return amd_mmconf_write(&p->mmconf,address,bytes,size);
    return amd_pm_write(&p->pm,address,bytes,size);
}
static bool rom_read(void *context,uint32_t address,void *bytes,size_t size) {
    struct firmware_platform *p=context;
    if(p->paused || !p->nor.bytes || !(p->lpc.spi_bar&2) || !(p->lpc.decode&0x10) || !bytes || address<UINT32_C(0xff000000) ||
       !size || size>UINT64_C(0x100000000)-address)return false;
    uint64_t start=(uint64_t)(p->lpc.rom_range2&0xffff)<<16;
    uint64_t end=((uint64_t)(p->lpc.rom_range2>>16)+1)<<16;
    if(address<start || address>=end || size>end-address)return false;
    return firmware_rom_read(&p->rom,FIRMWARE_ROM_HOST,address-UINT32_C(0xff000000),bytes,size);
}
static bool rom_enabled(void *context) {
    struct firmware_platform *p=context;return p->nor.bytes && (p->lpc.spi_bar&2) && (p->lpc.decode&0x10);
}

static bool sleep_request(void *context,unsigned type) {
    struct firmware_platform *p=context;
    if(type!=3 || p->paused || !amd_lapic_resume_ready(&p->lapic) ||
       !amd_fch_lpc_resume_ready(&p->lpc) || p->spi_touched || p->smbus.touched || !firmware_resume_suspend(&p->resume))return false;
    p->paused=true;return true;
}
bool firmware_platform_init(struct firmware_platform *p,uint8_t *ram,size_t size,uint32_t base) {
    if(!p || !ram || !size || size>UINT32_MAX || (size&0x7fffff))return false;
    memset(p,0,sizeof *p);
    if(!firmware_memory_init(&p->memory,ram,size))return false;
    x86_fw_reset(&p->cpu,base);p->memory.cr0=&p->cpu.cr0;
    amd_pm_cold_reset(&p->pm);firmware_resume_init(&p->resume);
    amd_mmconf_init(&p->mmconf);
    amd_lapic_init(&p->lapic,0,true);
    amd_fch_lpc_init(&p->lpc);
    amd_smbus_init(&p->smbus);
    pci_config_mech1_init(&p->pci_config,&p->lpc,
        amd_fch_lpc_config_read,amd_fch_lpc_config_write);
    p->lpc.pm_context=p;p->lpc.configure_pm_decode=configure_pm_decode;
    p->mmconf.context=&p->lpc;p->mmconf.read=amd_fch_lpc_config_read;p->mmconf.write=amd_fch_lpc_config_write;
    p->pm.context=p;p->pm.sleep_request=sleep_request;
    p->memory.mmio_context=p;p->memory.mmio_read=mmio_read;p->memory.mmio_write=mmio_write;
    return true;
}
bool firmware_platform_attach_flash(struct firmware_platform *p,uint8_t *flash,size_t size) {
    if(!p || !flash || size!=SPI_NOR_SIZE || p->nor.bytes || p->paused || p->resume.captured)return false;
    if(!firmware_rom_init(&p->rom,flash,size))return false;
    spi_nor_init(&p->nor,flash,NULL,NULL);p->nor.status1=0x9c;p->nor.wp_asserted=true;
    amd_spi_init(&p->spi,spi_nor_transfer,&p->nor);
    p->lpc.spi_context=p;p->lpc.configure_spi=configure_spi;
    p->lpc.configure_prefetch=configure_prefetch;
    p->memory.rom_read=rom_read;
    p->memory.rom_enabled=rom_enabled;
    return true;
}
static bool read_memory(void *context,uint32_t address,void *bytes,size_t size) {
    struct firmware_platform *p=context;
    return !p->paused && firmware_memory_read(&p->memory,address,bytes,size);
}
static bool write_memory(void *context,uint32_t address,const void *bytes,size_t size) {
    struct firmware_platform *p=context;
    return !p->paused && firmware_memory_write(&p->memory,address,bytes,size);
}
static bool cache(void *context,bool writeback) {
    struct firmware_platform *p=context;
    return !p->paused && firmware_memory_cache(&p->memory,writeback);
}
static bool load_fence(void *context) {
    struct firmware_platform *p=context;
    /* All modeled reads complete synchronously, with no speculative loads or
     * outstanding transactions. Dirty WB lines remain resident: LFENCE does
     * not imply WBINVD, INVD, or completion of stores to backing RAM. */
    return !p->paused;
}
static bool store_fence(void *context) {
    struct firmware_platform *p=context;
    /* Stores execute synchronously in this single-CPU model. Its memory
     * backend has no store or WC queue; WB cache lines are already coherent
     * model state, and SFENCE must not write them back or invalidate them. */
    return !p->paused;
}
static bool in(void *context,uint16_t port,unsigned width,uint32_t *value) {
    struct firmware_platform *p=context;
    if(!p->paused && (port==0xcf8 || (port>=0xcfc && port<=0xcff)))
        return pci_config_mech1_io(&p->pci_config,port,width,false,value);
    if(!p->paused && smbus_io(p,port))return amd_smbus_read(&p->smbus,(port&0x20)!=0,port&0x1f,width,value);
    return !p->paused && amd_fch_lpc_in(&p->lpc,port,width,value);
}
static bool out(void *context,uint16_t port,unsigned width,uint32_t value) {
    struct firmware_platform *p=context;
    if(!p->paused && (port==0xcf8 || (port>=0xcfc && port<=0xcff)))
        return pci_config_mech1_io(&p->pci_config,port,width,true,&value);
    if(!p->paused && smbus_io(p,port))return amd_smbus_write(&p->smbus,(port&0x20)!=0,port&0x1f,width,value);
    return !p->paused && amd_fch_lpc_out(&p->lpc,port,width,value);
}
bool firmware_platform_rdmsr(void *context,uint32_t index,uint64_t *value) {
    struct firmware_platform *p=context;
    if(p->paused || !value)return false;
    if(index==AMD_APIC_BAR){*value=p->lapic.bar;return true;}
    if(index==AMD_MMIO_CONF_BASE){*value=p->mmconf.value;return true;}
    if(amd_pstate_read(index,value))return true;
    /* S3_RESUME_EIP read semantics have not been established. */
    return firmware_memory_rdmsr(&p->memory,index,value);
}
bool firmware_platform_wrmsr(void *context,uint32_t index,uint64_t value) {
    struct firmware_platform *p=context;
    if(p->paused)return false;
    if(index==AMD_APIC_BAR) {
        struct amd_lapic candidate=p->lapic;uint64_t config_base,config_size;
        if(!amd_lapic_configure(&candidate,value))return false;
        uint64_t base=value&AMD_APIC_BASE_MASK;
        if((value&0x800) && (base<p->memory.size || base+4096>UINT64_C(0x100000000) ||
           (base<UINT64_C(0xfed90000) && base+4096>UINT64_C(0xfed80000)) || spi_overlaps(p,base,4096) ||
           (amd_mmconf_window(&p->mmconf,&config_base,&config_size) &&
            base<config_base+config_size && base+4096>config_base)))return false;
        p->lapic=candidate;return true;
    }
    if(index==AMD_MMIO_CONF_BASE) {
        struct amd_mmconf candidate=p->mmconf;uint64_t base,size;
        if(!amd_mmconf_configure(&candidate,value))return false;
        /* Low-address diagnostic platform: disallow RAM aliases, windows above
         * 4 GiB, and overlap with the implemented FCH/PM1 block. This is a
         * supported-profile restriction, not a claimed silicon fault rule. */
        if(amd_mmconf_window(&candidate,&base,&size) &&
           (base<p->memory.size || base+size>UINT64_C(0x100000000) ||
            (base<UINT64_C(0xfed90000) && base+size>UINT64_C(0xfed80000)) || spi_overlaps(p,base,size) ||
            ((p->lapic.bar&0x800) && base<(p->lapic.bar&AMD_APIC_BASE_MASK)+4096 &&
             base+size>(p->lapic.bar&AMD_APIC_BASE_MASK))))return false;
        p->mmconf=candidate;return true;
    }
    /* Pinned coreboot e6103af7ae write_resume_eip.c: a single write captures
     * CPU state for restoration at the supplied entry on S3 wake. Repeated
     * writes reject; the interpreter still cannot deliver the hardware fault.
     * Capture precedes WRMSR's IP commit, but replaces the saved IP with entry. */
    if(index==0xc00110e0) {
        if(!amd_lapic_resume_ready(&p->lapic) || !amd_fch_lpc_resume_ready(&p->lpc) || p->spi_touched || p->smbus.touched)return false;
        if(!firmware_resume_capture(&p->resume,&p->cpu,&p->memory,value))return false;
        p->saved_mmconf=p->mmconf.value;p->saved_apic_bar=p->lapic.bar;p->saved_pm_index=p->lpc.pm_index;return true;
    }
    return firmware_memory_wrmsr(&p->memory,index,value);
}
static bool cpuid(void *context,uint32_t leaf,uint32_t subleaf,uint32_t result[4]) {
    struct firmware_platform *p=context;(void)subleaf;
    if(p->paused || !result)return false;
    uint32_t values[4];
    switch(leaf) {
    case 0x80000000:
        values[0]=0x8000001f;values[1]=0x68747541;values[2]=0x444d4163;values[3]=0x69746e65;break;
    case 0x80000008:
        /* Diagnostic subset, not physical SKU equivalence. AMD55570-B1 p81:
         * EBX[0:2] advertise CLZERO, IRPerfCount and FP error-pointer restore.
         * None is implemented. Keep them clear until their contracts exist. */
        values[0]=0x3030;values[1]=0;values[2]=0;values[3]=0;break;
    default:return false;
    }
    memcpy(result,values,sizeof values);return true;
}
struct x86_fw_bus firmware_platform_bus(struct firmware_platform *p) {
    return (struct x86_fw_bus){.context=p,.read=read_memory,.write=write_memory,.in=in,.out=out,
        .cpuid=cpuid,.rdmsr=firmware_platform_rdmsr,.wrmsr=firmware_platform_wrmsr,.cache=cache,
        .load_fence=load_fence,.store_fence=store_fence};
}
enum x86_fw_result firmware_platform_step(struct firmware_platform *p,const struct x86_fw_bus *bus) {
    if(!bus || bus->context!=p)return X86_FW_INVALID;
    if(p->paused)return X86_FW_UNSUPPORTED;
    return x86_fw_step(&p->cpu,bus);
}
bool firmware_platform_wake(struct firmware_platform *p) {
    if(!p->paused || p->pm.sleep_type!=3 || !p->resume.suspended || !amd_lapic_resume_ready(&p->lapic) ||
       !amd_fch_lpc_resume_ready(&p->lpc) || p->spi_touched || p->smbus.touched)return false;
    if(!firmware_resume_restore(&p->resume))return false;
    p->mmconf.value=p->saved_mmconf;
    p->lapic.bar=p->saved_apic_bar;
    p->lpc.pm_index=p->saved_pm_index;
    /* sleep_type was checked above and restore cannot change PM1. */
    amd_pm_wake(&p->pm);p->paused=false;return true;
}

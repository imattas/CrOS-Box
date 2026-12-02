/* Bounded original Link reset diagnostic using the existing software CPU.
 * No WHP fallback, invented CPU identity, or chipset responses. Caller pins AP. */
#include "x86_firmware.h"
#include "link_boot_scratch.h"
#include "intel_apic_reset.h"
#include "invariant_tsc.h"
#include "intel_spi_rom.h"
#include "intel_rcba.h"
#include "intel_gcs.h"
#include "intel_spi_descriptor.h"
#include "intel_spi_clock.h"
#include "intel_rtc_ram.h"
#include "link_target_cpuid.h"
#include "intel_soft_reset.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct fixture {struct intel_apic_reset apic;uint8_t *rom;struct link_boot_scratch scratch;unsigned reads,posts;
    struct invariant_tsc tsc;LARGE_INTEGER qpc_epoch,qpc_frequency;
    struct intel_spi_rom spi_rom;uint32_t pci_address;struct intel_rcba rcba;struct intel_gcs gcs;
    struct intel_spi_descriptor descriptor;struct intel_spi_clock sw_clock;struct intel_rtc_ram rtc;
    const struct x86_fw_cpu *cpu;struct intel_soft_reset soft_reset;};
static bool target_cpuid(void *context,uint32_t leaf,uint32_t subleaf,uint32_t out[4]){
    struct fixture *f=context;
    /* CPUID does not change CR4. The committed pre-instruction CPU is the
     * same control state as the interpreter's transactional copy here. */
    bool ok=f->cpu && link_target_cpuid(leaf,subleaf,f->cpu->cr4,&f->apic,out);
    printf("CPUID leaf=%08x subleaf=%08x CR4=%08x accepted=%u\n",leaf,subleaf,f->cpu?f->cpu->cr4:0,ok);
    if(ok)printf("CPUID result=%08x:%08x:%08x:%08x\n",out[0],out[1],out[2],out[3]);
    return ok;
}
static bool read_tsc(void *context,uint64_t *value){
    struct fixture *f=context;LARGE_INTEGER current;
    if(!QueryPerformanceCounter(&current) || current.QuadPart<f->qpc_epoch.QuadPart)return false;
    uint64_t elapsed=(uint64_t)(current.QuadPart-f->qpc_epoch.QuadPart);
    uint64_t frequency=(uint64_t)f->qpc_frequency.QuadPart;
    uint64_t seconds=elapsed/frequency;
    if(seconds>UINT64_MAX/1000000000)return false;
    uint64_t fraction=((elapsed%frequency)*1000000000)/frequency;
    uint64_t whole=seconds*1000000000;
    if(whole>UINT64_MAX-fraction)return false;
    uint64_t now=whole+fraction;
    if(!invariant_tsc_read(&f->tsc,now,value))return false;
    printf("RDTSC elapsed_ns=%llu ticks=%llu ratio=%u\n",(unsigned long long)now,(unsigned long long)*value,f->tsc.ratio);
    return true;
}
static bool read_rom(void *context,uint32_t address,void *out,size_t size){
    struct fixture *f=context;
    uint32_t offset;
    if(intel_rcba_decode(&f->rcba,address,size,&offset)){
        uint32_t value;
        if(size==4 && offset>=0x3800 && intel_soft_reset_access(&f->soft_reset,offset-0x3800,4,false,&value)){
            memcpy(out,&value,4);printf("SOFT_RESET reg=%04x read=%08x\n",offset,value);return true;
        }
        if(size==4 && intel_rtc_ram_config(&f->rtc,offset,4,false,&value)){
            memcpy(out,&value,4);printf("RTC_CONFIG read=%08x\n",value);return true;
        }
        if(size==4 && intel_gcs_access(&f->gcs,offset,4,false,&value)){
            memcpy(out,&value,4);printf("GCS read=%08x\n",value);return true;
        }
        if(size==4 && offset>=0x3800 && intel_spi_descriptor_access(&f->descriptor,offset-0x3800,4,false,&value)){
            memcpy(out,&value,4);printf("%s read=%08x\n",offset==0x38b0?"FDOC":"FDOD",value);return true;
        }
        if(size==1 && offset>=0x3800 && intel_spi_clock_access(&f->sw_clock,offset-0x3800,1,false,false,&value)){
            uint8_t byte=(uint8_t)value;memcpy(out,&byte,1);printf("SSFC_CLOCK read=%02x\n",value);return true;
        }
        printf("RCBA read address=%08x offset=%04x size=%llu unsupported\n",address,offset,(unsigned long long)size);
        return false;
    }
    if(address>=0xfee00000u && address<0xfee01000u)return intel_apic_reset_read(&f->apic,address,out,size);
    if(!size || address<0xff800000u || size>UINT64_C(0x100000000)-address)return false;
    if(!intel_spi_rom_read(&f->spi_rom,address-0xff800000u,out,size))return false;
    f->reads++;return true;
}
static bool write_mmio(void *context,uint32_t address,const void *bytes,size_t size){
    struct fixture *f=context;uint32_t offset,value;
    if(!intel_rcba_decode(&f->rcba,address,size,&offset))return false;
    if(size==4){
        memcpy(&value,bytes,4);
        if(offset>=0x3800 && intel_soft_reset_access(&f->soft_reset,offset-0x3800,4,true,&value)){
            printf("SOFT_RESET reg=%04x write=%08x accepted\n",offset,value);return true;
        }
        if(intel_rtc_ram_config(&f->rtc,offset,4,true,&value)){
            printf("RTC_CONFIG write=%08x accepted\n",value);return true;
        }
        if(intel_gcs_access(&f->gcs,offset,4,true,&value)){
            printf("GCS write=%08x accepted\n",value);return true;
        }
        if(offset>=0x3800 && intel_spi_descriptor_access(&f->descriptor,offset-0x3800,4,true,&value)){
            printf("FDOC write=%08x accepted\n",value);return true;
        }
    }
    if(size==1 && offset>=0x3800){
        value=*(const uint8_t *)bytes;
        /* FLOCKDN reset=0. All HSFS writes remain unsupported; when added,
         * bind their shared lock state rather than keeping this reset input. */
        if(intel_spi_clock_access(&f->sw_clock,offset-0x3800,1,true,false,&value)){
            printf("SSFC_CLOCK write=%02x accepted\n",value);return true;
        }
    }
    printf("RCBA write address=%08x offset=%04x size=%llu unsupported\n",address,offset,(unsigned long long)size);
    return false;
}
static bool post_sink(void *context,bool pci,uint16_t port,uint8_t value){
    struct fixture *f=context;
    /* Diagnostic POST sinks distinguish buses, without claiming an LPC EC or
     * PCI bridge implementation. Completion is synchronous. */
    printf("POST sink=%s port=%04x value=%02x\n",pci?"PCI":"LPC",port,value);
    if(port==0x80){f->posts++;printf("POST=%02x\n",value);}
    return true;
}
static bool output(void *context,uint16_t port,unsigned width,uint32_t value){
    struct fixture *f=context;
    printf("OUT port=%04x width=%u value=%08x\n",port,width,value);
    if(port>=0x70 && port<=0x77)return intel_rtc_ram_io(&f->rtc,port,width,true,&value);
    if(intel_gcs_post_index(port)>=0)return intel_gcs_post(&f->gcs,port,width,true,&value,post_sink,f);
    if(port==0xcf8 && width==4){
        if(value!=0x8000f8dc && value!=0x8000f8f0 && !link_boot_scratch_io(&f->scratch,port,width,true,&value))return false;
        f->pci_address=value;return true;
    }
    if(f->pci_address==0x8000f8dc)
        return port==0xcfc && intel_spi_rom_control(&f->spi_rom,width,true,&value);
    if(f->pci_address==0x8000f8f0){
        uint32_t base=value&0xffffc000u;
        /* The fixture has no arbitration for ROM/APIC decode collisions. */
        if((value&1) && (base>=0xff800000u || base==0xfee00000u))return false;
        return port==0xcfc && intel_rcba_config(&f->rcba,width,true,&value);
    }
    return link_boot_scratch_io(&f->scratch,port,width,true,&value);
}
static bool input(void *context,uint16_t port,unsigned width,uint32_t *value){
    struct fixture *f=context;printf("IN port=%04x width=%u\n",port,width);
    if(port>=0x70 && port<=0x77)return intel_rtc_ram_io(&f->rtc,port,width,false,value);
    if(intel_gcs_post_index(port)>=0)return intel_gcs_post(&f->gcs,port,width,false,value,post_sink,f);
    if(port==0xcf8 && width==4){*value=f->pci_address;return true;}
    if(f->pci_address==0x8000f8dc){
        bool ok=port==0xcfc && intel_spi_rom_control(&f->spi_rom,width,false,value);
        if(ok)printf("BIOS_CNTL read=%02x\n",*value);
        return ok;
    }
    if(f->pci_address==0x8000f8f0)return port==0xcfc && intel_rcba_config(&f->rcba,width,false,value);
    return link_boot_scratch_io(&f->scratch,port,width,false,value);
}
static bool read_msr(void *context,uint32_t index,uint64_t *value){
    struct fixture *f=context;
    bool ok=intel_apic_reset_msr(&f->apic,index,value);
    printf("RDMSR index=%08x accepted=%u\n",index,ok);
    return ok;
}
static bool memory_fence(void *context){
    (void)context;
    /* This single-thread fixture has no RAM stores, DMA, posted MMIO writes,
     * deferred transactions. ROM demand/prefetch reads, APIC reads and accepted
     * PIO, RTC RAM, GCS and SPI configuration MMIO writes complete synchronously.
     * No CPU cache writeback/invalidation is performed.
     * Revisit this contract when adding mutable memory or asynchronous devices. */
    return true;
}
int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);if(argc!=2)return 2;
    struct fixture f={0};intel_apic_reset_init(&f.apic,0,true);f.rom=malloc(0x800000);if(!f.rom)return 1;
    intel_rtc_ram_system_reset(&f.rtc);
    FILE *file=fopen(argv[1],"rb");if(!file){free(f.rom);return 1;}
    size_t count=fread(f.rom,1,0x800000,file);int extra=fgetc(file);bool bad=ferror(file)!=0;fclose(file);
    if(count!=0x800000 || extra!=EOF || bad){free(f.rom);return 1;}
    if(!intel_spi_rom_init(&f.spi_rom,f.rom,0x800000)){free(f.rom);return 1;}
    if(!intel_spi_descriptor_load(&f.descriptor,f.rom,0x800000)){free(f.rom);return 1;}
    /* Profile inputs, not a physical GCS dump: SPI firmware documented by
     * Google; low NR inferred from published Link TCO initialization.
     * See docs/link-gcs-inventory.json and link-noreboot-evidence.json. */
    if(!intel_gcs_init(&f.gcs,3,false)){free(f.rom);return 1;}
    /* Nominal 1.8 GHz diagnostic profile, inferred from published Link TSC
     * calibration near 1.796 GHz. Not a physical MSR_PLATFORM_INFO dump.
     * No other MSR is inferred from this choice. No pause/resume is offered. */
    if(!QueryPerformanceFrequency(&f.qpc_frequency) || f.qpc_frequency.QuadPart<=0 ||
       (uint64_t)f.qpc_frequency.QuadPart>UINT64_MAX/1000000000 ||
       !QueryPerformanceCounter(&f.qpc_epoch) || f.qpc_epoch.QuadPart<0){free(f.rom);return 1;}
    invariant_tsc_reset(&f.tsc,18,0);
    struct x86_fw_cpu cpu;x86_fw_reset(&cpu,0xffff0000);
    f.cpu=&cpu;
    struct x86_fw_bus bus={.context=&f,.read=read_rom,.write=write_mmio,.out=output,.in=input,.rdmsr=read_msr,.memory_fence=memory_fence,.tsc=read_tsc,.cpuid=target_cpuid};
    puts("Original Link software CPU fixture; BSP ID0 reset subset; nominal 1.8 GHz TSC; inferred same-SKU target leaf1; incomplete instruction/MSR implementation");
    int result=1;
    for(unsigned step=0;step<256;step++){
        struct x86_fw_cpu before=cpu;
        uint64_t physical=(uint64_t)cpu.seg[X86_CS].base+cpu.ip;
        printf("step=%u CS=%04x base=%08x IP=%08x CR0=%08x CR3=%08x\n",step,cpu.seg[X86_CS].selector,cpu.seg[X86_CS].base,cpu.ip,cpu.cr0,cpu.cr3);
        enum x86_fw_result r=x86_fw_step(&cpu,&bus);
        if(r!=X86_FW_OK){
            printf("Stopped result=%u physical=%llx reads=%u posts=%u CPU_unchanged=%u\n",r,(unsigned long long)physical,f.reads,f.posts,memcmp(&cpu,&before,sizeof cpu)==0);
            printf("ECX=%08x XMM0=%08x:%08x:%08x:%08x\n",cpu.r[1],cpu.xmm[0][3],cpu.xmm[0][2],cpu.xmm[0][1],cpu.xmm[0][0]);
            printf("ESP=%08x\n",cpu.r[4]);
            printf("RTC_CONFIG value=%08x\n",f.rtc.control);
            printf("SW_CLOCK selector=%u nominal_hz=%u ordinary_read_hz=%u\n",f.sw_clock.selector,
                intel_spi_clock_hz(&f.sw_clock,false),intel_spi_clock_hz(&f.sw_clock,true));
            printf("SCRATCH address=%08x host=%08x sata=%08x\n",f.scratch.address,f.scratch.host,f.scratch.sata);
            printf("RCBA value=%08x\n",f.rcba.value);
            printf("GCS value=%08x LPC_POST80=%02x valid=%u PCI_POST80_valid=%u\n",f.gcs.value,
                f.gcs.shadow[0][0].value,f.gcs.shadow[0][0].valid,f.gcs.shadow[1][0].valid);
            printf("ROM bios_control=%02x demand=%llu prefetch=%llu hits=%llu\n",f.spi_rom.bios_control,
                (unsigned long long)f.spi_rom.demand_fills,(unsigned long long)f.spi_rom.prefetch_fills,
                (unsigned long long)f.spi_rom.cache_hits);
            if(memcmp(&cpu,&before,sizeof cpu)){free(f.rom);return 1;}
            result=3;break;
        }
    }
    free(f.rom);return result;
}

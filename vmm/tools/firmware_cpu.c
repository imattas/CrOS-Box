/* Separate, bounded diagnostic runner for the native firmware interpreter. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "x86_firmware.h"
#include "firmware_memory.h"
#include "amd_pm.h"
#include "firmware_platform.h"
#include "amd_pstate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define RAM_SIZE 0x20000000u
static uint64_t clock_start,clock_frequency;
/* Observe structures directly: diagnostic bus reads could change cache/device
 * state. This is evidence, not a save-state format (RAM/cache bytes omitted). */
static void stop_state(const struct firmware_platform *p,unsigned step,enum x86_fw_result result) {
    const struct x86_fw_cpu *s=&p->cpu;const struct firmware_memory *m=&p->memory;
    const struct amd_pm *pm=&p->pm;
    static const char *names[]={"eax","ecx","edx","ebx","esp","ebp","esi","edi"};
    unsigned valid=0,dirty=0;
    for(unsigned set=0;set<64;set++)for(unsigned way=0;way<8;way++) {
        valid+=m->cache[set][way].valid;
        dirty+=m->cache[set][way].valid && m->cache[set][way].dirty;
    }
    printf("FIRMWARE_STATE {\"schema\":1,\"replayable\":false,\"tsc_hz\":%llu,\"completed_steps\":%u,\"result\":%u,\"cpu\":{\"gpr\":{",
           (unsigned long long)amd_pstate_tsc_hz(),step,result);
    for(unsigned i=0;i<8;i++)printf("%s\"%s\":\"%08x\"",i?",":"",names[i],s->r[i]);
    printf("},\"ip\":\"%08x\",\"flags\":\"%08x\",\"cr0\":\"%08x\",\"cr3\":\"%08x\",\"cr4\":\"%08x\",\"segments\":[",
           s->ip,s->flags,s->cr0,s->cr3,s->cr4);
    for(unsigned i=0;i<6;i++)printf("%s{\"selector\":\"%04x\",\"base\":\"%08x\",\"limit\":\"%08x\",\"db\":%s}",
        i?",":"",s->seg[i].selector,s->seg[i].base,s->seg[i].limit,s->seg[i].db?"true":"false");
    printf("],\"gdtr\":{\"base\":\"%08x\",\"limit\":\"%04x\"},\"idtr\":{\"base\":\"%08x\",\"limit\":\"%04x\"},"
           "\"fp_control\":\"%04x\",\"fp_status\":\"%04x\",\"fp_tag\":\"%04x\",\"fp\":[",
           s->gdt_base,s->gdt_limit,s->idt_base,s->idt_limit,s->fp_control,s->fp_status,s->fp_tag);
    for(unsigned i=0;i<8;i++)printf("%s{\"significand\":\"%016llx\",\"sign_exponent\":\"%04x\"}",
        i?",":"",(unsigned long long)s->fp[i].significand,s->fp[i].sign_exponent);
    printf("]},\"memory\":{\"top_mem\":\"%016llx\",\"tom2\":\"%016llx\",\"syscfg\":\"%016llx\",\"def_type\":\"%016llx\",\"fixed\":[",
           (unsigned long long)m->top_mem,(unsigned long long)m->mtrr.tom2,
           (unsigned long long)m->mtrr.syscfg,(unsigned long long)m->mtrr.def_type);
    for(unsigned i=0;i<AMD_FIXED_BANKS;i++)printf("%s\"%016llx\"",i?",":"",(unsigned long long)m->mtrr.fixed[i]);
    printf("],\"variable\":[");
    for(unsigned i=0;i<16;i++)printf("%s\"%016llx\"",i?",":"",(unsigned long long)m->mtrr.variable[i]);
    printf("],\"cache_valid_lines\":%u,\"cache_dirty_lines\":%u},\"mmio_conf_base\":\"%016llx\",\"apic_bar\":\"%016llx\",\"lpc\":{\"pm_index\":%u,\"enabled\":%u,\"decode\":\"%08x\"},\"spi\":{\"bar\":\"%08x\",\"rom_range2\":\"%08x\",\"commands\":%llu,\"errors\":%llu,\"touched\":%s},\"pm_decode\":\"%08x\",\"smbus\":{\"timing\":%u,\"host_status\":%u,\"slave_status\":%u,\"asf_status\":%u,\"touched\":%s},\"acpi_mmio_decode\":\"%08x\",\"rom_prefetch\":{\"control\":\"%08x\",\"host_reads\":%llu,\"usb_reads\":%llu},\"pm1\":{\"control\":\"%04x\",\"status\":\"%04x\",\"sleep_type\":%u}}\n",
           valid,dirty,(unsigned long long)p->mmconf.value,(unsigned long long)p->lapic.bar,
           p->lpc.pm_index,p->lpc.lpc_enable,p->lpc.decode,p->lpc.spi_bar,p->lpc.rom_range2,
           (unsigned long long)p->spi.commands,(unsigned long long)p->spi.errors,p->spi_touched?"true":"false",
           p->lpc.pm_decode,p->smbus.timing,p->smbus.host_status,p->smbus.slave_status,p->smbus.asf_status,p->smbus.touched?"true":"false",
           p->lpc.acpi_mmio_decode,p->lpc.prefetch,(unsigned long long)p->rom.backing_reads[0],(unsigned long long)p->rom.backing_reads[1],
           pm->control,pm->status,pm->sleep_type);
}
static void trace_device(void *context,bool write,uint32_t address,const void *bytes,size_t size) {
    struct firmware_platform *p=context;
    if(size>4)return;
    uint32_t base=p->lpc.spi_bar&AMD_FCH_SPI_BASE_MASK;
    const char *name=amd_mmconf_contains(&p->mmconf,address)?"PCI config":
        p->nor.bytes && base && address>=base && address-base<256?"SPI MMIO":
        ((address>=0xfed80300 && address<0xfed80400) || (address>=0xfed80900 && address<0xfed80b00))?"FCH MMIO":NULL;
    if(!name)return;
    uint32_t value=0;for(size_t i=0;i<size;i++)value|=(uint32_t)((const uint8_t *)bytes)[i]<<(i*8);
    printf("%s %s address=%08x size=%zu value=%08x\n",name,write?"write":"read",address,size,value);
}
static bool read_memory(void *context,uint32_t address,void *bytes,size_t size) {
    struct x86_fw_bus bus=firmware_platform_bus(context);
    if(bus.read(context,address,bytes,size)) {
        trace_device(context,false,address,bytes,size);
        if(address==0xfed80804 && size>=2)
            printf("PM1 read address=%08x size=%zu value=%02x%02x\n",address,size,
                   ((uint8_t *)bytes)[1],((uint8_t *)bytes)[0]);
        return true;
    }
    printf("Memory read rejected address=%08x size=%zu\n",address,size);return false;
}
static bool write_memory(void *context,uint32_t address,const void *bytes,size_t size) {
    struct x86_fw_bus bus=firmware_platform_bus(context);
    if(bus.write(context,address,bytes,size)) {
        trace_device(context,true,address,bytes,size);
        /* Observation only: the pinned bootblock's tsc_freq_mhz stores at this
         * address. Log actual successful writes without altering guest data. */
        if(address==0x203b50c && size==4) {
            const uint8_t *b=bytes;uint32_t value=(uint32_t)b[0]|((uint32_t)b[1]<<8)|((uint32_t)b[2]<<16)|((uint32_t)b[3]<<24);
            const struct firmware_platform *p=context;
            printf("Watched firmware write IP=%08x address=%08x value=%08x\n",p->cpu.ip,address,value);
        }
        return true;
    }
    printf("Memory write rejected address=%08x size=%zu\n",address,size);return false;
}
static bool rdmsr(void *context,uint32_t index,uint64_t *value) {
    if(!firmware_platform_rdmsr(context,index,value)) {
        printf("Unmodeled RDMSR index=%08x\n",index);return false;
    }
    printf("RDMSR %08x: %016llx\n",index,(unsigned long long)*value);return true;
}
static bool wrmsr(void *context,uint32_t index,uint64_t value) {
    if(!firmware_platform_wrmsr(context,index,value)) {
        printf("Rejected WRMSR index=%08x value=%016llx\n",index,(unsigned long long)value);return false;
    }
    printf("WRMSR %08x: %016llx\n",index,(unsigned long long)value);return true;
}
/* Partial Family 17h target, AMD OSRR 56255 rev 3.03 pp. 57, 68.
 * Single-thread diagnostic topology, not a claim of a complete physical SKU.
 * Other leaves stop instead of returning invented zero-filled answers. */
static bool cpuid(void *context,uint32_t leaf,uint32_t subleaf,uint32_t result[4]) {
    (void)context;(void)subleaf;
    switch(leaf) {
    case 0x80000000:
        result[0]=0x8000001f;result[1]=0x68747541;result[2]=0x444d4163;result[3]=0x69746e65;break;
    case 0x80000008:
        result[0]=0x3030;result[1]=7;result[2]=0;result[3]=0;break;
    default:printf("Unmodeled CPUID leaf=%08x subleaf=%08x\n",leaf,subleaf);return false;
    }
    printf("CPUID %08x: %08x %08x %08x %08x\n",leaf,result[0],result[1],result[2],result[3]);
    return true;
}
static bool timestamp(void *context,uint64_t *ticks) {
    (void)context;LARGE_INTEGER now;
    if(!QueryPerformanceCounter(&now) || now.QuadPart<0 || (uint64_t)now.QuadPart<clock_start)return false;
    uint64_t elapsed=(uint64_t)now.QuadPart-clock_start;
    return amd_pstate_ticks(elapsed,clock_frequency,ticks);
}
static bool out(void *context,uint16_t port,unsigned width,uint32_t value) {
    struct firmware_platform *p=context;struct x86_fw_bus bus=firmware_platform_bus(p);
    if(port==0x80 && width==1) {
        /* Observe CPU POST cycles even before the LPC bus decodes port 80. */
        printf("POST %02x\n",value);
        if(!p->lpc.lpc_enable || !(p->lpc.decode&0x200000))return true;
    }
    if(bus.out(context,port,width,value)) {
        printf("Platform OUT port=%04x width=%u value=%08x\n",port,width,value);return true;
    }
    printf("Unmodeled OUT port=%04x width=%u value=%08x\n",port,width,value);return false;
}
static bool in(void *context,uint16_t port,unsigned width,uint32_t *value) {
    struct x86_fw_bus bus=firmware_platform_bus(context);
    if(bus.in(context,port,width,value)) {
        printf("Platform IN port=%04x width=%u value=%08x\n",port,width,*value);return true;
    }
    printf("Unmodeled IN port=%04x width=%u\n",port,width);return false;
}
static bool lpc_post(void *context,uint8_t value) {
    (void)context;printf("LPC routed POST %02x\n",value);return true;
}
static uint8_t *load_flash(const char *path) {
    FILE *file=fopen(path,"rb");if(!file){perror(path);return NULL;}
    uint8_t *flash=malloc(SPI_NOR_SIZE);if(!flash){fclose(file);return NULL;}
    size_t got=fread(flash,1,SPI_NOR_SIZE,file);int extra=fgetc(file);bool bad=ferror(file)!=0;fclose(file);
    if(got!=SPI_NOR_SIZE || extra!=EOF || bad) {
        fprintf(stderr,"AP flash must be exactly 16777216 bytes\n");free(flash);return NULL;
    }
    return flash;
}
int main(int argc,char **argv) {
    bool test_s3=argc==4 && !strcmp(argv[3],"--test-s3-wake"),woke=false;
    if(argc!=3 && !test_s3){fprintf(stderr,"Usage: firmware-cpu BOOTBLOCK AP_FLASH [--test-s3-wake]\n");return 1;}
    LARGE_INTEGER frequency,start;
    uint64_t zero_ticks;
    if(!QueryPerformanceFrequency(&frequency) || frequency.QuadPart<=0 ||
       !amd_pstate_ticks(0,(uint64_t)frequency.QuadPart,&zero_ticks) ||
       !QueryPerformanceCounter(&start) || start.QuadPart<0)return 1;
    clock_frequency=(uint64_t)frequency.QuadPart;clock_start=(uint64_t)start.QuadPart;
    uint8_t *ram=calloc(1,RAM_SIZE);if(!ram)return 1;
    FILE *file=fopen(argv[1],"rb");if(!file){perror(argv[1]);free(ram);return 1;}
    size_t got=fread(ram+0x2030000,1,65536,file);int extra=fgetc(file);bool bad=ferror(file)!=0;fclose(file);
    if(got!=65536 || extra!=EOF || bad){fprintf(stderr,"Bootblock must be exactly 65536 bytes\n");free(ram);return 1;}
    uint8_t *flash=load_flash(argv[2]);if(!flash){free(ram);return 1;}
    struct firmware_platform platform;
    if(!firmware_platform_init(&platform,ram,RAM_SIZE,0x2030000) ||
       !firmware_platform_attach_flash(&platform,flash,SPI_NOR_SIZE)){free(flash);free(ram);return 1;}
    platform.lpc.port80=lpc_post;
    struct x86_fw_cpu *s=&platform.cpu;
    struct firmware_memory *memory=&platform.memory;
    struct x86_fw_bus bus=firmware_platform_bus(&platform);
    bus.read=read_memory;bus.write=write_memory;bus.out=out;bus.in=in;bus.tsc=timestamp;
    bus.cpuid=cpuid;bus.rdmsr=rdmsr;bus.wrmsr=wrmsr;
    puts("Native partial firmware interpreter; PSP not executed; no Verified Boot claim");
    printf("Virtual TSC: %llu ticks/second, elapsed Windows performance-counter time\n",(unsigned long long)amd_pstate_tsc_hz());
    puts("Diagnostic fixed P0 timing profile: FID=40 DID=8; no physical voltage/current or dynamic P-state model");
    puts("Diagnostic AMD APIC entry: base=fee00000, BSP=1, ID=0, hardware disabled; interrupt delivery absent");
    puts("Diagnostic LPC entry: controller/decodes disabled, PM MMIO alias enabled; not physical reset state");
    printf("Read-only AP flash: %s; 16777216 bytes; initial SPI base zero and ROM decode disabled\n",argv[2]);
    puts("Diagnostic DRAM entry: 512 MiB backing, TOP_MEM=20000000, SYS_CFG=00100000, TOM2=0; no IORRs");
    puts("Diagnostic PM1 cold S0 entry: control=0000 status=0000; modeled CPU S3 lifecycle only");
    puts("S3 save storage is internal modeled state, not a physical AMD CC6 layout; no warm reset");
    if(test_s3)puts("Host-triggered S3 contract test; not a complete guest suspend/resume sequence");
    for(unsigned step=0;step<100000;step++) {
        enum x86_fw_result result=firmware_platform_step(&platform,&bus);
        if(result!=X86_FW_OK) {
            stop_state(&platform,step,result);
            uint8_t bytes[3]={0};
            uint64_t physical=(uint64_t)s->seg[X86_CS].base+s->ip;
            bool readable=!platform.paused && physical<=UINT32_MAX && firmware_memory_read(memory,(uint32_t)physical,bytes,3);
            printf("Stopped result=%u after %u steps IP=%08x bytes=%s%02x%02x%02x\n",
                result,step,s->ip,readable?"":"unreadable:",bytes[0],bytes[1],bytes[2]);
            printf("CS=%04x base=%08x limit=%08x db=%u CR0=%08x GDTR=%08x:%04x\n",
                s->seg[X86_CS].selector,s->seg[X86_CS].base,s->seg[X86_CS].limit,s->seg[X86_CS].db,
                s->cr0,s->gdt_base,s->gdt_limit);
            free(flash);free(ram);return 2;
        }
        if(test_s3 && platform.resume.captured && !woke) {
            const uint8_t request[]={0x00,0x2c}; /* SLP_EN | S3. */
            if(!bus.write(&platform,0xfed80804,request,sizeof request) || !platform.paused ||
               !firmware_platform_wake(&platform)) {
                fprintf(stderr,"Host-triggered S3 test failed\n");free(flash);free(ram);return 1;
            }
            printf("Host-triggered S3 test wake: restored IP=%08x\n",s->ip);woke=true;
        }
    }
    fprintf(stderr,"Instruction budget exhausted\n");free(flash);free(ram);return 3;
}

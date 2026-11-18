/* Separate, bounded diagnostic runner for the native firmware interpreter. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "x86_firmware.h"
#include "firmware_memory.h"
#include "amd_pm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define RAM_SIZE 0x20000000u
static uint64_t clock_start,clock_frequency;
static bool read_pm(void *context,uint32_t address,void *bytes,size_t size) {
    if(!amd_pm_read(context,address,bytes,size))return false;
    printf("PM1 read address=%08x size=%zu value=%02x%02x\n",address,size,
           ((uint8_t *)bytes)[1],((uint8_t *)bytes)[0]);return true;
}
static bool read_memory(void *context,uint32_t address,void *bytes,size_t size) {
    if(firmware_memory_read(context,address,bytes,size))return true;
    printf("Memory read rejected address=%08x size=%zu\n",address,size);return false;
}
static bool write_memory(void *context,uint32_t address,const void *bytes,size_t size) {
    if(firmware_memory_write(context,address,bytes,size))return true;
    printf("Memory write rejected address=%08x size=%zu\n",address,size);return false;
}
static bool rdmsr(void *context,uint32_t index,uint64_t *value) {
    if(!firmware_memory_rdmsr(context,index,value)) {
        printf("Unmodeled RDMSR index=%08x\n",index);return false;
    }
    printf("RDMSR %08x: %016llx\n",index,(unsigned long long)*value);return true;
}
static bool wrmsr(void *context,uint32_t index,uint64_t value) {
    if(!firmware_memory_wrmsr(context,index,value)) {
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
    if(!QueryPerformanceCounter(&now) || (uint64_t)now.QuadPart<clock_start)return false;
    uint64_t elapsed=(uint64_t)now.QuadPart-clock_start;
    *ticks=(elapsed/clock_frequency)*UINT64_C(1000000000)+
           (elapsed%clock_frequency)*UINT64_C(1000000000)/clock_frequency;
    return true;
}
static bool out(void *context,uint16_t port,unsigned width,uint32_t value) {
    (void)context;if(port!=0x80 || width!=1)return false;
    printf("POST %02x\n",value);return true;
}
int main(int argc,char **argv) {
    if(argc!=2){fprintf(stderr,"Usage: firmware-cpu BOOTBLOCK\n");return 1;}
    LARGE_INTEGER frequency,start;
    if(!QueryPerformanceFrequency(&frequency) || frequency.QuadPart<=0 ||
       (uint64_t)frequency.QuadPart>UINT64_MAX/1000000000 || !QueryPerformanceCounter(&start))return 1;
    clock_frequency=(uint64_t)frequency.QuadPart;clock_start=(uint64_t)start.QuadPart;
    uint8_t *ram=calloc(1,RAM_SIZE);if(!ram)return 1;
    FILE *file=fopen(argv[1],"rb");if(!file){perror(argv[1]);free(ram);return 1;}
    size_t got=fread(ram+0x2030000,1,65536,file);int extra=fgetc(file);bool bad=ferror(file)!=0;fclose(file);
    if(got!=65536 || extra!=EOF || bad){fprintf(stderr,"Bootblock must be exactly 65536 bytes\n");free(ram);return 1;}
    struct x86_fw_cpu s;x86_fw_reset(&s,0x2030000);
    struct firmware_memory memory;
    if(!firmware_memory_init(&memory,ram,RAM_SIZE)){free(ram);return 1;}
    memory.cr0=&s.cr0;
    struct amd_pm pm;amd_pm_cold_reset(&pm);
    memory.mmio_context=&pm;memory.mmio_read=read_pm;memory.mmio_write=amd_pm_write;
    struct x86_fw_bus bus={.context=&memory,.read=read_memory,.out=out,.tsc=timestamp,
        .write=write_memory,.cpuid=cpuid,.rdmsr=rdmsr,.wrmsr=wrmsr,.cache=firmware_memory_cache};
    puts("Native partial firmware interpreter; PSP not executed; no Verified Boot claim");
    puts("Virtual TSC: 1000000000 ticks/second, elapsed Windows performance-counter time");
    puts("Diagnostic DRAM entry: 512 MiB backing, TOP_MEM=20000000, SYS_CFG=00100000, TOM2=0; no IORRs");
    puts("Diagnostic PM1 cold S0 entry: control=0000 status=0000; sleep handler absent");
    for(unsigned step=0;step<100000;step++) {
        enum x86_fw_result result=x86_fw_step(&s,&bus);
        if(result!=X86_FW_OK) {
            uint8_t bytes[3]={0};
            uint64_t physical=(uint64_t)s.seg[X86_CS].base+s.ip;
            bool readable=physical<=UINT32_MAX && firmware_memory_read(&memory,(uint32_t)physical,bytes,3);
            printf("Stopped result=%u after %u steps IP=%08x bytes=%s%02x%02x%02x\n",
                result,step,s.ip,readable?"":"unreadable:",bytes[0],bytes[1],bytes[2]);
            printf("CS=%04x base=%08x limit=%08x db=%u CR0=%08x GDTR=%08x:%04x\n",
                s.seg[X86_CS].selector,s.seg[X86_CS].base,s.seg[X86_CS].limit,s.seg[X86_CS].db,
                s.cr0,s.gdt_base,s.gdt_limit);
            free(ram);return 2;
        }
    }
    fprintf(stderr,"Instruction budget exhausted\n");free(ram);return 3;
}

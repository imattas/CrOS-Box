/* Bounded original Link reset diagnostic using the existing software CPU.
 * No WHP fallback, invented CPU identity, or chipset responses. Caller pins AP. */
#include "x86_firmware.h"
#include "link_boot_scratch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct fixture {uint8_t *rom;struct link_boot_scratch scratch;unsigned reads,posts;};
static bool read_rom(void *context,uint32_t address,void *out,size_t size){
    struct fixture *f=context;
    if(!size || address<0xff800000u || size>UINT64_C(0x100000000)-address)return false;
    memcpy(out,f->rom+(address-0xff800000u),size);f->reads++;return true;
}
static bool output(void *context,uint16_t port,unsigned width,uint32_t value){
    struct fixture *f=context;
    printf("OUT port=%04x width=%u value=%08x\n",port,width,value);
    if(port==0x80 && width==1){f->posts++;printf("POST=%02x\n",value);return true;}
    return link_boot_scratch_io(&f->scratch,port,width,true,&value);
}
static bool input(void *context,uint16_t port,unsigned width,uint32_t *value){
    struct fixture *f=context;printf("IN port=%04x width=%u\n",port,width);
    return link_boot_scratch_io(&f->scratch,port,width,false,value);
}
int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);if(argc!=2)return 2;
    struct fixture f={0};f.rom=malloc(0x800000);if(!f.rom)return 1;
    FILE *file=fopen(argv[1],"rb");if(!file){free(f.rom);return 1;}
    size_t count=fread(f.rom,1,0x800000,file);int extra=fgetc(file);bool bad=ferror(file)!=0;fclose(file);
    if(count!=0x800000 || extra!=EOF || bad){free(f.rom);return 1;}
    struct x86_fw_cpu cpu;x86_fw_reset(&cpu,0xffff0000);
    struct x86_fw_bus bus={.context=&f,.read=read_rom,.out=output,.in=input};
    puts("Original Link software CPU fixture; no board CPUID/MSR/clock model");
    int result=1;
    for(unsigned step=0;step<256;step++){
        struct x86_fw_cpu before=cpu;
        uint64_t physical=(uint64_t)cpu.seg[X86_CS].base+cpu.ip;
        printf("step=%u CS=%04x base=%08x IP=%08x CR0=%08x CR3=%08x\n",step,cpu.seg[X86_CS].selector,cpu.seg[X86_CS].base,cpu.ip,cpu.cr0,cpu.cr3);
        enum x86_fw_result r=x86_fw_step(&cpu,&bus);
        if(r!=X86_FW_OK){
            printf("Stopped result=%u physical=%llx reads=%u posts=%u CPU_unchanged=%u\n",r,(unsigned long long)physical,f.reads,f.posts,memcmp(&cpu,&before,sizeof cpu)==0);
            printf("ECX=%08x XMM0=%08x:%08x:%08x:%08x\n",cpu.r[1],cpu.xmm[0][3],cpu.xmm[0][2],cpu.xmm[0][1],cpu.xmm[0][0]);
            if(memcmp(&cpu,&before,sizeof cpu)){free(f.rom);return 1;}
            result=3;break;
        }
    }
    free(f.rom);return result;
}

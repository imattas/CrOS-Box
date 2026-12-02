/* Isolated original Link finalizer prefix; not SMM entry or complete firmware.
 * Wrapper pins and extracts original bytes. Only GGC MMIO is served; no
 * response is synthesized for the following unsupported DPR access. */
#include "x86_firmware.h"
#include "intel_ggc.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct context {
    uint8_t stage[260232];
    struct intel_ggc ggc;
    unsigned reads,writes,rejected;
};
static bool read_memory(void *opaque,uint32_t address,void *bytes,size_t size){
    struct context *c=opaque;
    if(address>=0x100000 && address-0x100000<sizeof c->stage &&
       size<=sizeof c->stage-(address-0x100000)){
        memcpy(bytes,c->stage+(address-0x100000),size);return true;
    }
    if(address==0xf0000050 && size==2){
        uint32_t value=0;
        if(!intel_ggc_config(&c->ggc,0x50,2,false,false,&value))return false;
        assert(value==(c->reads?0x29u:0x28u));
        uint8_t *p=bytes;p[0]=(uint8_t)value;p[1]=(uint8_t)(value>>8);
        c->reads++;printf("read GGC width=2 value=%04x\n",value);return true;
    }
    c->rejected++;printf("unsupported read address=%08x width=%zu\n",address,size);
    assert(address==0xf000005c && size==4);
    return false;
}
static bool write_memory(void *opaque,uint32_t address,const void *bytes,size_t size){
    struct context *c=opaque;
    if(address!=0xf0000050 || size!=2)return false;
    const uint8_t *p=bytes;uint32_t value=p[0]|((uint32_t)p[1]<<8);
    assert(value==0x29);
    if(!intel_ggc_config(&c->ggc,0x50,2,true,false,&value))return false;
    c->writes++;printf("write GGC width=2 value=%04x\n",value);return true;
}
int main(int argc,char **argv){
    if(argc!=2)return 2;
    struct context *c=calloc(1,sizeof *c);if(!c)return 1;
    FILE *file=fopen(argv[1],"rb");if(!file){free(c);return 1;}
    size_t n=fread(c->stage,1,sizeof c->stage,file);int extra=fgetc(file);fclose(file);
    if(n!=sizeof c->stage || extra!=EOF){free(c);return 1;}
    intel_ggc_uncore_reset(&c->ggc);
    assert(c->ggc.value==0x28);
    struct x86_fw_bus bus={.context=c,.read=read_memory,.write=write_memory};
    for(unsigned run=0;run<2;run++){
        struct x86_fw_cpu cpu;x86_fw_reset(&cpu,0);
        for(unsigned i=0;i<6;i++)cpu.seg[i]=(struct x86_fw_segment){0,UINT32_MAX,i==X86_CS?8:16,true};
        cpu.ip=0x13a97c;cpu.cr0=0x11;
        const uint32_t next[]={0x13a982,0x13a985,0x13a98b};
        for(unsigned step=0;step<3;step++){
            assert(x86_fw_step(&cpu,&bus)==X86_FW_OK && cpu.ip==next[step]);
        }
        assert(c->ggc.value==0x29 && c->reads==run+1 && c->writes==run+1);
        struct x86_fw_cpu stopped=cpu;
        /* Rejection is repeatable and does not skip the unsupported read. */
        for(unsigned attempt=0;attempt<2;attempt++){
            assert(x86_fw_step(&cpu,&bus)==X86_FW_MEMORY);
            assert(!memcmp(&cpu,&stopped,sizeof cpu) && c->ggc.value==0x29);
        }
        assert(c->rejected==2*(run+1) && c->reads==run+1 && c->writes==run+1);
    }
    puts("Original GGC lock executed twice; unsupported DPR read preserved CPU and GGC");
    free(c);return 0;
}

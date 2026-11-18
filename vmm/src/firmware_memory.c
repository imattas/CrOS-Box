#include "firmware_memory.h"
#include <string.h>

bool firmware_memory_init(struct firmware_memory *m,uint8_t *ram,size_t size) {
    if(!m || !ram || !size || size>UINT32_MAX || (size&0x7fffff))return false;
    memset(m,0,sizeof *m);m->ram=ram;m->size=size;m->top_mem=size;
    amd_mtrr_reset(&m->mtrr);
    /* Deliberate post-DRAM diagnostic entry: PSP initialization is not executed. */
    return amd_mtrr_write(&m->mtrr,AMD_SYSCFG,AMD_VAR_ENABLE);
}
bool firmware_memory_rdmsr(void *context,uint32_t index,uint64_t *value) {
    struct firmware_memory *m=context;if(!value)return false;
    if(index==0xc001001a){*value=m->top_mem;return true;}
    return amd_mtrr_read(&m->mtrr,index,value);
}
bool firmware_memory_wrmsr(void *context,uint32_t index,uint64_t value) {
    struct firmware_memory *m=context;
    if(index==0xc001001a) {
        /* AMD 56255 p.126: TOP_MEM[47:23]. This low-DRAM profile cannot
         * extend beyond its backing memory; no TOM2 or enabled IORRs. */
        if((value&~UINT64_C(0xffffff800000)) || value>m->size)return false;
        m->top_mem=value;return true;
    }
    return amd_mtrr_write(&m->mtrr,index,value);
}
static bool permitted(const struct firmware_memory *m,uint32_t address,size_t size,unsigned access) {
    if(address>m->size || size>m->size-address)return false;
    /* Check the entire access before copying: cross-range failure is atomic.
     * Instruction fetches use the same read path. MMIO remains unimplemented
     * here and must never accidentally use the RAM backing allocation. */
    for(size_t i=0;i<size;i++)
        if(!(amd_mtrr_destination(&m->mtrr,m->mtrr.def_type,m->top_mem,address+i)&access))return false;
    return true;
}
bool firmware_memory_read(void *context,uint32_t address,void *bytes,size_t size) {
    struct firmware_memory *m=context;
    if(!permitted(m,address,size,AMD_DRAM_READ))return false;
    memcpy(bytes,m->ram+address,size);return true;
}
bool firmware_memory_write(void *context,uint32_t address,const void *bytes,size_t size) {
    struct firmware_memory *m=context;
    if(!permitted(m,address,size,AMD_DRAM_WRITE))return false;
    memcpy(m->ram+address,bytes,size);return true;
}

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
         * extend beyond its backing memory; no enabled IORRs. */
        if((value&~UINT64_C(0xffffff800000)) || value>m->size)return false;
        m->top_mem=value;return true;
    }
    /* This runner has no upper backing memory. An enabled empty TOM2 window
     * is valid, but a nonempty upper-DRAM window is not implemented here. */
    if(index==0xc001001d && value>UINT64_C(0x100000000))return false;
    return amd_mtrr_write(&m->mtrr,index,value);
}
static bool permitted(const struct firmware_memory *m,uint32_t address,size_t size,unsigned access) {
    if(address>m->size || size>m->size-address)return false;
    /* Check the entire access before copying: cross-range failure is atomic.
     * Instruction fetches use the same read path. MMIO uses a separate optional
     * bus and must never accidentally use the RAM backing allocation. */
    for(size_t i=0;i<size;i++)
        if(!(amd_mtrr_destination(&m->mtrr,m->mtrr.def_type,m->top_mem,address+i)&access))return false;
    return true;
}
static bool dirty_writable(const struct firmware_memory *m) {
    for(unsigned set=0;set<64;set++)for(unsigned way=0;way<8;way++) {
        const struct firmware_cache_line *line=&m->cache[set][way];
        if(line->valid && line->dirty && !permitted(m,line->base,64,AMD_DRAM_WRITE))return false;
    }
    return true;
}
static void writeback(struct firmware_memory *m,struct firmware_cache_line *line) {
    if(line->valid && line->dirty)memcpy(m->ram+line->base,line->bytes,64);
    line->dirty=false;
}
bool firmware_memory_cache(void *context,bool write_back) {
    struct firmware_memory *m=context;
    if(write_back && !dirty_writable(m))return false;
    for(unsigned set=0;set<64;set++)for(unsigned way=0;way<8;way++) {
        struct firmware_cache_line *line=&m->cache[set][way];
        if(write_back)writeback(m,line);
        line->valid=false;line->dirty=false;
    }
    return true;
}
static bool memory_type(const struct firmware_memory *m,uint32_t address,unsigned *type) {
    if(m->cr0 && (*m->cr0&0x80000000u))return false; /* No paging/PAT combination yet. */
    if(!m->cr0 || (*m->cr0&0x40000000u)){*type=0;return true;}
    return amd_mtrr_type(&m->mtrr,address,type) && (*type==0 || *type==6);
}
static struct firmware_cache_line *cached(struct firmware_memory *m,uint32_t address) {
    unsigned set=(address>>6)&63;uint32_t base=address&~63u;
    for(unsigned way=0;way<8;way++)
        if(m->cache[set][way].valid && m->cache[set][way].base==base)return &m->cache[set][way];
    return NULL;
}
static struct firmware_cache_line *fill(struct firmware_memory *m,uint32_t address) {
    unsigned set=(address>>6)&63,way=m->victim[set];
    for(unsigned n=0;n<8;n++)if(!m->cache[set][n].valid){way=n;break;}
    struct firmware_cache_line *line=&m->cache[set][way];writeback(m,line);
    line->base=address&~63u;memcpy(line->bytes,m->ram+line->base,64);line->valid=true;
    m->victim[set]=(way+1)%8;return line;
}
static bool prepare(const struct firmware_memory *m,uint32_t address,size_t size,unsigned access) {
    if(!permitted(m,address,size,access) || !dirty_writable(m))return false;
    for(size_t i=0;i<size;i++) {
        unsigned type;uint32_t a=address+(uint32_t)i;
        if(!memory_type(m,a,&type))return false;
        /* Prevalidate full line fills and evictions before changing any state. */
        if(type==6 && !permitted(m,a&~63u,64,AMD_DRAM_READ))return false;
    }
    return true;
}
bool firmware_memory_readable(const struct firmware_memory *m,uint32_t address,size_t size) {
    return prepare(m,address,size,AMD_DRAM_READ);
}
static uint8_t *access_byte(struct firmware_memory *m,uint32_t address,bool writing) {
    unsigned type=0;memory_type(m,address,&type); /* Already validated by prepare. */
    struct firmware_cache_line *line=cached(m,address);
    if(type==0) {
        /* CR0.CD: a hit writes back, invalidates, then accesses main memory.
         * UC transitions use the same conservative coherent handling. */
        if(line){writeback(m,line);line->valid=false;}
        return m->ram+address;
    }
    if(!line)line=fill(m,address);
    if(writing)line->dirty=true;
    return line->bytes+(address&63);
}
static bool mmio_transfer(struct firmware_memory *m,uint32_t address,size_t size,unsigned access) {
    if(!size || size-1>UINT32_MAX-address || !dirty_writable(m))return false;
    for(size_t i=0;i<size;i++) {
        uint32_t a=address+(uint32_t)i;unsigned type;
        unsigned destination=amd_mtrr_destination(&m->mtrr,m->mtrr.def_type,m->top_mem,a);
        if((destination&(access|AMD_ROUTE_OUTSIDE)) || !memory_type(m,a,&type) || type!=0 || cached(m,a))
            return false;
    }
    return true;
}
bool firmware_memory_read(void *context,uint32_t address,void *bytes,size_t size) {
    struct firmware_memory *m=context;
    if(m->rom_read && m->rom_enabled && m->rom_enabled(m->mmio_context) && address>=UINT32_C(0xff000000)) {
        if(!bytes || !size || size-1>UINT32_MAX-address || !dirty_writable(m) ||
           (m->cr0 && (*m->cr0&0x80000000u)))return false;
        for(size_t i=0;i<size;i++) {
            uint32_t a=address+(uint32_t)i;unsigned type=0;
            if(amd_mtrr_destination(&m->mtrr,m->mtrr.def_type,m->top_mem,a)&(AMD_DRAM_READ|AMD_ROUTE_OUTSIDE))return false;
            if(m->cr0 && !(*m->cr0&0x40000000u) &&
               (!amd_mtrr_type(&m->mtrr,a,&type) || (type!=0 && type!=5)))return false;
            if(cached(m,a))return false;
        }
        return m->rom_read(m->mmio_context,address,bytes,size);
    }
    if(m->mmio_read && mmio_transfer(m,address,size,AMD_DRAM_READ))
        return m->mmio_read(m->mmio_context,address,bytes,size);
    if(!prepare(m,address,size,AMD_DRAM_READ))return false;
    for(size_t i=0;i<size;i++)((uint8_t *)bytes)[i]=*access_byte(m,address+(uint32_t)i,false);
    return true;
}
bool firmware_memory_write(void *context,uint32_t address,const void *bytes,size_t size) {
    struct firmware_memory *m=context;
    if(m->mmio_write && mmio_transfer(m,address,size,AMD_DRAM_WRITE))
        return m->mmio_write(m->mmio_context,address,bytes,size);
    if(!prepare(m,address,size,AMD_DRAM_WRITE))return false;
    for(size_t i=0;i<size;i++)*access_byte(m,address+(uint32_t)i,true)=((const uint8_t *)bytes)[i];
    return true;
}

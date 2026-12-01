#include "amd_gpu_mmhub.h"
/* MMHUB1.0 has 18 contiguous request banks and 18 acknowledgment banks. */
static int engine_of(uint32_t a,uint32_t base) {
    if(a<base || a-base>=18*4 || ((a-base)&3))return -1;
    return (int)((a-base)/4);
}
bool amd_gpu_mmhub_poll(void *ctx,uint32_t a,uint32_t mask,uint32_t *v) {
    struct amd_gpu_mmhub *h=ctx;
    if(!h || !v)return false;
    /* Only VMID0 completion is known. Never manufacture the semaphore bit
     * or completion state for unsupported contexts. */
    int engine=engine_of(a,0x69bd4);
    if(engine>=0) {
        if(mask!=1 || !(h->invalidate_ack_known&(1u<<engine)))return false;
        *v=1;return true;
    }
    uint32_t value;
    if(!amd_gpu_mmhub_read(h,a,&value))return false;
    *v=value&mask;return true;
}
/* f1167629f209: MMHUB segment0 0x1a000 dwords, mmhub_1_0_offset.h.
 * Base registers contain a PDE, while start/end contain logical page numbers. */
static const uint32_t addresses[]={0x69b00,0x69cac,0x69cb0,0x69d2c,0x69d30,0x69dac,0x69db0};
static const uint32_t masks[]={1,0xfffff007,0xffff,0xffffffff,0xf,0xffffffff,0xf};
static int index_of(uint32_t a) {
    for(unsigned i=0;i<7;i++)if(addresses[i]==a)return (int)i;
    return -1;
}
bool amd_gpu_mmhub_init(struct amd_gpu_mmhub *h,void *ctx,bool (*read)(void *,uint64_t,bool,bool,uint8_t[8])) {
    if(!h || !read)return false;
    *h=(struct amd_gpu_mmhub){0};h->context=ctx;h->read_table=read;return true;
}
bool amd_gpu_mmhub_read(void *ctx,uint32_t a,uint32_t *v) {
    struct amd_gpu_mmhub *h=ctx;int i=index_of(a);
    if(!h || !h->read_table || !v || i<0 || !(h->known&(1u<<i)))return false;
    *v=h->registers[i];return true;
}
bool amd_gpu_mmhub_write(void *ctx,uint32_t a,uint32_t v) {
    struct amd_gpu_mmhub *h=ctx;int i=index_of(a);
    /* ENG0..17, VMID0, flush type 0, invalidate all L1/L2 PTE/PDE levels.
     * Source: gmc_v9_0_get_invalidate_req and MMHUB1.0 field definitions. */
    int engine=engine_of(a,0x69b8c);
    if(h && h->read_table && engine>=0) {
        if(v!=0x7c0001 || !h->invalidate || !h->invalidate(h->invalidate_context))return false;
        h->invalidate_ack_known|=1u<<engine;return true;
    }
    if(!h || !h->read_table || i<0 || (v&~masks[i]))return false;
    h->registers[i]=v;h->known|=1u<<i;return true;
}
static bool read_root(void *ctx,uint64_t a,uint8_t out[8]) {
    const struct amd_gpu_mmhub *h=ctx;
    return h->read_table(h->context,a,(h->registers[1]&2)!=0,(h->registers[1]&4)!=0,out);
}
enum amd_gpu_gart_status amd_gpu_mmhub_translate(const struct amd_gpu_mmhub *h,
    uint64_t a,size_t n,unsigned access,struct amd_gpu_gart_translation *out) {
    if(!h || !out || !h->read_table || h->known!=0x7f || !(h->registers[0]&1))return AMD_GART_CONFIG;
    if(!(h->registers[1]&1))return AMD_GART_INVALID;
    uint64_t start=h->registers[3]|((uint64_t)h->registers[4]<<32);
    uint64_t end=h->registers[5]|((uint64_t)h->registers[6]<<32);
    if(end<start)return AMD_GART_CONFIG;
    struct amd_gpu_gart g={start<<12,((end-start)+1)<<12,
        (h->registers[1]&0xfffff000u)|((uint64_t)h->registers[2]<<32),
        (void *)h,read_root};
    return amd_gpu_gart_translate(&g,a,n,access,out);
}

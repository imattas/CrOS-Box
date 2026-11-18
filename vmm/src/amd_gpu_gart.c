#include "amd_gpu_gart.h"
/* f1167629f209: amdgpu_gmc_set_pte_pde, amdgpu_vm.h and
 * gmc_v9_0_gart_init. See docs/graphics-discovery.md for supported scope. */
#define PAGE UINT64_C(4096)
#define LIMIT (UINT64_C(1)<<48)
#define ADDRESS UINT64_C(0x0000fffffffff000)
#define MTYPE (UINT64_C(3)<<57)
enum amd_gpu_gart_status amd_gpu_gart_translate(const struct amd_gpu_gart *g,
    uint64_t address,size_t bytes,unsigned access,struct amd_gpu_gart_translation *out) {
    if(!g || !out || !g->read_table || !access || (access&~7u) ||
       !g->bytes || (g->start&(PAGE-1)) || (g->bytes&(PAGE-1)) ||
       (g->table&(PAGE-1)) || g->start>=LIMIT || g->table>=LIMIT ||
       g->bytes>LIMIT-g->start || g->bytes/PAGE>(LIMIT-g->table)/8)
        return AMD_GART_CONFIG;
    if(!bytes || address<g->start || address-g->start>=g->bytes)
        return AMD_GART_RANGE;
    uint64_t offset=address-g->start,within=offset&(PAGE-1);
    if(bytes>PAGE-within)return AMD_GART_RANGE;
    uint8_t raw[8];
    if(!g->read_table(g->context,g->table+(offset/PAGE)*8,raw))
        return AMD_GART_TABLE_READ;
    uint64_t pte=0;
    for(unsigned i=0;i<8;i++)pte|=(uint64_t)raw[i]<<(8*i);
    /* Reject encryption, fragments, PRT, translate-further and unknown bits.
     * Failure categories here are host diagnostics, not GPU fault registers. */
    if(pte&~(ADDRESS|MTYPE|UINT64_C(0x77)))return AMD_GART_UNSUPPORTED;
    if(!(pte&1))return AMD_GART_INVALID;
    if(((access&AMD_GART_READ) && !(pte&0x20)) ||
       ((access&AMD_GART_WRITE) && !(pte&0x40)) ||
       ((access&AMD_GART_EXEC) && !(pte&0x10)))return AMD_GART_PERMISSION;
    struct amd_gpu_gart_translation result={0};
    result.physical=(pte&ADDRESS)|within;
    result.contiguous=(size_t)(PAGE-within);
    result.system=(pte&2)!=0;result.snooped=(pte&4)!=0;
    result.memory_type=(uint8_t)((pte&MTYPE)>>57);
    *out=result;return AMD_GART_OK;
}

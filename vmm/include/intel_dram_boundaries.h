#ifndef CROS_BOX_INTEL_DRAM_BOUNDARIES_H
#define CROS_BOX_INTEL_DRAM_BOUNDARIES_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Intel 326769-004 sections 2.5.29-36, D0:F0 90-BF.
 * This is a register bank and boundary predicate, NOT a complete DRAM router.
 * PAM/SMRAM, stolen memory, ME, PCIEXBAR, reclaim translation and backing-store
 * checks must still be applied by the platform before any memory access.
 * No VM reset, AHCI reset or S3 event implicitly resets this bank. */
struct intel_dram_boundaries {uint64_t value[8];};
static inline void intel_dram_uncore_reset(struct intel_dram_boundaries *m){
    *m=(struct intel_dram_boundaries){{UINT64_C(0xffff00000),0,
        UINT64_C(0x7ffff00000),0,0,0x100000,0,0x100000}};
}
/* TXT locking is supplied by its owner, not synthesized here. Writes to the
 * five explicitly TXT-locked registers complete without changing them.
 * TXT behavior of BDSM/BGSM/TSEGMB is not established here: writes reject
 * while TXT locking is asserted rather than inventing their semantics. */
static inline bool intel_dram_config(struct intel_dram_boundaries *m,unsigned offset,
    unsigned width,bool write,bool txt_locked,uint32_t *value){
    if(!m || !value || (width!=1 && width!=2 && width!=4) || offset%width ||
       offset<0x90 || offset>=0xc0)return false;
    unsigned index,base,bytes;
    if(offset<0xb0){index=(offset-0x90)/8;base=0x90+index*8;bytes=8;}
    else {index=4+(offset-0xb0)/4;base=0xb0+(index-4)*4;bytes=4;}
    unsigned lane=offset-base;
    if(width>bytes-lane)return false;
    if(write && txt_locked && index>=4 && index<=6)return false;
    uint64_t lanes=(UINT64_C(1)<<(width*8))-1;
    if(write && ((uint64_t)*value&~lanes))return false;
    uint64_t address_mask=index<2?UINT64_C(0xffff00000):
        index<4?UINT64_C(0x7ffff00000):UINT64_C(0xfff00000);
    if(write){
        if(!txt_locked && !(m->value[index]&1)){
            uint64_t mask=lanes<<(lane*8);
            uint64_t next=(m->value[index]&~mask)|((uint64_t)*value<<(lane*8));
            m->value[index]=next&(address_mask|1);
        }
    }else *value=(uint32_t)((m->value[index]>>(lane*8))&lanes);
    return true;
}
/* Necessary range test only. A true result does NOT authorize RAM access or
 * imply physical backing. In particular this does not exempt reserved memory. */
static inline bool intel_dram_boundary_contains(const struct intel_dram_boundaries *m,
    uint64_t address,size_t length){
    if(!m || !length || length-1>UINT64_MAX-address)return false;
    uint64_t limit;
    if(address<UINT64_C(0x100000000))limit=m->value[7]&UINT64_C(0xfff00000);
    else limit=m->value[3]&UINT64_C(0x7ffff00000);
    return address<limit && length<=limit-address;
}
#endif

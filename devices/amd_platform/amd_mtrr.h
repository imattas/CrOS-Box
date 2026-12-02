#ifndef CROS_BOX_AMD_MTRR_H
#define CROS_BOX_AMD_MTRR_H
#include <stdbool.h>
#include <stdint.h>

#define AMD_SYSCFG UINT32_C(0xc0010010)
#define AMD_FIXED_ENABLE (UINT64_C(1)<<18)
#define AMD_FIXED_MODIFY (UINT64_C(1)<<19)
#define AMD_VAR_ENABLE (UINT64_C(1)<<20)
#define AMD_TOM2_ENABLE (UINT64_C(1)<<21)
#define AMD_TOM2_FORCE_WB (UINT64_C(1)<<22)
#define AMD_DRAM_READ 0x10u
#define AMD_DRAM_WRITE 0x08u
#define AMD_ROUTE_OUTSIDE 0x100u
#define AMD_FIXED_BANKS 11u

/* Fixed-range extension and TOP_MEM/TOM2 decoder; IORRs remain unimplemented.
 * Other SYSCFG features are rejected until their semantics are implemented.
 * Reset chooses zero for architecturally unspecified fixed/variable contents.
 * TOM2's unspecified reset value is zero (no upper DRAM window). */
struct amd_mtrr { uint64_t syscfg, fixed[AMD_FIXED_BANKS], variable[16], def_type,tom2; };
void amd_mtrr_reset(struct amd_mtrr *);
bool amd_mtrr_bank(unsigned, uint32_t *, unsigned *, unsigned *);
bool amd_mtrr_read(const struct amd_mtrr *, uint32_t, uint64_t *);
bool amd_mtrr_write(struct amd_mtrr *, uint32_t, uint64_t);
/* MTRR-selected type only, before CR0/PAT/paging. False for undefined overlap
 * or an address outside this 48-bit target; output remains unchanged. */
bool amd_mtrr_type(const struct amd_mtrr *,uint64_t,unsigned *);
/* Decodes only the fixed-range DRAM attributes. The caller must separately
 * resolve MTRR enable/precedence, variable ranges and the platform MMIO map. */
unsigned amd_mtrr_route(const struct amd_mtrr *, unsigned);
/* Destination decoder with disabled IORRs. No backing-memory allocation implied. */
unsigned amd_mtrr_destination(const struct amd_mtrr *,uint64_t,uint64_t,uint64_t);
#endif

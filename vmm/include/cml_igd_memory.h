#ifndef CROS_CML_IGD_MEMORY_H
#define CROS_CML_IGD_MEMORY_H
#include <stdbool.h>
#include <stdint.h>
/* Explicit configured snapshot, not reset defaults or firmware execution.
 * Inputs are address bases (not raw lock-bearing boundary registers).
 * Only evidenced 32/64 MiB DSM and 2/4/8 MiB GSM profiles are accepted.
 * Owner must actually reserve these intervals in firmware/E820, exclude
 * conflicting devices/TSEG, enforce DMA policy and establish GPU readiness. */
struct cml_igd_memory {
    uint16_t ggc;
    uint32_t tolud,bdsm,bgsm;
    uint64_t ram_bytes;
};
bool cml_igd_memory_configure(struct cml_igd_memory *,uint16_t ggc,
                             uint32_t tolud,uint32_t bdsm,uint32_t bgsm,
                             uint64_t installed_ram_bytes);
/* Host D0:F0 reads: GGC 0x50, BDSM 0xb0, BGSM 0xb4, TOLUD 0xbc.
 * GPU D2:F0 reads: GGC 0x50, BDSM 0x5c. Only contained byte/word/dword
 * accesses to these known fields. Boundary lock bits are not fabricated:
 * exposed snapshot addresses have unlocked (zero) flags. No guest writes. */
bool cml_igd_memory_read(const struct cml_igd_memory *,bool gpu,
                        unsigned offset,unsigned width,uint32_t *);
#endif

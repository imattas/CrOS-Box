#ifndef CROS_BOX_AMD_MMCONF_H
#define CROS_BOX_AMD_MMCONF_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define AMD_MMIO_CONF_BASE UINT32_C(0xc0010058)
/* OSRR 56255 rev 3.03: MSR fields and PCI configuration address translation.
 * The platform enforces UC and address-map conflicts. Missing device callbacks
 * reject, not an invented absent-function/all-ones response. */
struct amd_mmconf {
    uint64_t value;
    void *context;
    /* Little-endian configuration values. A rejected write has no side effects.
     * A rejected read must not change device state; output is staged locally. */
    bool (*read)(void *,unsigned,unsigned,unsigned,unsigned,unsigned,uint32_t *);
    bool (*write)(void *,unsigned,unsigned,unsigned,unsigned,unsigned,uint32_t);
};
/* Diagnostic constructor: unspecified base chosen as zero, mapping disabled. */
void amd_mmconf_init(struct amd_mmconf *);
/* Partial supported profile: reserved fields/encodings and enabled windows not
 * aligned to their size reject atomically. This is not delivered guest #GP. */
bool amd_mmconf_configure(struct amd_mmconf *,uint64_t);
bool amd_mmconf_window(const struct amd_mmconf *,uint64_t *,uint64_t *);
bool amd_mmconf_contains(const struct amd_mmconf *,uint64_t);
bool amd_mmconf_read(struct amd_mmconf *,uint64_t,void *,size_t);
bool amd_mmconf_write(struct amd_mmconf *,uint64_t,const void *,size_t);
#endif

#ifndef CROS_BOX_FIRMWARE_MEMORY_H
#define CROS_BOX_FIRMWARE_MEMORY_H
#include "amd_mtrr.h"
#include <stddef.h>
/* Single CPU, low DRAM, optional immutable board ROM, empty TOM2, no IORRs.
 * No MMIO fallback to RAM. */
struct firmware_cache_line { uint32_t base; bool valid,dirty; uint8_t bytes[64]; };
struct firmware_memory {
    struct amd_mtrr mtrr; uint8_t *ram; size_t size; uint64_t top_mem;
    const uint32_t *cr0; /* NULL retains cache-disabled diagnostic operation. */
    /* Optional platform bus. Rejection must preserve device state and read output.
     * Receives only complete, uncached, direction-specific MMIO transfers. */
    void *mmio_context;
    bool (*mmio_read)(void *,uint32_t,void *,size_t);
    bool (*mmio_write)(void *,uint32_t,const void *,size_t);
    /* Immutable board ROM at FF000000..FFFFFFFF, UC/WP read-only path.
     * No ROM cache allocation or device-side writes are represented. */
    bool (*rom_read)(void *,uint32_t,void *,size_t);
    bool (*rom_enabled)(void *);
    struct firmware_cache_line cache[64][8];
    unsigned victim[64]; /* Deterministic round-robin; not physical replacement timing. */
};
/* Diagnostic post-DRAM entry state, not PSP execution or hardware reset. */
bool firmware_memory_init(struct firmware_memory *,uint8_t *,size_t);
bool firmware_memory_read(void *,uint32_t,void *,size_t);
/* Side-effect-free RAM read validation, including cache fill/writeback rules.
 * Does not probe MMIO devices. A later state change invalidates the result. */
bool firmware_memory_readable(const struct firmware_memory *,uint32_t,size_t);
bool firmware_memory_write(void *,uint32_t,const void *,size_t);
bool firmware_memory_rdmsr(void *,uint32_t,uint64_t *);
bool firmware_memory_wrmsr(void *,uint32_t,uint64_t);
bool firmware_memory_cache(void *,bool writeback);
#endif

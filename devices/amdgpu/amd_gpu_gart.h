#ifndef AMD_GPU_GART_H
#define AMD_GPU_GART_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum amd_gpu_gart_status {
    AMD_GART_OK, AMD_GART_CONFIG, AMD_GART_RANGE, AMD_GART_TABLE_READ,
    AMD_GART_UNSUPPORTED, AMD_GART_INVALID, AMD_GART_PERMISSION
};
enum amd_gpu_gart_access { AMD_GART_READ=1, AMD_GART_WRITE=2, AMD_GART_EXEC=4 };
struct amd_gpu_gart {
    uint64_t start, bytes, table;
    void *context;
    /* Read eight little-endian bytes at a GPU physical table address. */
    bool (*read_table)(void *, uint64_t, uint8_t[8]);
};
struct amd_gpu_gart_translation {
    uint64_t physical;
    size_t contiguous;
    bool system, snooped;
    uint8_t memory_type;
};
/* Depth-zero GFX9 table only; no TLB, MMIO programming or data transfer.
 * Attributes are returned to the memory executor, not silently implemented.
 * Output is unchanged on failure. Requests may not cross a 4 KiB page. */
enum amd_gpu_gart_status amd_gpu_gart_translate(const struct amd_gpu_gart *,
    uint64_t address, size_t bytes, unsigned access,
    struct amd_gpu_gart_translation *);
#endif

#ifndef CROS_BOX_AMD_STONEY_FIRMWARE_H
#define CROS_BOX_AMD_STONEY_FIRMWARE_H

#include <stdbool.h>
#include <stddef.h>

struct amd_stoney_firmware_record {
    const char *name;
    size_t size;
    const char *sha256;
};

/* Inventory/validation only; this does not execute firmware. */
const struct amd_stoney_firmware_record *amd_stoney_firmware_records(size_t *count);
const struct amd_stoney_firmware_record *amd_stoney_firmware_find(const char *name);
bool amd_stoney_firmware_size_allowed(const char *name, size_t size);
bool amd_stoney_firmware_sha256_allowed(const char *name, const char *sha256);

#endif

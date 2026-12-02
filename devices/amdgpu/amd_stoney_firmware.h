#ifndef CROS_BOX_AMD_STONEY_FIRMWARE_H
#define CROS_BOX_AMD_STONEY_FIRMWARE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct amd_stoney_firmware_record {
    const char *name;
    size_t size;
    const char *sha256;
    bool embedded_in_kern_a;
};

struct amd_stoney_firmware_metadata {
    uint32_t image_size;
    uint32_t header_size;
    uint32_t ucode_version;
    uint16_t header_version_major;
    uint16_t header_version_minor;
    uint32_t ucode_size;
    uint32_t ucode_offset;
};

enum amd_stoney_firmware_load_type {
    AMD_STONEY_FIRMWARE_LOAD_SMU = 1
};

/* Inventory/validation only; this does not execute firmware. */
const struct amd_stoney_firmware_record *amd_stoney_firmware_records(size_t *count);
const struct amd_stoney_firmware_record *amd_stoney_firmware_find(const char *name);
enum amd_stoney_firmware_load_type amd_stoney_firmware_load_type(void);
bool amd_stoney_firmware_size_allowed(const char *name, size_t size);
bool amd_stoney_firmware_sha256_allowed(const char *name, const char *sha256);
/* Hash supplied bytes and require the pinned size and SHA-256 identity. */
bool amd_stoney_firmware_payload_allowed(const char *, const uint8_t *, size_t);
bool amd_stoney_firmware_metadata_read(const char *, const uint8_t *, size_t,
    struct amd_stoney_firmware_metadata *);
typedef bool (*amd_stoney_firmware_write)(void *, uint64_t, const void *, size_t);
/* Bounded payload staging only; this does not execute microcode. */
bool amd_stoney_firmware_stage(const char *, const uint8_t *, size_t, uint64_t,
    void *, amd_stoney_firmware_write);
/* Stage only the validated ucode_array payload selected by the common header. */
bool amd_stoney_firmware_stage_ucode(const char *, const uint8_t *, size_t,
    uint64_t, void *, amd_stoney_firmware_write);
/* Apply the pinned Stoney load policy to the validated image. */
bool amd_stoney_firmware_stage_for_load_type(const char *, const uint8_t *,
    size_t, uint64_t, void *, amd_stoney_firmware_write);

#endif

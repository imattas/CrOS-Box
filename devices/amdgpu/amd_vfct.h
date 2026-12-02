#ifndef CROS_BOX_AMD_VFCT_H
#define CROS_BOX_AMD_VFCT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct amd_vfct_image {
    size_t offset;
    size_t length;
    uint32_t bus;
    uint32_t device;
    uint32_t function;
    uint16_t vendor_id;
    uint16_t device_id;
};

/* Find and validate an exact PCI-matched VBIOS image in an ACPI VFCT table.
 * The table and image bytes are caller-owned; no payload is synthesized. */
bool amd_vfct_find_image(const uint8_t *, size_t, uint32_t, uint32_t,
                         uint32_t, uint16_t, uint16_t,
                         struct amd_vfct_image *);

#endif

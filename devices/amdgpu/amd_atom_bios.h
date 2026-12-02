#ifndef CROS_BOX_AMD_ATOM_BIOS_H
#define CROS_BOX_AMD_ATOM_BIOS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define AMD_ATOM_DATA_TABLE_COUNT 35U
#define AMD_ATOM_COMMAND_COUNT 81U

struct amd_atom_bios {
    uint16_t header_offset;
    uint16_t master_data_offset;
    uint16_t master_command_offset;
    uint16_t data_offsets[AMD_ATOM_DATA_TABLE_COUNT];
    uint16_t command_offsets[AMD_ATOM_COMMAND_COUNT];
};

/* Validate and index a caller-owned ATOM ROM. No command is executed. */
bool amd_atom_bios_parse(const uint8_t *, size_t, struct amd_atom_bios *);

/* Read the standard PCI expansion-ROM identity without executing ATOM data.
 * This is inspection only; callers must decide whether a generic ROM is
 * appropriate for their exact board profile. */
bool amd_atom_bios_pci_identity(const uint8_t *, size_t,
                                uint16_t *vendor_id, uint16_t *device_id);

#endif

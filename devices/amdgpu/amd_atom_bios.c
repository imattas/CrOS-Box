#include "amd_atom_bios.h"
#include <string.h>

#define ATOM_HEADER_SIZE 40U
#define ATOM_MASTER_DATA_SIZE (4U + 2U * AMD_ATOM_DATA_TABLE_COUNT)
#define ATOM_MASTER_COMMAND_SIZE (4U + 2U * AMD_ATOM_COMMAND_COUNT)

static uint16_t le16(const uint8_t *p)
{ return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }

static bool range(size_t size, size_t offset, size_t length)
{ return offset <= size && length <= size - offset; }

static bool table_header(const uint8_t *rom, size_t size, uint16_t offset)
{
    uint16_t bytes;
    if (!offset) return true;
    if (!range(size, offset, 4)) return false;
    bytes = le16(rom + offset);
    return bytes >= 4 && range(size, offset, bytes);
}

bool amd_atom_bios_parse(const uint8_t *rom, size_t size,
                         struct amd_atom_bios *out)
{
    uint16_t header, data, commands;
    if (!rom || !out || size < 0x4a || rom[0] != 0x55 || rom[1] != 0xaa)
        return false;
    header = le16(rom + 0x48);
    if (!range(size, header, ATOM_HEADER_SIZE) ||
        le16(rom + header) != ATOM_HEADER_SIZE ||
        rom[header + 2] != 2 || rom[header + 3] != 2 ||
        (memcmp(rom + header + 4, "ATOM", 4) != 0 &&
         memcmp(rom + header + 4, "MOTA", 4) != 0))
        return false;
    data = le16(rom + header + 32);
    commands = le16(rom + header + 30);
    if (!range(size, data, ATOM_MASTER_DATA_SIZE) ||
        le16(rom + data) != ATOM_MASTER_DATA_SIZE ||
        !range(size, commands, ATOM_MASTER_COMMAND_SIZE) ||
        le16(rom + commands) != ATOM_MASTER_COMMAND_SIZE)
        return false;
    memset(out, 0, sizeof *out);
    out->header_offset = header;
    out->master_data_offset = data;
    out->master_command_offset = commands;
    for (unsigned i = 0; i < AMD_ATOM_DATA_TABLE_COUNT; ++i) {
        uint16_t offset = le16(rom + data + 4 + 2 * i);
        if (!table_header(rom, size, offset)) return false;
        out->data_offsets[i] = offset;
    }
    for (unsigned i = 0; i < AMD_ATOM_COMMAND_COUNT; ++i) {
        uint16_t offset = le16(rom + commands + 4 + 2 * i);
        if (!table_header(rom, size, offset)) return false;
        out->command_offsets[i] = offset;
    }
    return true;
}

bool amd_atom_bios_pci_identity(const uint8_t *rom, size_t size,
                                uint16_t *vendor_id, uint16_t *device_id)
{
    uint16_t pcir;
    if (!rom || !vendor_id || !device_id || size < 0x1a ||
        rom[0] != 0x55 || rom[1] != 0xaa)
        return false;
    pcir = le16(rom + 0x18);
    if (!range(size, pcir, 8) || memcmp(rom + pcir, "PCIR", 4) != 0)
        return false;
    *vendor_id = le16(rom + pcir + 4);
    *device_id = le16(rom + pcir + 6);
    return true;
}

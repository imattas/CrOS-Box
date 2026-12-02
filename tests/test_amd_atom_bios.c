#include "amd_atom_bios.h"
#include <assert.h>
#include <string.h>

static void put16(unsigned char *p, unsigned v)
{ p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }

int main(void)
{
    unsigned char rom[2048] = {0};
    struct amd_atom_bios bios;
    const unsigned header = 0x80, data = 0x120, commands = 0x1c0;
    memcpy(rom, "\x55\xaa", 2); put16(rom + 0x48, header);
    put16(rom + header, 40); rom[header + 2] = 2; rom[header + 3] = 2;
    memcpy(rom + header + 4, "ATOM", 4);
    put16(rom + header + 30, commands); put16(rom + header + 32, data);
    put16(rom + data, 4 + 2 * AMD_ATOM_DATA_TABLE_COUNT);
    put16(rom + commands, 4 + 2 * AMD_ATOM_COMMAND_COUNT);
    put16(rom + data + 4, 0x300); put16(rom + 0x300, 8);
    put16(rom + commands + 4 + 2 * 46, 0x320); put16(rom + 0x320, 6);
    assert(amd_atom_bios_parse(rom, sizeof rom, &bios));
    memcpy(rom + header + 4, "MOTA", 4);
    assert(amd_atom_bios_parse(rom, sizeof rom, &bios));
    memcpy(rom + header + 4, "ATOM", 4);
    put16(rom + 0x18, 0x380); memcpy(rom + 0x380, "PCIR", 4);
    put16(rom + 0x384, 0x1002); put16(rom + 0x386, 0x98e4);
    { uint16_t vendor = 0, device = 0;
      assert(amd_atom_bios_pci_identity(rom, sizeof rom, &vendor, &device));
      assert(vendor == 0x1002 && device == 0x98e4); }
    assert(bios.header_offset == header && bios.master_data_offset == data);
    assert(bios.master_command_offset == commands);
    assert(bios.data_offsets[0] == 0x300 && bios.command_offsets[46] == 0x320);
    {
        unsigned char bad[sizeof rom];
        memcpy(bad, rom, sizeof bad); bad[0] = 0;
        assert(!amd_atom_bios_parse(bad, sizeof bad, &bios));
        memcpy(bad, rom, sizeof bad); bad[header + 3] = 1;
        assert(!amd_atom_bios_parse(bad, sizeof bad, &bios));
        memcpy(bad, rom, sizeof bad); put16(bad + data, 0xffff);
        assert(!amd_atom_bios_parse(bad, sizeof bad, &bios));
        memcpy(bad, rom, sizeof bad); put16(bad + data + 4, 0x7ff);
        assert(!amd_atom_bios_parse(bad, sizeof bad, &bios));
        memcpy(bad, rom, sizeof bad); put16(bad + commands + 4 + 2 * 46, 0x7ff);
        assert(!amd_atom_bios_parse(bad, sizeof bad, &bios));
        memcpy(bad, rom, sizeof bad); memcpy(bad + 0x380, "BAD!", 4);
        { uint16_t vendor = 0, device = 0;
          assert(!amd_atom_bios_pci_identity(bad, sizeof bad, &vendor, &device)); }
    }
    assert(!amd_atom_bios_parse(NULL, sizeof rom, &bios));
    assert(!amd_atom_bios_parse(rom, sizeof rom, NULL));
    assert(!amd_atom_bios_parse(rom, 0x49, &bios));
    assert(!amd_atom_bios_pci_identity(NULL, sizeof rom, NULL, NULL));
    return 0;
}

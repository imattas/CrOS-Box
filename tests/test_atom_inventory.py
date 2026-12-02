import pathlib
import hashlib
import struct
import sys
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'tools'))
from inspect_atom_rom import parse_atom, ROMS, ROOT

def fixture():
    rom = bytearray(512)
    struct.pack_into('<H', rom, 0x48, 0x80)
    struct.pack_into('<HBB4s', rom, 0x80, 40, 2, 2, b'ATOM')
    struct.pack_into('<H', rom, 0x80 + 32, 0xc0)
    struct.pack_into('<HBB', rom, 0xc0, 74, 2, 1)
    struct.pack_into('<H', rom, 0xc0 + 4 + 4 * 2, 0x120)
    struct.pack_into('<HBB', rom, 0x120, 72, 3, 1)
    struct.pack_into('<IIIIII', rom, 0x124, 0x12345678, 30000, 120000, 0x40, 0, 0x1234)
    return rom

class AtomInventory(unittest.TestCase):
    def test_preserved_original_roms(self):
        results = []
        for name, expected in ROMS.items():
            data = (ROOT/'images'/name).read_bytes()
            self.assertEqual(hashlib.sha256(data).hexdigest(), expected)
            results.append(parse_atom(data))
            self.assertEqual((ROOT/'images'/name).read_bytes(), data)
        self.assertEqual([len(r['tables']['displayobjectinfo']['paths']) for r in results], [5, 4])
        for name in ('firmwareinfo', 'integratedsysteminfo', 'dce_info'):
            self.assertEqual(results[0]['tables'][name]['sha256'], results[1]['tables'][name]['sha256'])
        for result in results:
            self.assertEqual(len(result['commands']), 81)
            clock = result['commands']['setdceclock']
            self.assertEqual((clock['bytes'], clock['revision']), (525, [2, 1]))
            self.assertEqual(clock['sha256'],
                'f6fc1b5a4a677c3f35184595de755d121d016e94391224661ad72e10ace235cf')

    def test_named_table_and_units(self):
        result = parse_atom(bytes(fixture()))
        info = result['tables']['firmwareinfo']
        self.assertEqual(info['offset'], 0x120)
        self.assertEqual(info['revision'], [3, 1])
        self.assertEqual(info['fields']['bootup_sclk_in10khz'], 30000)
        self.assertEqual(info['fields']['bios_scratch_reg_startaddr_dword'], 0x1234)
        self.assertIsNone(result['tables']['integratedsysteminfo'])
        self.assertIsNone(result['master_commands'])
        self.assertEqual(result['commands'], {})

    def test_command_inventory_and_bounds(self):
        rom = fixture() + bytearray(512)
        struct.pack_into('<H', rom, 0x80+30, 0x200)
        struct.pack_into('<HBB', rom, 0x200, 166, 2, 1)
        struct.pack_into('<H', rom, 0x200+4+46*2, 0x300)
        struct.pack_into('<HBB', rom, 0x300, 8, 2, 1)
        result = parse_atom(bytes(rom))
        self.assertEqual(result['commands']['setdceclock']['offset'], 0x300)
        self.assertEqual(result['commands']['setdceclock']['sha256'],
                         hashlib.sha256(rom[0x300:0x308]).hexdigest())
        self.assertIsNone(result['commands']['asic_init'])
        for offset, encoding, value in ((0x80+30, '<H', 1023),
                (0x200, '<H', 164), (0x202, '<B', 9),
                (0x200+4+46*2, '<H', 1023), (0x300, '<H', 800),
                (0x300, '<H', 5)):
            with self.subTest(offset=offset):
                bad = rom.copy(); struct.pack_into(encoding, bad, offset, value)
                with self.assertRaises(ValueError): parse_atom(bytes(bad))
        rom[0x302] = 99
        self.assertEqual(parse_atom(bytes(rom))['commands']['setdceclock']['revision'], [99, 1])

    def test_invalid_bounds_and_revisions(self):
        for offset, encoding, value in ((0x48, '<H', 510), (0x80, '<H', 3),
            (0x82, '<B', 1), (0xc0, '<H', 73), (0xc2, '<B', 3),
            (0xc0+12, '<H', 510), (0x120, '<H', 400)):
            with self.subTest(offset=offset, value=value):
                rom = fixture();struct.pack_into(encoding, rom, offset, value)
                with self.assertRaises(ValueError): parse_atom(bytes(rom))

    def test_unknown_child_revision_is_not_decoded(self):
        rom = fixture();rom[0x122] = 99
        self.assertNotIn('fields', parse_atom(bytes(rom))['tables']['firmwareinfo'])

    def test_display_paths_and_count_bounds(self):
        rom = fixture()
        struct.pack_into('<H', rom, 0xc0+4+22*2, 0x180)
        struct.pack_into('<HBBHBB', rom, 0x180, 24, 1, 4, 0x40, 1, 0)
        struct.pack_into('<7HBB', rom, 0x188, 0x3013, 0, 0x2122, 0, 0, 0, 0x40, 1, 0)
        info = parse_atom(bytes(rom))['tables']['displayobjectinfo']
        self.assertEqual(info['paths'][0]['display_objid'], 0x3013)
        self.assertEqual(info['paths'][0]['priority_id'], 1)
        rom[0x186] = 2
        with self.assertRaises(ValueError): parse_atom(bytes(rom))

if __name__ == '__main__': unittest.main()

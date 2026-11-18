import hashlib
import pathlib
import sys
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'tools'))
from resolve_gpu_rom import resolve, verify_rom
from inspect_atom_rom import ROOT, ROMS


class GpuRomSelection(unittest.TestCase):
    def test_picasso_and_raven2_use_different_roms_for_same_pci_id(self):
        picasso = resolve(0x100215d8, 0x00810f81, 0)
        raven2 = resolve(0x100215d8, 0x00820f01, None)
        self.assertEqual(picasso['rom'], 'gumboz-pci1002-15d8-c1.rom')
        self.assertEqual(raven2['rom'], 'gumboz-pci1002-15dd-c4.rom')
        self.assertEqual(picasso['physical_pci_id'], raven2['physical_pci_id'])
        self.assertIsNone(raven2['selected_board_gpu'])

    def test_hob_can_override_apparent_picasso(self):
        result = resolve(0x100215d8, 0x00810f81, 1 << 30)
        self.assertEqual(result['silicon'], 'RV2')
        self.assertEqual(result['rom'], 'gumboz-pci1002-15dd-c4.rom')
        # Mystery-silicon bit alone is not the RV2 bit used by this mapping.
        self.assertEqual(resolve(0x100215d8, 0x00810f81, 1 << 31)['silicon'], 'PCO')

    def test_unknown_evidence_is_not_assumed_zero(self):
        for args in ((0x100215d8, 0x00810f81, None),
                     (0x100215d8, 0x12345678, 0),
                     (0x100215dd, 0x00820f01, 0),
                     (0x100215d8, -1, 0),
                     (0x100215d8, 0x00820f01, 1 << 32),
                     (0x100215d8, True, 0)):
            with self.subTest(args=args), self.assertRaises(ValueError):
                resolve(*args)

    def test_original_rom_hash_and_changed_copy(self):
        for name in ROMS:
            data = (ROOT / 'images' / name).read_bytes()
            self.assertEqual(verify_rom(name, data), hashlib.sha256(data).hexdigest())
            changed = bytearray(data)
            changed[-1] ^= 1
            with self.assertRaises(ValueError):
                verify_rom(name, changed)
        with self.assertRaises(ValueError):
            verify_rom('unknown.rom', b'')


if __name__ == '__main__':
    unittest.main()

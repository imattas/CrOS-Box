"""Original EC image layout and fail-closed inventory bounds."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'vmm/tools'))
from inspect_eve_ec import inspect, parse_fmap, MEMBER


class Inventory(unittest.TestCase):
    def test_original_package(self):
        report = inspect(ROOT / 'downloads/eve-firmwareupdate')
        self.assertEqual(report['fmap']['version'], [1, 0])
        self.assertEqual(report['fmap']['base'], 0x10088000)
        self.assertEqual(report['fmap']['size'], 0x80000)
        for label, offset, size in [('EC_RO', 0x40, 0x38000), ('WP_RO', 0, 0x40000), ('EC_RW', 0x40000, 0x38000)]:
            self.assertEqual(report['fmap']['areas'][label]['offset'], offset)
            self.assertEqual(report['fmap']['areas'][label]['size'], size)
        self.assertEqual(report['versions'], dict(RO_FRID='eve_v1.1.6585-859d2ea99', RW_FWID='eve_v1.1.6659-ba2088ed3'))

    def test_corrupt_layout(self):
        with zipfile.ZipFile(ROOT / 'downloads/eve-firmwareupdate') as z:
            original = z.read(MEMBER)
        offset = original.index(b'__FMAP__')
        for position, replacement in [(offset + 9, b'\x01'), (offset + 54, b'\xff\xff'),
                                      (offset + 56, struct.pack('<I', 0x80001)),
                                      (offset + 60, struct.pack('<I', 0xffffffff)),
                                      (offset + 64, b'X' * 32)]:
            bad = bytearray(original)
            bad[position:position + len(replacement)] = replacement
            with self.subTest(position=position), self.assertRaises(ValueError):
                parse_fmap(bad, offset)
        with self.assertRaises(ValueError):
            parse_fmap(original[:offset + 55], offset)
        bad = bytearray(original)
        bad[offset + 56 + 42 + 8:offset + 56 + 42 + 40] = original[offset + 64:offset + 96]
        with self.assertRaises(ValueError):
            parse_fmap(bad, offset)

    def test_wrong_package(self):
        with tempfile.TemporaryDirectory() as directory:
            p = Path(directory) / 'wrong'
            p.write_bytes(b'not an original firmware package')
            with self.assertRaises(ValueError):
                inspect(p)


if __name__ == '__main__':
    unittest.main()

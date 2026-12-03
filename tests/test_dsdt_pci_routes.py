"""Regression for generated direct-GSI PCI routes."""
import re
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class DsdtPciRoutes(unittest.TestCase):
    def test_slot_five_inta_routes_to_gsi_5(self):
        source = (ROOT / 'include/dsdt.h').read_text()
        # AML Package: (device 5, function wildcard, INTA, direct GSI 5).
        route = bytes((0x12, 0x0b, 0x04, 0x0c, 0xff, 0xff, 0x05, 0x00,
                       0x00, 0x00, 0x0a, 0x05))
        arrays = re.findall(r'static const unsigned char (cros_box_dsdt\w*)\[\] = \{(.*?)\n\};',
                            source, re.S)
        self.assertTrue(arrays)
        for name, body in arrays:
            values = bytes(int(item, 16) for item in re.findall(r'0x([0-9a-fA-F]{2})', body))
            with self.subTest(table=name):
                self.assertIn(b'_PRT', values)
                self.assertTrue(route in values, name)

    def test_generated_header_is_current(self):
        result = subprocess.run([sys.executable, 'tools/generate_dsdt.py', '--check'],
                                cwd=ROOT, capture_output=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stderr.decode(errors='replace'))


if __name__ == '__main__':
    unittest.main()

import importlib.util
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
spec = importlib.util.spec_from_file_location('santa_vbt', ROOT / 'tools/audit_santa_vbt.py')
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)


class SantaVbtAudit(unittest.TestCase):
    def test_original_santa_vbt_and_pinned_i915_validator(self):
        report = m.run()
        self.assertEqual(report['ap_sha256'], m.AP_SHA256)
        self.assertEqual(report['vbt']['sha256'], m.VBT_SHA256)
        self.assertEqual(set(report['regions']), {'COREBOOT', 'FW_MAIN_A', 'FW_MAIN_B'})
        self.assertEqual(len({x['sha256'] for x in report['regions'].values()}), 1)
        self.assertEqual(report['vbt']['version'], 100)
        self.assertEqual(report['vbt']['decoded_bytes'], 6656)
        self.assertEqual(report['vbt']['cbfs_payload_bytes'], 1313)
        self.assertEqual(report['vbt']['compression'], 'CBFS LZMA')
        self.assertEqual(report['vbt']['checksum_mod256'], 0)
        self.assertEqual(report['original_i915_validator_cases_passed'], 7)

    def test_rejects_invalid_fmap_area_bounds(self):
        with self.assertRaisesRegex(ValueError, 'Invalid CBFS region'):
            m.extract_vbt(bytes(128), {'offset': 64, 'size': 128})
        with self.assertRaisesRegex(ValueError, 'Invalid CBFS region'):
            m.extract_vbt(bytes(128), {'offset': 1, 'size': 64})

    def test_rejects_unexpected_compressed_payload_digest(self):
        original = m.CBFS_PAYLOAD_SHA256
        try:
            m.CBFS_PAYLOAD_SHA256 = '0' * 64
            data = m.AP_PATH.read_bytes()
            from inventory_firmware_stages import find_fmap
            fmap = find_fmap(data)
            with self.assertRaisesRegex(ValueError, 'Unexpected compressed Santa VBT bytes'):
                m.extract_vbt(data, fmap['areas']['COREBOOT'])
        finally:
            m.CBFS_PAYLOAD_SHA256 = original


if __name__ == '__main__':
    unittest.main()

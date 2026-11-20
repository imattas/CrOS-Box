"""Check the actual recovery layout, not guest boot or verity verification."""
import sys
import unittest
from unittest.mock import patch
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'vmm/tools'))
from inspect_link_root import inspect
import inspect_link_root


class LinkRootBinding(unittest.TestCase):
    disk = ROOT / 'images/chromeos_10895.78.0_link_recovery_stable-channel_mp-v5.bin'

    def test_rejects_ambiguous_or_redirected_config(self):
        original = inspect(self.disk)['original_config']
        changes = [
            original + ' root=/dev/sda3',
            original.replace('payload=PARTUUID=%U/PARTNROFF=1', 'payload=/dev/sda3'),
            original.replace('hashstart=2539520', 'hashstart=1'),
            original.replace('hashstart=2539520', 'hashstart=2539520 hashstart=2539520'),
            original.replace('root=/dev/dm-0', 'root=/dev/sda3'),
        ]
        for config in changes:
            with self.subTest(config=config), patch.object(
                    inspect_link_root, 'extract_kernel', return_value=(b'kernel', config)):
                with self.assertRaises(ValueError):
                    inspect(self.disk)

    def test_bounds_success_does_not_claim_mount(self):
        validate = inspect_link_root.validated_partitions
        def enlarged_root(stream, size):
            parts = validate(stream, size)
            for part in parts:
                if part['index'] == 5:
                    part['sectors'] = 2641920
            return parts
        # Isolated bounds test, not a valid rewritten GPT or installed disk.
        with patch.object(inspect_link_root, 'validated_partitions', enlarged_root):
            result = inspect(self.disk)
        self.assertTrue(result['payload_fits'])
        self.assertTrue(result['hashstart_inside_root'])
        self.assertFalse(result['normal_root_mount_demonstrated'])

    def test_recovery_normal_kernel_cannot_use_placeholder_root_b(self):
        result = inspect(ROOT / 'images/chromeos_10895.78.0_link_recovery_stable-channel_mp-v5.bin')
        self.assertEqual(result['kernel_sha256'],
                         'c774d88b666f65c9bb4e3076069eaddea70438cfaa1aee87c57cd5e67169e105')
        self.assertEqual(result['kernel']['index'], 4)
        self.assertEqual(result['referenced_root']['index'], 5)
        self.assertEqual(result['referenced_root']['sectors'], 4096)
        self.assertEqual(result['payload_sectors'], 2539520)
        self.assertEqual(result['hashstart_sector'], 2539520)
        self.assertFalse(result['payload_fits'])
        self.assertFalse(result['hashstart_inside_root'])
        self.assertFalse(result['normal_root_mount_demonstrated'])
        self.assertIn('PARTUUID=%U/PARTNROFF=1', result['original_config'])
        self.assertEqual(result['resolved_config'], result['original_config'].replace(
            '%U', result['kernel']['guid']))


if __name__ == '__main__':
    unittest.main()

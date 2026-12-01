"""Prove the original Eve boot packaging boundary for VirtIO GPU."""
import json
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class EveInitramfsModules(unittest.TestCase):
    def test_recovery_initramfs_has_no_gpu_module_loader(self):
        kernel = ROOT / 'images/eve-kern-a-vmlinuz'
        expected = json.loads((ROOT / 'docs/eve-recovery-initramfs.json').read_text())
        result = subprocess.run(
            [sys.executable, str(ROOT / 'vmm/tools/inspect_eve_initramfs.py'), str(kernel)],
            check=True, capture_output=True, text=True, cwd=ROOT)
        inventory = json.loads(result.stdout)
        self.assertEqual(inventory['kernel_sha256'], expected['kernel_sha256'])
        self.assertEqual(inventory['archive_sha256'], expected['archive_sha256'])
        self.assertEqual(inventory['module_paths'], [])
        self.assertEqual(inventory['module_loader_paths'], [])

    def test_root_a_contains_driver_separately(self):
        inventory = json.loads((ROOT / 'docs/eve-virtio-inventory.json').read_text())
        self.assertIn('CONFIG_DRM_VIRTIO_GPU=m', inventory['config']['graphics_lines'])
        self.assertTrue(any('/virtio-gpu.ko:' in line
                            for line in inventory['inventories']['modules.dep']['graphics_lines']))


if __name__ == '__main__':
    unittest.main()

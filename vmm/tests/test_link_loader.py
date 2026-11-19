"""Original Link loader regression, NOT a Link platform/AHCI boot test."""
import hashlib
import json
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[2]


class LinkLoader(unittest.TestCase):
    def test_original_kernel_reloads_boot_segments(self):
        kernel = ROOT / 'images/link-kern-b-vmlinuz'
        self.assertEqual(hashlib.sha256(kernel.read_bytes()).hexdigest(),
                         'c774d88b666f65c9bb4e3076069eaddea70438cfaa1aee87c57cd5e67169e105')
        inventory = json.loads((ROOT / 'logs/link-stock-kernel-inventory.json').read_text())
        args = inventory['KERN-B']['args'].replace(
            'console= ', 'console=ttyS0,115200 earlyprintk=serial,ttyS0,115200,keep ')
        # Existing Gumboz harness, no disks or persistent state; original %U is
        # unresolved. This deliberately cannot establish a normal root mount.
        command = [str(ROOT / 'vmm/build/cros-box.exe'), '--kernel', str(kernel),
                   '--append', args, '--run-seconds', '12']
        result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                timeout=30, cwd=ROOT)
        (ROOT / 'logs/link-loader-regression.log').write_bytes(result.stdout)
        output = result.stdout.decode(errors='replace')
        self.assertEqual(result.returncode, 0, output)
        self.assertIn('Decompressing Linux...', output)
        self.assertIn('Booting the kernel.', output)
        self.assertNotIn('Unhandled guest exit', output)
        self.assertIn('Guest execution stopped at time limit', output)


if __name__ == '__main__':
    unittest.main()

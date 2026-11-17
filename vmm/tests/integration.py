#!/usr/bin/env python3
"""Real KVM execution tests; no emulator or mocked KVM calls."""
import pathlib
import subprocess
import unittest

VMM = pathlib.Path(__file__).resolve().parents[1] / 'build/cros-vmm'

class Integration(unittest.TestCase):
    def test_cpu_executes_serial_out_instructions(self):
        self.assertTrue(VMM.is_file(), 'VMM executable has not been implemented')
        p = subprocess.run([str(VMM), '--self-test'], capture_output=True, timeout=10)
        self.assertEqual(p.returncode, 0, p.stderr.decode())
        self.assertIn(b'CROS VMM CPU OK\n', p.stdout)

    def test_stock_google_kernel_mounts_recovery_root_over_nvme(self):
        workspace=VMM.parents[2]
        kernel=workspace/'images/stock-vmlinuz'
        disk=workspace/'images/chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin'
        if not kernel.exists() or not disk.exists():
            self.skipTest('Google recovery artifacts are not downloaded')
        p=subprocess.run([str(VMM),'--kernel',str(kernel),'--disk',str(disk),
                          '--run-seconds','8'],capture_output=True,timeout=15)
        (workspace/'logs/cros-box-stock-boot.log').write_bytes(p.stdout+p.stderr)
        self.assertEqual(p.returncode,0,p.stderr.decode())
        self.assertIn(b'VFS: Mounted root',p.stdout)
        self.assertIn(b'Run /sbin/init as init process',p.stdout)

if __name__ == '__main__':
    unittest.main()

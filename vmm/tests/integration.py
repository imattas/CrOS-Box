#!/usr/bin/env python3
"""Real KVM execution tests; no emulator or mocked KVM calls."""
import pathlib
import os
import struct
import subprocess
import tempfile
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
        self.assertRegex(p.stdout,rb'init: |udevd\[')
        self.assertNotRegex(p.stdout,rb'Kernel panic|No working init found|Failed to execute /sbin/init')

    def test_stop_signal_at_kvm_entry_cannot_be_lost(self):
        image=bytearray(1040)
        image[0x1f1]=1
        struct.pack_into('<I',image,0x1f4,1)
        struct.pack_into('<H',image,0x1fe,0xaa55)
        image[0x202:0x206]=b'HdrS'
        struct.pack_into('<H',image,0x206,0x20f)
        image[0x211]=1
        struct.pack_into('<I',image,0x238,2048)
        struct.pack_into('<I',image,0x260,0x400000)
        image[1024:1027]=b'\xfa\xeb\xfe' # cli; loop forever with no device exits
        with tempfile.NamedTemporaryFile() as f:
            f.write(image);f.flush()
            env=dict(os.environ,LD_PRELOAD=str(VMM.parent/'stop-boundary.so'))
            try:
                p=subprocess.run([str(VMM),'--kernel',f.name,'--run-seconds','1'],
                                 env=env,capture_output=True,timeout=3)
            except subprocess.TimeoutExpired:
                self.fail('stop signal was lost at KVM entry')
            self.assertEqual(p.returncode,0,p.stderr.decode())
            self.assertIn(b'execution stopped',p.stderr)

if __name__ == '__main__':
    unittest.main()

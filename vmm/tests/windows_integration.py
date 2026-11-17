"""Real native Windows hypervisor tests; no WSL process is involved."""
import pathlib
import subprocess
import unittest
import tempfile
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
EXE = ROOT / 'vmm/build/cros-box.exe'

class WindowsIntegration(unittest.TestCase):
    def test_deadline_cancels_non_exiting_guest(self):
        # A valid synthetic bzImage whose payload never performs I/O or HLT.
        image = bytearray(4096)
        image[0x1f1] = 1
        struct.pack_into('<I', image, 0x1f4, 192)
        struct.pack_into('<H', image, 0x1fe, 0xaa55)
        image[0x202:0x206] = b'HdrS'
        struct.pack_into('<H', image, 0x206, 0x20f)
        image[0x211] = 1
        struct.pack_into('<I', image, 0x238, 4096)
        struct.pack_into('<I', image, 0x260, 4096)
        image[1024:1027] = b'\xfa\xeb\xfe'  # CLI; JMP $
        with tempfile.TemporaryDirectory() as directory:
            kernel = pathlib.Path(directory) / 'busy.bzImage'
            kernel.write_bytes(image)
            p = subprocess.run([str(EXE), '--kernel', str(kernel), '--run-seconds', '1'],
                               capture_output=True, timeout=5)
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertIn(b'stopped at time limit', p.stderr)

    def test_cpu_serial_and_halt(self):
        p = subprocess.run([str(EXE), '--self-test'], capture_output=True, timeout=10)
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertIn(b'CROS BOX WINDOWS CPU OK', p.stdout)
        self.assertIn(b'Guest halted', p.stdout)

    def test_invalid_cli(self):
        for args in (['--bad-option'], ['--self-test', '--run-seconds', '0']):
            p = subprocess.run([str(EXE), *args], capture_output=True, timeout=5)
            self.assertEqual(p.returncode, 2, p.stderr)

    def test_original_kernel_and_deadline(self):
        p = subprocess.run([str(EXE), '--kernel', str(ROOT / 'images/stock-vmlinuz'),
                            '--disk', str(ROOT / 'images/chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin'),
                            '--run-seconds', '8'], capture_output=True, timeout=15)
        (ROOT / 'logs/cros-box-windows-kernel.log').write_bytes(p.stdout + p.stderr)
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertIn(b'Linux version 6.6.', p.stdout)
        self.assertIn(b'stopped at time limit', p.stderr)
        self.assertNotIn(b'Kernel panic', p.stdout)
        self.assertIn(b'VFS: Mounted root', p.stdout)
        self.assertRegex(p.stdout, rb'init: |udevd\[')
        self.assertNotIn(b'op 0x0:(READ)', p.stdout, 'Original image reads must not fail')

if __name__ == '__main__':
    unittest.main(verbosity=2, testRunner=unittest.TextTestRunner(stream=sys.stdout, verbosity=2))

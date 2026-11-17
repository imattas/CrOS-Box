"""Opt-in installed kernel/verity integration test; not a desktop success test."""
import hashlib
from pathlib import Path
import subprocess
import struct
import sys
import unittest
import uuid

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'vmm/tools'))
from inspect_installed import extract_kernel, gpt, read_at

class InstalledBoot(unittest.TestCase):
    def test_installed_gpt_enables_original_kernel_slot(self):
        disk = ROOT / 'images/cros-box-installed.img'
        with disk.open('rb') as f:
            size = disk.stat().st_size
            parts = gpt(f, size, 1)
            self.assertEqual(parts, gpt(f, size, size // 512 - 1))
            a = next(p for p in parts if p['name'] == 'KERN-A')
            header = read_at(f, 512, 512)
            entries_lba, _, width = struct.unpack_from('<QII', header, 72)
            entry_type = read_at(f, entries_lba * 512 + (a['index'] - 1) * width, 16)
            self.assertEqual(str(uuid.UUID(bytes_le=entry_type)),
                             'fe3a2a5d-4f32-41a7-b725-accc3285a309')
        attrs = a['attributes']
        self.assertGreater((attrs >> 48) & 15, 0, 'KERN-A is disabled in GPT')
        self.assertTrue((attrs >> 56) & 1 or (attrs >> 52) & 15,
                        'KERN-A is neither successful nor has remaining tries')

    def test_installed_original_userspace_with_tpm(self):
        p = subprocess.run([sys.executable, str(ROOT / 'vmm/tools/boot_installed_tpm.py'),
                            '--seconds', '15'], capture_output=True, timeout=40)
        data = (ROOT / 'logs/cros-box-installed-tpm.log').read_bytes()
        self.assertEqual(p.returncode, 0, data[-3000:] + p.stderr)
        self.assertIn(b'device-mapper: verity: sha256', data)
        self.assertIn(b'Run /sbin/init as init process', data)
        self.assertIn(b'TPM ready', data)
        self.assertIn(b'Found encstateful NVRAM area.', data)
        self.assertIn(b'already populated.', data)
        self.assertNotIn(b'Failed to read NVRAM space 8388613', data)
        self.assertNotIn(b'Failed to write NVRAM area.', data)
        self.assertNotRegex(data, rb'Generating\s+new\s+encryption\s+key')
        self.assertNotRegex(data, rb'/dev/mapper/encstateful:\s+Formatting')
        self.assertIn(b'localhost login:', data)
        self.assertNotIn(b'Fatal Cr50', data)
        self.assertNotIn(b'Kernel panic', data)
        self.assertNotIn(b'Unhandled guest exit', data)

    def test_installed_kernel_mounts_original_verity_root(self):
        disk = ROOT / 'images/cros-box-installed.img'
        if not disk.exists(): self.skipTest('Provision the separate installation target first')
        with disk.open('rb') as f:
            parts = gpt(f, disk.stat().st_size, 1)
            a = next(p for p in parts if p['name'] == 'KERN-A')
            kernel, config = extract_kernel(read_at(f, a['start'] * 512, a['sectors'] * 512))
        self.assertIn('root=/dev/dm-0', config)
        self.assertIn('init=/sbin/init', config)
        self.assertNotIn('rdinit=', config)
        self.assertIn('root_hexdigest=', config)
        image = ROOT / 'images/installed-kern-a-vmlinuz'
        self.assertEqual(hashlib.sha256(image.read_bytes()).digest(), hashlib.sha256(kernel).digest())
        command = config.replace('%U', a['guid']) + ' console=ttyS0,115200 nokaslr noapic pci=conf1'
        p = subprocess.run([str(ROOT / 'vmm/build/cros-box.exe'), '--kernel', str(image),
            '--target', str(disk), '--nvram', str(disk) + '.nvram', '--append', command,
            '--run-seconds', '12'], capture_output=True, timeout=20)
        (ROOT / 'logs/cros-box-installed-normal.log').write_bytes(p.stdout + p.stderr)
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertIn(b'device-mapper: verity: sha256', p.stdout)
        self.assertIn(b'VFS: Mounted root (ext2 filesystem) readonly on device 254:0', p.stdout)
        self.assertIn(b'Run /sbin/init as init process', p.stdout)
        self.assertIn(b'chromeos_startup:', p.stdout)
        self.assertNotIn(b'Kernel panic', p.stdout)
        self.assertNotIn(b'Unhandled guest exit', p.stderr)
        self.assertIn(b'Diagnostic platform reset', p.stderr)
        self.assertGreaterEqual(p.stdout.count(b'Run /sbin/init as init process'), 2)

if __name__ == '__main__': unittest.main()

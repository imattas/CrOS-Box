"""Real native Windows hypervisor tests; no WSL process is involved."""
import pathlib
import subprocess
import unittest
import tempfile
import struct
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[1]
EXE = ROOT / 'build/cros-box.exe'

class WindowsIntegration(unittest.TestCase):
    def wait_for_serial(self, process, log, needle, timeout=8):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline and process.poll() is None:
            if needle in log.read_bytes():
                return
            time.sleep(0.05)
        self.fail(f"Timed out waiting for serial output {needle!r}: {log.read_bytes()[-2000:]!r}")

    def send_serial_line(self, process, log, command, expected=b'~ # ', timeout=8):
        # Keep each write below the emulated UART's 256-byte RX capacity and
        # wait for the guest shell to finish it before sending another line.
        before = len(log.read_bytes())
        process.stdin.write(command)
        process.stdin.flush()
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline and process.poll() is None:
            if expected in log.read_bytes()[before:]:
                return
            time.sleep(0.05)
        self.fail(f"Guest did not complete serial command {command!r}: {log.read_bytes()[-2000:]!r}")

    def test_picasso_top_mem_read_and_unsupported_msr(self):
        with tempfile.TemporaryDirectory() as directory:
            block = pathlib.Path(directory) / 'msr.bin'
            def run(code):
                image = bytearray(65536)
                image[:len(code)] = code
                image[0xfff0:0xfff3] = b'\xe9\x0d\x00'
                block.write_bytes(image)
                return subprocess.run([str(EXE), '--picasso-bootblock', str(block), '--run-seconds', '1'],
                                      capture_output=True, timeout=5)
            # Real-mode operand-size prefixes select 32-bit ECX/EAX/EDX.
            read = b'\x66\xb9\x1a\x00\x01\xc0\x0f\x32'
            check = b'\x66\x3d\x00\x00\x00\x20\x75\x11\x66\x85\xd2\x75\x0c'
            success = b'\xba\xf8\x03\xb0T\xee\xb0M\xee\xf4\xeb\xfd'
            p = run(read + check + success + b'\xf4\xeb\xfd')
            self.assertEqual(p.returncode, 0, p.stderr)
            self.assertIn(b'TM', p.stdout)
            self.assertIn(b'MSR read 0xc001001a = 0x20000000', p.stderr)
            # No read support is claimed for an unknown register or write support
            # for remapping DRAM. Neither case may advance to the UART marker.
            for code in (b'\x66\xb9\xff\xff\xff\xde\x0f\x32',
                         b'\x66\xb9\x1a\x00\x01\xc0\x0f\x30'):
                p = run(code + success)
                self.assertEqual(p.returncode, 1, p.stderr)
                self.assertIn(b'Unsupported firmware MSR', p.stderr)
                self.assertNotIn(b'TM', p.stdout)

    def test_original_picasso_bootblock_reaches_cache_setup(self):
        subprocess.run([sys.executable, str(ROOT / 'tools/extract_picasso_bootblock.py')],
                       check=True, capture_output=True, timeout=10)
        p = subprocess.run([str(EXE), '--picasso-bootblock', str(ROOT / 'images/gumboz-stock-bootblock.bin'),
                            '--flash-readonly', str(ROOT / 'images/gumboz-stock-ap.bin'), '--run-seconds', '2'],
                           capture_output=True, timeout=6)
        (ROOT / 'logs/picasso-bootblock.log').write_bytes(p.stdout + p.stderr)
        # This is a progress checkpoint, not an assertion that firmware boots.
        # Currently an AMD fixed-MTRR WRMSR faults; later implementation may advance.
        self.assertIn(p.returncode, (0, 1), p.stderr)
        for code in ('01', '10', 'a0', 'a2'):
            self.assertIn(f'Firmware POST: 0x{code}'.encode(), p.stderr)
        self.assertIn(b'Firmware MSR read 0xc001001a = 0x20000000', p.stderr)
        self.assertNotIn(b'Linux version', p.stdout)

    def test_picasso_dram_reset_entry(self):
        with tempfile.TemporaryDirectory() as directory:
            block = pathlib.Path(directory) / 'bootblock.bin'
            image = bytearray(65536)
            code = bytearray(b'\xfa\xba\xf8\x03')
            for byte in b'PICASSO DRAM RESET OK\n': code += bytes((0xb0, byte, 0xee))
            code += b'\xf4\xeb\xfd'
            image[:len(code)] = code
            image[0xfff0:0xfff3] = b'\xe9\x0d\x00'
            block.write_bytes(image)
            p = subprocess.run([str(EXE), '--picasso-bootblock', str(block), '--run-seconds', '1'],
                               capture_output=True, timeout=5)
            self.assertEqual(p.returncode, 0, p.stderr)
            self.assertIn(b'PICASSO DRAM RESET OK', p.stdout)
            self.assertEqual(block.read_bytes(), image)
            image[len(code) - 3:len(code) + 1] = b'\xb0\xfe\xe6\x64'
            block.write_bytes(image)
            p = subprocess.run([str(EXE), '--picasso-bootblock', str(block), '--run-seconds', '1'],
                               capture_output=True, timeout=5)
            self.assertEqual(p.returncode, 0, p.stderr)
            self.assertGreaterEqual(p.stdout.count(b'PICASSO DRAM RESET OK'), 2)
            self.assertIn(b'Diagnostic platform reset', p.stderr)
            block.write_bytes(image[:-1])
            p = subprocess.run([str(EXE), '--picasso-bootblock', str(block)],
                               capture_output=True, timeout=5)
            self.assertEqual(p.returncode, 1, p.stderr)
            self.assertIn(b'exactly 64 KiB', p.stderr)

    def test_guest_writes_only_separate_target(self):
        with tempfile.TemporaryDirectory() as directory:
            source = pathlib.Path(directory) / 'source.img'
            target = pathlib.Path(directory) / 'target.img'
            original = bytes([0x5a]) * (4*1024*1024)
            source.write_bytes(original)
            with target.open('wb') as f:
                f.truncate(16*1024*1024)
            log = ROOT / 'logs/cros-box-target-write.log'
            command = 'console=ttyS0,115200 nokaslr noapic pci=conf1 root=/dev/nvme0n1p3 ro rdinit=/bin/sh'
            with log.open('wb') as output:
                p = subprocess.Popen([str(EXE), '--kernel', str(ROOT / 'images/stock-recovery-vmlinuz'),
                                      '--disk', str(source), '--target', str(target), '--append', command,
                                      '--serial-stdin', '--run-seconds', '30'],
                                     stdin=subprocess.PIPE, stdout=output, stderr=output)
                try:
                    self.wait_for_serial(p, log, b'~ # ')
                    if p.poll() is None:
                        self.send_serial_line(p, log, b'mount -t devtmpfs devtmpfs /dev\n')
                        self.send_serial_line(p, log, b'mount -t proc proc /proc\n')
                        self.send_serial_line(p, log, b'printf CROSBOX_PERSISTED | dd of=/dev/nvme1n1 bs=512 seek=2 conv=notrunc\n')
                        self.send_serial_line(p, log, b'printf MUST_NOT_WRITE | dd of=/dev/nvme0n1 bs=512 seek=2 conv=notrunc\n')
                        self.send_serial_line(p, log, b'sync\n')
                    p.wait(timeout=35)
                finally:
                    if p.poll() is None:
                        p.kill();p.wait()
                    p.stdin.close()
            self.assertEqual(p.returncode, 0, log.read_bytes()[-2000:])
            with target.open('rb') as f:
                f.seek(1024)
                self.assertEqual(f.read(17), b'CROSBOX_PERSISTED')
            self.assertEqual(source.read_bytes(), original)

    def test_target_rejects_recovery_alias(self):
        with tempfile.TemporaryDirectory() as directory:
            disk = pathlib.Path(directory) / 'source.img'
            disk.write_bytes(bytes(4096))
            alias = pathlib.Path(directory) / 'alias.img'
            alias.hardlink_to(disk)
            p = subprocess.run([str(EXE), '--self-test', '--disk', str(disk), '--target', str(alias)],
                               capture_output=True, timeout=5)
            self.assertEqual(p.returncode, 1, p.stderr)
            self.assertEqual(disk.read_bytes(), bytes(4096))

    def test_guest_reads_board_identity(self):
        command = ('console=ttyS0,115200 earlyprintk=serial,ttyS0,115200,keep '
                   'nokaslr noapic pci=conf1 root=/dev/nvme0n1p3 ro rdinit=/bin/sh')
        log = ROOT / 'logs/cros-box-windows-identity.log'
        with log.open('wb') as output:
            p = subprocess.Popen([str(EXE), '--kernel', str(ROOT / 'images/stock-recovery-vmlinuz'),
                                  '--disk', str(ROOT / 'images/chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin'),
                                  '--append', command, '--serial-stdin', '--run-seconds', '30'],
                                 stdin=subprocess.PIPE, stdout=output, stderr=output)
            try:
                self.wait_for_serial(p, log, b'~ # ')
                if p.poll() is None:
                    self.send_serial_line(p, log, b'mount -t sysfs sysfs /sys\n')
                    self.send_serial_line(p, log, b'printf "GUEST_FRID="; cat /sys/devices/platform/GOOG0016:00/FRID\n',
                                          b'GUEST_FRID=Google_Gumboz.CrOSBox-development')
                    self.send_serial_line(p, log, b'printf "GUEST_SKU="; cat /sys/class/dmi/id/product_sku\n',
                                          b'GUEST_SKU=sku1518796801')
                    self.send_serial_line(p, log, b'mount -t devtmpfs devtmpfs /dev\n')
                    self.send_serial_line(p, log, b'mount -t proc proc /proc\n')
                    self.send_serial_line(p, log, b'mkdir -p /mnt; mount -t ext4 -o ro /dev/nvme0n1p3 /mnt\n')
                    self.send_serial_line(p, log, b'mount --bind /sys /mnt/sys\n')
                    self.send_serial_line(p, log, b'chroot /mnt /usr/bin/crosid\n', b"CONFIG_INDEX='230'")
                p.wait(timeout=35)
            finally:
                if p.poll() is None:
                    p.kill()
                    p.wait()
                p.stdin.close()
        data = log.read_bytes()
        self.assertEqual(p.returncode, 0, data[-1500:])
        self.assertIn(b'GUEST_FRID=Google_Gumboz.CrOSBox-development', data)
        self.assertIn(b'GUEST_SKU=sku1518796801', data)
        self.assertIn(b"CONFIG_INDEX='230'", data)
        self.assertIn(b"FIRMWARE_MANIFEST_KEY='gumboz'", data)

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
        for args in (['--bad-option'], ['--self-test', '--run-seconds', '0'],
                     ['--picasso-bootblock', 'unused', '--kernel', 'unused'],
                     ['--picasso-bootblock', 'unused', '--self-test'],
                     ['--picasso-bootblock', 'unused', '--probe'],
                     ['--picasso-bootblock', 'unused', '--tpm-os-handoff']):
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
        self.assertIn(b'ACPI: Interpreter enabled', p.stdout)
        self.assertIn(b'DMI: CrOS-Box CrOS-Box Gumboz profile', p.stdout)
        self.assertNotIn(b'cros_configfs pre-start process', p.stdout)
        self.assertNotIn(b'no compatible bridge window', p.stdout)

if __name__ == '__main__':
    unittest.main(verbosity=2, testRunner=unittest.TextTestRunner(stream=sys.stdout, verbosity=2))

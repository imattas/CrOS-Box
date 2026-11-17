"""Original guest flashrom reads the preserved AP image through virtual SPI."""
import hashlib
from pathlib import Path
import tempfile
import unittest
import subprocess
import sys
from test_nvram_guest import guest, ROOT
sys.path.insert(0, str(ROOT / 'vmm/tools'))
from create_flash import create_flash

class FlashGuest(unittest.TestCase):
    def test_flash_state_creation_refuses_overwrite(self):
        with tempfile.TemporaryDirectory() as directory:
            state = Path(directory) / 'flash.state'
            source = ROOT / 'images/gumboz-stock-ap.bin'
            create_flash(source, state)
            self.assertEqual(state.stat().st_size, source.stat().st_size + 32)
            before = state.read_bytes()
            with self.assertRaises(FileExistsError): create_flash(source, state)
            self.assertEqual(state.read_bytes(), before)

    def test_guest_write_persists_across_vm_launches(self):
        with tempfile.TemporaryDirectory() as directory:
            state = Path(directory) / 'flash.state'
            nvram = Path(directory) / 'nvram'
            source = ROOT / 'images/gumboz-stock-ap.bin'
            original = source.read_bytes()
            create_flash(source, state)
            rc, data = guest(nvram, [
                'chroot /mnt /usr/sbin/flashrom -p internal -r /tmp/ap.bin\n'
                'printf CROSBOX | dd of=/mnt/tmp/ap.bin bs=1 seek=4096 conv=notrunc\n'
                'chroot /mnt /usr/sbin/flashrom -p internal -w /tmp/ap.bin; echo FLASH_WRITE_RC=$?\n'
                'chroot /mnt /usr/sbin/flashrom -p internal --wp-range=0,0x40000 --wp-enable; echo FLASH_PROTECT_RC=$?\n'
                'chroot /mnt /usr/bin/crossystem clear_tpm_owner_request=1\n'
                'chroot /mnt /sbin/reboot -f\n',
                'chroot /mnt /usr/sbin/flashrom -p internal --wp-status; echo RESET_FLASH_RC=$?\n'
                'printf RESET_REQUEST=; chroot /mnt /usr/bin/crossystem clear_tpm_owner_request; echo\n'
                'printf RESET_DONE=; chroot /mnt /usr/bin/crossystem clear_tpm_owner_done; echo\n'],
                'flash-write', ['--flash-state', str(state)])
            self.assertEqual(rc, 0, data[-2000:])
            self.assertIn(b'FLASH_WRITE_RC=0', data)
            self.assertIn(b'FLASH_PROTECT_RC=0', data)
            self.assertIn(b'Diagnostic platform reset', data)
            self.assertIn(b'RESET_FLASH_RC=0', data)
            self.assertIn(b'Protection range: start=0x00000000 length=0x00040000', data)
            self.assertIn(b'RESET_REQUEST=1', data)
            self.assertIn(b'RESET_DONE=0', data)
            expected = bytearray(original); expected[4096:4103] = b'CROSBOX'
            self.assertEqual(state.read_bytes()[32:], expected)
            self.assertEqual(state.read_bytes()[16] & 0xbc, 0xa4)
            rc, data = guest(nvram,
                'chroot /mnt /usr/sbin/flashrom -p internal --wp-status\n'
                'chroot /mnt /usr/sbin/flashrom -p internal -r /tmp/ap.bin; echo FLASH_READ_RC=$?\n'
                'chroot /mnt /usr/bin/sha256sum /tmp/ap.bin\n',
                'flash-persisted', ['--flash-state', str(state)])
            self.assertEqual(rc, 0, data[-2000:])
            self.assertIn(b'FLASH_READ_RC=0', data)
            self.assertIn(b'Protection range: start=0x00000000 length=0x00040000', data)
            self.assertIn(hashlib.sha256(expected).hexdigest().encode() + b'  /tmp/ap.bin', data)
            self.assertEqual(source.read_bytes(), original)

    def test_invalid_flash_size_is_rejected_without_change(self):
        with tempfile.TemporaryDirectory() as directory:
            flash = Path(directory) / 'short.bin'
            flash.write_bytes(b'original')
            p = subprocess.run([str(ROOT / 'vmm/build/cros-box.exe'), '--self-test',
                '--flash-readonly', str(flash)], capture_output=True, timeout=5)
            self.assertEqual(p.returncode, 1)
            self.assertIn(b'exactly 16 MiB', p.stderr)
            self.assertEqual(flash.read_bytes(), b'original')

    def test_original_flashrom_reads_exact_ap_firmware(self):
        flash = ROOT / 'images/gumboz-stock-ap.bin'
        digest = hashlib.sha256(flash.read_bytes()).hexdigest().encode()
        with tempfile.TemporaryDirectory() as directory:
            rc, data = guest(Path(directory) / 'nvram',
                'chroot /mnt /usr/sbin/flashrom -p internal -r /tmp/ap.bin; echo FLASH_READ_RC=$?\n'
                'chroot /mnt /usr/bin/sha256sum /tmp/ap.bin\n'
                'chroot /mnt /usr/sbin/flashrom -p internal -c W25Q128.V --wp-disable; echo FLASH_WP_RC=$?\n',
                'flash-read', ['--flash-readonly', str(flash)])
        self.assertEqual(rc, 0, data[-2000:])
        self.assertIn(b'FLASH_READ_RC=0', data)
        self.assertIn(digest + b'  /tmp/ap.bin', data)
        self.assertRegex(data, rb'FLASH_WP_RC=[1-9][0-9]*[\r\n]')
        self.assertEqual(hashlib.sha256(flash.read_bytes()).hexdigest().encode(), digest)

if __name__ == '__main__': unittest.main()

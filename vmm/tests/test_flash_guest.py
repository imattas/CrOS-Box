"""Original guest flashrom reads the preserved AP image through virtual SPI."""
import hashlib
from pathlib import Path
import tempfile
import unittest
import subprocess
from test_nvram_guest import guest, ROOT

class FlashGuest(unittest.TestCase):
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

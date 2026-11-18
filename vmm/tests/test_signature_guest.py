"""Original futility verifies the AP-to-kernel chain and rejects altered copies.

This is an offline verifier test inside a diagnostic recovery boot, not enforcement
by the VM boot path. Only tmpfs copies are altered.
Status tokens end in :END so kernel console output cannot make the first digit
of a split multi-digit exit code look like a successful expected rejection.
"""
from pathlib import Path
import sys
import tempfile
import unittest

from test_nvram_guest import guest, ROOT
from guest_output import exit_marker_present
sys.path.insert(0, str(ROOT / 'vmm/tools'))
from inspect_installed import gpt, read_at


class SignatureGuest(unittest.TestCase):
    def test_original_verifier_accepts_chain_and_rejects_tampering(self):
        ap = ROOT / 'images/gumboz-stock-ap.bin'
        disk = ROOT / 'images/cros-box-installed.img'
        # Inside FW_MAIN_A's signed body and KERN-A's signed body, respectively.
        # Offsets are specific to the preserved Gumboz/R154 artifacts.
        ap_offset, kernel_offset = 0x12000 + 128, 0x10000 + 128
        ap_byte = ap.read_bytes()[ap_offset] ^ 1
        with disk.open('rb') as f:
            parts = gpt(f, disk.stat().st_size, 1)
            a = next(p for p in parts if p['name'] == 'KERN-A')
            self.assertEqual(a['index'], 2)
            kernel_byte = read_at(f, a['start'] * 512 + kernel_offset, 1)[0] ^ 1
        commands = (
            'chroot /mnt /usr/sbin/flashrom -p internal -r /tmp/ap.bin; echo AP_READ_RC=$?:END\n'
            'chroot /mnt /usr/bin/futility verify /tmp/ap.bin; echo AP_VERIFY_RC=$?:END\n'
            "chroot /mnt /bin/sh -c 'cd /tmp && futility dump_fmap -x ap.bin VBLOCK_A'; echo VBLOCK_RC=$?:END\n"
            'chroot /mnt /usr/bin/futility gbb --get --rootkey=/tmp/root.vbpubk /tmp/ap.bin; echo ROOTKEY_RC=$?:END\n'
            'chroot /mnt /bin/dd if=/dev/nvme1n1p2 of=/tmp/kern-a.bin bs=1048576; echo KERNEL_COPY_RC=$?:END\n'
            'chroot /mnt /usr/bin/futility verify --publickey /tmp/VBLOCK_A /tmp/kern-a.bin; echo KERNEL_VERIFY_RC=$?:END\n'
            'chroot /mnt /usr/bin/futility verify --publickey /tmp/root.vbpubk /tmp/kern-a.bin; echo WRONG_KEY_RC=$?:END\n'
            f"printf '\\{ap_byte:03o}' | dd of=/mnt/tmp/ap.bin bs=1 seek={ap_offset} conv=notrunc\n"
            'chroot /mnt /usr/bin/futility verify /tmp/ap.bin; echo ALTERED_AP_RC=$?:END\n'
            f"printf '\\{kernel_byte:03o}' | dd of=/mnt/tmp/kern-a.bin bs=1 seek={kernel_offset} conv=notrunc\n"
            'chroot /mnt /usr/bin/futility verify --publickey /tmp/VBLOCK_A /tmp/kern-a.bin; echo ALTERED_KERNEL_RC=$?:END\n'
        )
        (ROOT / 'logs/signature-verification-commands.sh').write_text(commands)
        with tempfile.TemporaryDirectory() as directory:
            rc, data = guest(Path(directory) / 'nvram', commands, 'signature-verification',
                             ['--flash-readonly', str(ap), '--target', str(disk)])
        self.assertEqual(rc, 0, data[-4000:])
        for marker in ('AP_READ', 'AP_VERIFY', 'VBLOCK', 'ROOTKEY', 'KERNEL_COPY', 'KERNEL_VERIFY'):
            self.assertTrue(exit_marker_present(data, marker, 0),
                            f'{marker}_RC=0 missing from guest output: {data[-4000:]!r}')
        for marker in ('WRONG_KEY', 'ALTERED_AP', 'ALTERED_KERNEL'):
            self.assertTrue(exit_marker_present(data, marker, 1),
                            f'{marker}_RC=1 missing from guest output: {data[-4000:]!r}')
        self.assertIn(b'Body verification succeeded.', data)
        self.assertRegex(data, rb'Target NVMe: \d+ reads, 0 writes')


if __name__ == '__main__': unittest.main()

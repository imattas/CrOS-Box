"""Exercise stock crossystem across two separate native Windows VM runs."""
import pathlib
import subprocess
import tempfile
import time
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
EXE = ROOT / 'vmm/build/cros-box.exe'
IMAGE = ROOT / 'images/chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin'

def guest(state, commands, label, extra_args=()):
    log = ROOT / 'logs' / ('nvram-' + label + '.log')
    log.parent.mkdir(exist_ok=True)
    with log.open('wb') as out:
        p = subprocess.Popen([str(EXE), '--kernel', str(ROOT / 'images/stock-recovery-vmlinuz'),
            '--disk', str(IMAGE), '--nvram', str(state), '--serial-stdin', '--run-seconds', '12',
            '--append', 'console=ttyS0,115200 nokaslr noapic pci=conf1 root=/dev/nvme0n1p3 ro rdinit=/bin/sh', *extra_args],
            stdin=subprocess.PIPE, stdout=out, stderr=out)
        try:
            stages = [commands] if isinstance(commands, str) else commands
            for index, stage in enumerate(stages):
                deadline = time.monotonic() + 8
                while p.poll() is None and time.monotonic() < deadline:
                    if log.read_bytes().count(b'job control') >= index + 1: break
                    time.sleep(.1)
                if p.poll() is not None or log.read_bytes().count(b'job control') < index + 1: break
                setup = ('mount -t sysfs sysfs /sys\nmount -t proc proc /proc\n'
                    'mount -t devtmpfs devtmpfs /dev\nmkdir -p /mnt\n'
                    'mount -t ext4 -o ro /dev/nvme0n1p3 /mnt\n'
                    'mount --bind /sys /mnt/sys\nmount --bind /dev /mnt/dev\n'
                    'mount --bind /proc /mnt/proc\nmount -t tmpfs tmpfs /mnt/tmp\n'
                    'mount -t tmpfs tmpfs /mnt/run\nmkdir -p /mnt/run/lock\n')
                p.stdin.write((setup + stage).encode()); p.stdin.flush()
            p.wait(timeout=15)
        finally:
            if p.poll() is None: p.kill(); p.wait()
            p.stdin.close()
    return p.returncode, log.read_bytes()

class NvramGuest(unittest.TestCase):
    def test_invalid_state_is_not_overwritten(self):
        with tempfile.TemporaryDirectory() as directory:
            state = pathlib.Path(directory) / 'unrelated.bin'
            original = b'X' * 144
            state.write_bytes(original)
            p = subprocess.run([str(EXE), '--self-test', '--nvram', str(state)],
                               capture_output=True, timeout=5)
            self.assertEqual(p.returncode, 1)
            self.assertIn(b'Invalid NVRAM state', p.stderr)
            self.assertEqual(state.read_bytes(), original)

    def test_request_persists_without_claiming_tpm_clear(self):
        with tempfile.TemporaryDirectory() as directory:
            state = pathlib.Path(directory) / 'nvram.bin'
            rc, data = guest(state,
                'chroot /mnt /usr/bin/crossystem clear_tpm_owner_request=1; echo WRITE_RC=$?\n'
                'printf REQUEST=; chroot /mnt /usr/bin/crossystem clear_tpm_owner_request; echo\n', 'write')
            self.assertEqual(rc, 0, data[-2000:])
            self.assertIn(b'WRITE_RC=0', data)
            self.assertIn(b'REQUEST=1', data)
            rc, data = guest(state,
                'printf REQUEST=; chroot /mnt /usr/bin/crossystem clear_tpm_owner_request; echo\n'
                'printf DONE=; chroot /mnt /usr/bin/crossystem clear_tpm_owner_done; echo\n', 'read')
            self.assertEqual(rc, 0, data[-2000:])
            self.assertIn(b'REQUEST=1', data)
            self.assertIn(b'DONE=0', data)

if __name__ == '__main__': unittest.main()

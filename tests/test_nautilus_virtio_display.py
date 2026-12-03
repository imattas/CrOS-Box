"""Original Nautilus VirtIO module plus frecon diagnostic scanout.

This uses an init shell to load the stock ROOT-B module manually. It verifies
the guest driver and host presenter, not normal driver ordering or login.
"""
import hashlib
import json
import shutil
import subprocess
import sys
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(ROOT / 'tests'))
from inspect_installed import gpt, partition_hash
from test_eve_display import capture

KERNEL_SHA256 = 'fe46aaf8168d338738fb6e6f3e02429aa4b9586db25f669ae0bd1de15bb180e6'
RECOVERY_SHA256 = 'f23bbe10beda6f3de3d35adef15e7e24ae7d13fdabad8e324873091baa9facd1'
AP_SHA256 = 'ab6ca856dd2ad53cd7681c7d52f3860b0cbf0e1c9389f7e464b40c42c4cdc549'
ROOT_B_SHA256 = '9fac7b645bdcd769e0124e7ab929a5dde24aae19e288ceb391b3ed0706824d88'


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def root_b_sha(path):
    with path.open('rb') as stream:
        part = next(p for p in gpt(stream, path.stat().st_size, 1)
                    if p['name'] == 'ROOT-B')
        return partition_hash(stream, part)


class NautilusVirtioDisplay(unittest.TestCase):
    def test_original_module_and_frecon_scanout(self):
        evidence = json.loads((ROOT / 'logs/nautilus-rootb-virtio-init.json').read_text())
        kernel = ROOT / 'images/nautilus-kern-b-vmlinuz'
        recovery = ROOT / 'images/all-board-recoveries/nautilus/chromeos_15886.44.0_nautilus_recovery_stable-channel_mp-v5.bin'
        source_target = ROOT / 'images/nautilus-installed-diagnostic.img'
        rom = ROOT / 'images/all-board-recovery-firmware/nautilus/15886.44.0/nautilus/ap.bin'
        self.assertEqual(evidence['kernel_sha256'], KERNEL_SHA256)
        self.assertEqual(evidence['target_partition_sha256']['ROOT-B'], ROOT_B_SHA256)
        before = (sha(kernel), sha(recovery), sha(rom), root_b_sha(source_target))
        self.assertEqual(before, (KERNEL_SHA256, RECOVERY_SHA256, AP_SHA256, ROOT_B_SHA256))

        command = evidence['command'].copy()
        command[0] = str(ROOT / 'build/cros-box.exe')
        for flag, path in (('--kernel', kernel), ('--disk', recovery)):
            command[command.index(flag) + 1] = str(path)
        target_dir = ROOT / 'build/nautilus-virtio-display-target'
        if target_dir.exists():
            shutil.rmtree(target_dir)
        target_dir.mkdir(parents=True)
        try:
            copy = subprocess.run(
                ['robocopy', str(source_target.parent), str(target_dir),
                 source_target.name, '/SPARSE:Y', '/IS', '/R:1', '/W:1',
                 '/NFL', '/NDL', '/NJH', '/NJS'],
                capture_output=True, timeout=60)
            self.assertLessEqual(copy.returncode, 7, copy.stdout + copy.stderr)
            command[command.index('--target') + 1] = str(target_dir / source_target.name)
            command[command.index('--run-seconds') + 1] = '25'
            self.assertEqual(command[command.index('--append') + 1].count('init=/sbin/init'), 1)
            append = command[command.index('--append') + 1]
            append = append.replace('init=/sbin/init ', '')
            script = (
                'exec >/dev/kmsg 2>&1; echo CROSBOX_MODULE_DIAGNOSTIC; '
                'mount -t proc proc /proc; mount -t sysfs sysfs /sys; '
                '/sbin/modprobe -v virtio_gpu; echo MODPROBE_RC=$?; '
                'mount -t tmpfs tmpfs /run; mkdir -p /run/frecon /dev/pts; '
                'mount -t devpts devpts /dev/pts; '
                '/sbin/frecon --enable-vts --no-login & sleep 1; '
                'if test -L /run/frecon/vt1; then echo FRECON_READY; sleep 3; '
                'echo ORIGINAL_NAUTILUS_FRECON_DIAGNOSTIC >/run/frecon/vt1; '
                'echo WRITE_RC=$?; fi; sleep 60')
            append += ' init=/bin/sh -- -c "' + script + '"'
            command[command.index('--append') + 1] = append
            for flag in ('--nautilus-userspace-profile', '--flash-readonly'):
                while flag in command:
                    index = command.index(flag)
                    del command[index:index + (2 if flag == '--flash-readonly' else 1)]
            command.extend(['--nautilus-userspace-profile', '--flash-readonly', str(rom)])

            log = ROOT / 'logs/nautilus-manual-virtio-display.log'
            capture_result = None
            with log.open('wb') as output:
                process = subprocess.Popen(command, stdout=output,
                                           stderr=subprocess.STDOUT, cwd=ROOT)
                try:
                    deadline = time.monotonic() + 60
                    while time.monotonic() < deadline and process.poll() is None:
                        raw = log.read_bytes()
                        if (b'WRITE_RC=0' in raw and
                                b'Windows scanout presented 1024x768' in raw):
                            time.sleep(.5)
                            capture_result = capture(process.pid)
                            break
                        time.sleep(.1)
                    self.assertIsNotNone(capture_result, log.read_bytes()[-6000:])
                    self.assertEqual(process.wait(timeout=30), 0, log.read_bytes()[-6000:])
                finally:
                    if process.poll() is None:
                        process.kill()
                        process.wait()

            raw = log.read_bytes()
            for marker in (b'MODPROBE_RC=0', b'[drm] number of scanouts: 1',
                           b'[drm] Initialized virtio_gpu',
                           b'Frecon using drm driver virtio_gpu',
                           b'FRECON_READY', b'WRITE_RC=0',
                           b'Windows scanout presented 1024x768',
                           b'Guest execution stopped at time limit'):
                self.assertIn(marker, raw)
            for marker in (b'Kernel panic', b'VirtIO GPU unsupported command',
                           b'GPU command rejected', b'Windows presenter failed'):
                self.assertNotIn(marker, raw)

            pixels, width, height = capture_result
            self.assertEqual((width, height), (1024, 768))
            self.assertGreaterEqual(len(set(pixels[i:i + 4]
                                            for i in range(0, len(pixels), 4))), 2)
            bright_top = sum(pixels[(y * width + x) * 4] != 0
                             for y in range(min(80, height)) for x in range(width))
            self.assertGreater(bright_top, 100)
            after = (sha(kernel), sha(recovery), sha(rom), root_b_sha(source_target))
            self.assertEqual(before, after)
            (ROOT / 'logs/nautilus-manual-virtio-display.json').write_text(
                json.dumps({
                    'scope': __doc__, 'command': command,
                    'kernel_sha256': before[0], 'recovery_sha256': before[1],
                    'ap_sha256': before[2], 'source_root_b_sha256': before[3],
                    'log_sha256': sha(log), 'pixel_sha256': hashlib.sha256(pixels).hexdigest(),
                    'capture_size': [width, height], 'bright_top_pixels': bright_top,
                }, indent=2) + '\n')
        finally:
            shutil.rmtree(target_dir, ignore_errors=True)


if __name__ == '__main__':
    unittest.main()

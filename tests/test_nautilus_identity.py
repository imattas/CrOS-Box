"""Original Nautilus crosid selection from the attached ROM identity."""
import hashlib
import json
import re
import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


class NautilusIdentity(unittest.TestCase):
    def test_scope(self):
        for flags in ([], ['--kernel', 'missing'],
                      ['--kernel', 'missing', '--virtio-gpu-2d'],
                      ['--self-test']):
            result = subprocess.run(
                [str(ROOT / 'build/cros-box.exe'), '--nautilus-userspace-profile', *flags],
                capture_output=True, timeout=5)
            self.assertEqual(result.returncode, 2)
            self.assertIn(b'Nautilus userspace profile requires', result.stderr)

    def test_original_crosid_config(self):
        evidence = json.loads((ROOT / 'logs/nautilus-rootb-virtio-init.json').read_text())
        command = evidence['command'].copy()
        command[0] = str(ROOT / 'build/cros-box.exe')
        for flag in ('--kernel', '--disk', '--target'):
            command[command.index(flag) + 1] = str(ROOT / 'images' / Path(command[command.index(flag) + 1]).name)
        target_dir = ROOT / 'build/nautilus-identity-target'
        if target_dir.exists():
            shutil.rmtree(target_dir)
        target_dir.mkdir(parents=True)
        self.addCleanup(shutil.rmtree, target_dir, True)
        original_target = ROOT / 'images/nautilus-installed-diagnostic.img'
        copy = subprocess.run(['robocopy', str(original_target.parent), str(target_dir),
                               original_target.name, '/SPARSE:Y', '/IS', '/R:1', '/W:1',
                               '/NFL', '/NDL', '/NJH', '/NJS'], capture_output=True, timeout=60)
        self.assertLessEqual(copy.returncode, 7, copy.stdout + copy.stderr)
        command[command.index('--target') + 1] = str(target_dir / original_target.name)
        command[command.index('--disk') + 1] = str(
            ROOT / 'images/all-board-recoveries/nautilus' /
            Path(command[command.index('--disk') + 1]).name)
        rom = ROOT / 'images/all-board-recovery-firmware/nautilus/15886.44.0/nautilus/ap.bin'
        command[command.index('--run-seconds') + 1] = '30'
        command.remove('--display')
        command.remove('--ps2-keyboard')
        command.remove('--virtio-gpu-2d')
        command.extend(['--nautilus-userspace-profile', '--flash-readonly', str(rom)])
        append = evidence['command'][evidence['command'].index('--append') + 1]
        dm = re.search(r'dm="[^"]+"', append).group(0)
        kernel_guid = re.search(r'kern_guid=[^ ]+', append).group(0)
        script = ('exec >/dev/kmsg 2>&1; mount -t proc proc /proc; mount -t sysfs sysfs /sys; '
                  'echo PRODUCT_SKU=$(cat /sys/class/dmi/id/product_sku); /usr/bin/crosid -v; sleep 60')
        command[command.index('--append') + 1] = (
            'console=ttyS0,115200 earlyprintk=serial,ttyS0,115200,keep loglevel=7 nokaslr '
            'noapic pci=conf1 root=/dev/dm-0 rootwait ro ' + dm + ' noinitrd ' + kernel_guid +
            ' init=/bin/sh -- -c "' + script + '"')
        sources = [Path(command[command.index('--kernel') + 1]), rom]
        before = list(map(sha, sources))
        self.assertEqual(before[0], evidence['kernel_sha256'])
        self.assertEqual(before[1], 'ab6ca856dd2ad53cd7681c7d52f3860b0cbf0e1c9389f7e464b40c42c4cdc549')
        log = ROOT / 'logs/nautilus-identity.log'
        result = subprocess.run(command, capture_output=True, timeout=45, cwd=ROOT)
        output = result.stdout + result.stderr
        log.write_bytes(output)
        (ROOT / 'logs/nautilus-identity.json').write_text(json.dumps({
            'scope': __doc__ + '; diagnostic shell only; no firmware execution or desktop claim',
            'command': command, 'exit_code': result.returncode,
            'kernel_sha256': before[0], 'ap_sha256': before[1],
            'log_sha256': sha(log)}, indent=2) + '\n')
        self.assertEqual(result.returncode, 0, output[-6000:])
        for marker in (b'Google_Nautilus.10431.107.0', b'PRODUCT_SKU=sku0',
                       b'Read SKU=0 (from SMBIOS)', b'Read FRID "Google_Nautilus"',
                       b'Requires FRID == "google_nautilus"', b'(matches!)',
                       b'Requires SKU ID == 0'):
            self.assertIn(marker, output)
        for marker in (b'FATAL: No device identity matched', b'Read FRID "Google_Gumboz"',
                       b'Read SKU=1518796801', b'Kernel panic'):
            self.assertNotIn(marker, output)
        self.assertEqual(before, list(map(sha, sources)))

        wrong = command.copy()
        wrong[wrong.index('--flash-readonly') + 1] = str(ROOT / 'images/gumboz-stock-ap.bin')
        rejected = subprocess.run(wrong, capture_output=True, timeout=8, cwd=ROOT)
        self.assertNotEqual(rejected.returncode, 0)
        self.assertIn(b'Nautilus userspace profile rejected attached ROM', rejected.stderr)
        self.assertNotIn(b'Linux version', rejected.stdout)


if __name__ == '__main__':
    unittest.main()

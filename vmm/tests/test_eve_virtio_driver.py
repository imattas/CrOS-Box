"""Original Eve module-to-first-command diagnostic; not normal boot or GPU completion."""
import hashlib
import json
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[2]


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


class EveVirtioDriver(unittest.TestCase):
    def test_original_module_reaches_first_command(self):
        original = json.loads((ROOT/'docs/eve-installed-kernel-diagnostic.json').read_text())
        image = ROOT/'images/chromeos_15886.44.0_eve_recovery_stable-channel_mp-v5.bin'
        kernel = ROOT/'images/eve-kern-b-vmlinuz'
        before = (digest(image), digest(kernel))
        self.assertEqual(before, (original['image_sha256'], original['kernel_sha256']))
        saved = original['command']
        append = saved[saved.index('--append')+1]
        self.assertEqual(append.count('init=/sbin/init'), 1)
        # The original init_setup() discards preceding init argv, not following
        # unknown boot tokens. Put the diagnostic init last so sh receives -c.
        append = append.replace('init=/sbin/init ', '')
        append += (' init=/bin/sh -- -c "exec >/dev/kmsg 2>&1; '
                   'echo CROSBOX_MODULE_DIAGNOSTIC; mount -t proc proc /proc; '
                   'mount -t sysfs sysfs /sys; /sbin/modprobe -v virtio_gpu; '
                   'echo MODPROBE_RC=$?; sleep 60"')
        command = [str(ROOT/'vmm/build/cros-box.exe'), '--kernel', str(kernel),
                   '--disk', str(image), '--append', append, '--amd-conservative-cpu',
                   '--virtio-gpu-probe', '--run-seconds', '25']
        p = subprocess.run(command, capture_output=True, timeout=40, cwd=ROOT)
        raw = p.stdout+p.stderr
        (ROOT/'logs/eve-virtio-driver.log').write_bytes(raw)
        evidence = dict(scope=__doc__, command=command, exit_code=p.returncode,
                        image_sha256=before[0], kernel_sha256=before[1],
                        executable_sha256=digest(ROOT/'vmm/build/cros-box.exe'),
                        log_sha256=hashlib.sha256(raw).hexdigest())
        (ROOT/'logs/eve-virtio-driver.json').write_text(json.dumps(evidence, indent=2)+'\n')
        # Exit 1 is the explicit unsupported-command stop, never a successful
        # GPU completion or successful modprobe return.
        self.assertEqual(p.returncode, 1, raw[-6000:])
        for marker in (b'device-mapper: verity: sha256',
                       b'Run /bin/sh as init process', b'LoadPin: load pinning engaged.',
                       b'[drm] pci: virtio-gpu-pci detected at 0000:00:03.0',
                       b'[drm] virgl 3d acceleration not supported by host',
                       b'[drm] number of scanouts: 1', b'[drm] number of cap sets: 0',
                       b'GPA=0xd2000014 size=1 value=0xf',
                       b'VirtIO GPU unsupported command queue=0 opcode=0x10a request=32 response-capacity=1056; no completion'):
            self.assertIn(marker, raw)
        # Both queues must actually have been enabled by the original driver.
        self.assertEqual(raw.count(b'GPA=0xd200001c size=2 value=0x1'), 2)
        for marker in (b'Kernel panic', b'Guest execution stopped at time limit',
                       b'PCI INT A: no GSI', b'Run /sbin/init as init process'):
            self.assertNotIn(marker, raw)
        self.assertEqual(before, (digest(image), digest(kernel)))


if __name__ == '__main__':
    unittest.main()

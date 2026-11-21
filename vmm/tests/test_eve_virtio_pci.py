"""Original Eve PCI transport discovery; not virtio_gpu/DRM/desktop success."""
import hashlib
import json
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[2]


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


class EveVirtioPci(unittest.TestCase):
    def test_cli_scope(self):
        for args in ([], ['--probe'], ['--self-test'], ['--kernel', 'missing', '--gpu-probe']):
            p = subprocess.run([str(ROOT/'vmm/build/cros-box.exe'), '--virtio-gpu-probe', *args],
                               capture_output=True, timeout=5)
            self.assertEqual(p.returncode, 2)
            self.assertIn(b'VirtIO GPU probe requires a kernel boot', p.stderr)

    def test_original_transport_discovery(self):
        r = json.loads((ROOT/'docs/eve-candidate-evidence.json').read_text())
        image = ROOT/'images'/r['image']
        kernel = ROOT/r['kernels']['KERN-A']['file']
        before = (digest(image), digest(kernel))
        self.assertEqual(before, (r['image_sha256'], r['kernels']['KERN-A']['sha256']))
        original = r['probe']['command']
        command = [str(ROOT/'vmm/build/cros-box.exe'), '--kernel', str(kernel), '--disk', str(image),
                   '--append', original[original.index('--append')+1], '--amd-conservative-cpu',
                   '--virtio-gpu-probe', '--run-seconds', '20']
        p = subprocess.run(command, capture_output=True, timeout=35, cwd=ROOT)
        raw = p.stdout+p.stderr
        (ROOT/'logs/eve-virtio-pci-probe.log').write_bytes(raw)
        evidence = dict(scope=__doc__, command=command, exit_code=p.returncode,
                        image_sha256=before[0], kernel_sha256=before[1],
                        executable_sha256=digest(ROOT/'vmm/build/cros-box.exe'),
                        log_sha256=hashlib.sha256(raw).hexdigest())
        (ROOT/'logs/eve-virtio-pci-probe.json').write_text(json.dumps(evidence, indent=2)+'\n')
        self.assertEqual(p.returncode, 0, raw[-5000:])
        self.assertNotIn(b'PCI INT A: no GSI', raw)
        self.assertNotIn(b"can't derive routing for PCI INT A", raw)
        for marker in (b'pci 0000:00:03.0: [1af4:1050]', b'attach allowed to drvr virtio-pci',
                       b'VirtIO GPU MMIO write GPA=0xd2000014 size=1 value=0x0',
                       b'VirtIO GPU MMIO write GPA=0xd2000014 size=1 value=0x1',
                       b'Run /init as init process', b'No monitor available, running headless!',
                       b'Guest execution stopped at time limit'):
            self.assertIn(marker, raw)
        for marker in (b'Kernel panic', b'MMIO emulation failed', b'unsupported command queue='):
            self.assertNotIn(marker, raw)
        # Negative observations, not desired permanent hardware behavior:
        evidence['pci_int_a_no_gsi'] = b'PCI INT A: no GSI' in raw
        evidence['driver_ok_observed'] = b'GPA=0xd2000014 size=1 value=0xf' in raw
        (ROOT/'logs/eve-virtio-pci-probe.json').write_text(json.dumps(evidence, indent=2)+'\n')
        self.assertEqual(before, (digest(image), digest(kernel)))


if __name__ == '__main__':
    unittest.main()

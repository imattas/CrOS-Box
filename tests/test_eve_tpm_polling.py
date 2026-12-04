"""Installed Eve kernel Cr50 probe on read-only recovery ROOT-A; not normal startup."""
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


class EveTpmPolling(unittest.TestCase):
    def test_scope(self):
        for args in ([], ['--probe'], ['--self-test'], ['--kernel', 'missing'],
                     ['--picasso-bootblock', 'missing', '--tpm-state', 'missing']):
            p = subprocess.run([str(ROOT/'build/cros-box.exe'), '--tpm-polling', *args],
                               capture_output=True, timeout=5)
            self.assertEqual(p.returncode, 2)
            self.assertIn(b'TPM polling profile requires a kernel and explicit TPM state', p.stderr)

    def test_original_driver_and_persistent_reopen(self):
        r = json.loads((ROOT/'docs/eve-candidate-evidence.json').read_text())
        image = ROOT/'images'/r['image']
        kernel = ROOT/r['kernels']['KERN-B']['file']
        before = (digest(image), digest(kernel))
        self.assertEqual(before, (r['image_sha256'], r['kernels']['KERN-B']['sha256']))
        # Exact original verity table with recovery KERN-A GUID as ROOT-A anchor.
        # STATE stays read-only. Startup errors are not a completed installation.
        saved = json.loads((ROOT/'docs/eve-installed-kernel-diagnostic.json').read_text())['command']
        append = saved[saved.index('--append')+1] + ' clocksource=acpi_pm'
        evidence = dict(scope=__doc__, image_sha256=before[0], kernel_sha256=before[1],
                        executable_sha256=digest(ROOT/'build/cros-box.exe'), runs=[])
        with tempfile.TemporaryDirectory(prefix='cros-eve-polling-') as tmp:
            state = Path(tmp)/'state.tpm'
            for phase, option in [('create', '--tpm-create'), ('reopen', '--tpm-state')]:
                command = [str(ROOT/'build/cros-box.exe'), '--kernel', str(kernel),
                           '--disk', str(image), '--append', append,
                           '--amd-conservative-cpu', '--virtio-gpu-probe',
                           '--tpm-polling', option, str(state),
                           '--tpm-os-handoff', '--run-seconds', '20']
                p = subprocess.run(command, capture_output=True, timeout=45, cwd=ROOT)
                raw = p.stdout+p.stderr
                (ROOT/'logs'/f'eve-tpm-polling-{phase}.log').write_bytes(raw)
                evidence['runs'].append(dict(phase=phase, command=command, exit_code=p.returncode,
                                            log_sha256=hashlib.sha256(raw).hexdigest()))
                (ROOT/'logs/eve-tpm-polling.json').write_text(json.dumps(evidence, indent=2)+'\n')
                self.assertEqual(p.returncode, 0, raw[-5000:])
                for marker in (b'No IRQ, will use 20ms delay for TPM ready',
                               b'cr50 TPM 2.0 (i2c 0x50 irq 0 id 0x28)',
                               b'clocksource: Switched to clocksource acpi_pm',
                               b'device-mapper: verity: sha256',
                               b'Run /sbin/init as init process', b'Guest execution stopped at time limit'):
                    self.assertIn(marker, raw)
                for marker in (b'Kernel panic', b'probe of i2c-GOOG0005:00 failed',
                               b'Timeout waiting for TPM ready', b'MMIO emulation failed'):
                    self.assertNotIn(marker, raw)
                self.assertNotIn(b'clocksource watchdog on CPU0', raw)
                self.assertNotIn(b'Marking TSC unstable', raw)
                self.assertGreater(state.stat().st_size, 0)
        self.assertEqual(before, (digest(image), digest(kernel)))


if __name__ == '__main__':
    unittest.main()

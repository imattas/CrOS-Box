"""Original Eve recovery integration, not installed-system or graphics success."""
import hashlib
import json
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[2]


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


class EveCpuPolicy(unittest.TestCase):
    def test_requires_kernel(self):
        for mode in ([], ['--probe'], ['--self-test'], ['--picasso-bootblock', 'missing']):
            with self.subTest(mode=mode):
                p = subprocess.run([str(ROOT/'vmm/build/cros-box.exe'),
                                    '--amd-conservative-cpu', *mode], capture_output=True, timeout=5)
                self.assertEqual(p.returncode, 2)
                self.assertIn(b'AMD conservative CPU requires a diagnostic kernel boot', p.stderr)

    def test_native_policy_and_faults(self):
        p = subprocess.run([str(ROOT/'vmm/build/whp-amd-contract-probe.exe')],
                           capture_output=True, timeout=10)
        self.assertEqual(p.returncode, 0, p.stdout+p.stderr)
        self.assertEqual(p.stdout.count(b' unhandled stop rip=0'), 12)
        self.assertEqual(p.stdout.count(b' GP stop rip=0'), 4)
        self.assertNotIn(b'WHP-returned=', p.stdout)
        (ROOT/'logs/eve-conservative-native.log').write_bytes(p.stdout+p.stderr)

    def test_original_recovery_with_architectural_faults(self):
        record = json.loads((ROOT/'docs/eve-candidate-evidence.json').read_text())
        kernel = ROOT/record['kernels']['KERN-A']['file']
        image = ROOT/'images'/record['image']
        self.assertEqual(digest(kernel), record['kernels']['KERN-A']['sha256'])
        self.assertEqual(digest(image), record['image_sha256'])
        saved = record['probe']['command']
        command = [str(ROOT/'vmm/build/cros-box.exe'), '--kernel', str(kernel),
                   '--disk', str(image), '--append', saved[saved.index('--append')+1],
                   '--run-seconds', '20']
        results = []
        cases = [('default', ['--trap-unhandled-msrs'], b'0xc0010140'),
                 ('filtered-stop', ['--amd-conservative-cpu', '--trap-unhandled-msrs'], b'0xc0010112'),
                 ('filtered-faults', ['--amd-conservative-cpu'], None)]
        for label, options, stop in cases:
            with self.subTest(case=label):
                cmd = command+options
                p = subprocess.run(cmd, cwd=ROOT, capture_output=True, timeout=30)
                raw = p.stdout+p.stderr
                log = ROOT/'logs'/('eve-policy-'+label+'.log');log.write_bytes(raw)
                results.append(dict(case=label, command=cmd, exit_code=p.returncode,
                                    log=str(log.relative_to(ROOT)), log_sha256=hashlib.sha256(raw).hexdigest()))
                if stop:
                    self.assertEqual(p.returncode, 1, raw[-4000:])
                    self.assertIn(b'Diagnostic unhandled MSR read '+stop, raw)
                    self.assertNotIn(b'Run /init as init process', raw)
                else:
                    self.assertEqual(p.returncode, 0, raw[-4000:])
                    self.assertIn(b'MSR diagnostics disabled (WHP architectural faults retained)', raw)
                    self.assertIn(b'nvme0n1: p1 p2 p3 p4 p5 p6 p7 p8 p9 p10 p11 p12', raw)
                    self.assertIn(b'Run /init as init process', raw)
                    self.assertIn(b'No monitor available, running headless!', raw)
                    self.assertIn(b'Guest execution stopped at time limit', raw)
                    self.assertNotIn(b'Kernel panic', raw)
                    self.assertNotIn(b'Diagnostic unhandled MSR', raw)
        self.assertEqual(digest(kernel), record['kernels']['KERN-A']['sha256'])
        self.assertEqual(digest(image), record['image_sha256'])
        report = dict(scope='Original Eve recovery only; no target, TPM state, GPU, or guest modifications',
                      image_sha256=record['image_sha256'], kernel_sha256=record['kernels']['KERN-A']['sha256'],
                      executable_sha256=digest(Path(command[0])), results=results)
        (ROOT/'logs/eve-policy-regression.json').write_text(json.dumps(report, indent=2)+'\n')


if __name__ == '__main__':
    unittest.main()

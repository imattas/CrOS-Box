"""Original Google driver reaches the explicit unknown-strap boundary under WHP."""
import json
from pathlib import Path
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]


class GpuProbeGuest(unittest.TestCase):
    def test_original_driver_stops_at_unknown_strap(self):
        prefix = ROOT / 'logs/gpu-probe-installed'
        result = subprocess.run([sys.executable, str(ROOT / 'vmm/tools/boot_installed_tpm.py'),
            '--verified-gpt', '--gpu-probe', '--seconds', '20', '--log-prefix', str(prefix)],
            cwd=ROOT, capture_output=True, timeout=45)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        log = Path(str(prefix)+'.log').read_bytes()
        self.assertIn(b'not a Gumboz hardware profile; NBIO strap unknown', log)
        self.assertIn(b'amdgpu 0000:00:03.0: enabling device', log)
        self.assertIn(b'initializing kernel modesetting (RAVEN 0x1002:0x15D8', log)
        self.assertIn(b'register mmio base: 0xD1000000', log)
        self.assertIn(b'GPU probe unsupported MMIO read GPA=0xd10034bc size=4', log)
        self.assertIn(b'MMIO emulation failed at GPA 0xd10034bc', log)
        self.assertNotIn(b'Guest execution stopped at time limit', log)
        cmd = json.loads(Path(str(prefix)+'-command.json').read_text())
        self.assertIn('--gpu-probe', cmd)
        append = cmd[cmd.index('--append')+1]
        self.assertNotIn('rdinit=', append)
        self.assertIn('root_hexdigest=', append)
        self.assertIn('init=/sbin/init', append)
        # The GPU fault happens before mounting root; the boot parameters do not
        # prove root mounted in this run. Existing separate tests cover that.

    def test_probe_requires_kernel(self):
        result = subprocess.run([str(ROOT / 'vmm/build/cros-box.exe'), '--gpu-probe', '--probe'],
                                capture_output=True, timeout=5)
        self.assertEqual(result.returncode, 2)
        self.assertIn(b'GPU probe requires diagnostic kernel boot', result.stderr)


if __name__ == '__main__':
    unittest.main()

"""Direct original-kernel MSR observation, never a successful boot assertion."""
import datetime
import hashlib
import json
import re
import struct
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[2]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


class LinkMsrStop(unittest.TestCase):
    def test_requires_kernel(self):
        for mode in ([], ['--probe'], ['--self-test'], ['--picasso-bootblock', 'missing']):
            with self.subTest(mode=mode):
                result = subprocess.run([str(ROOT / 'vmm/build/cros-box.exe'),
                                         '--trap-unhandled-msrs', *mode],
                                        capture_output=True, timeout=5)
                self.assertEqual(result.returncode, 2)
                self.assertIn(b'MSR diagnostic requires a kernel boot', result.stderr)

    def test_original_kernel_stops_at_hwcr_without_emulation(self):
        kernel = ROOT / 'images/link-kern-b-vmlinuz'
        expected = 'c774d88b666f65c9bb4e3076069eaddea70438cfaa1aee87c57cd5e67169e105'
        self.assertEqual(digest(kernel), expected)
        inventory = json.loads((ROOT / 'logs/link-stock-kernel-inventory.json').read_text())
        args = inventory['KERN-B']['args'].replace(
            'console= ', 'console=ttyS0,115200 earlyprintk=serial,ttyS0,115200,keep ')
        # No disk attachment: this diagnoses CPU initialization, not AHCI.
        command = [str(ROOT / 'vmm/build/cros-box.exe'), '--kernel', str(kernel),
                   '--append', args + ' nokaslr', '--run-seconds', '12',
                   '--trap-unhandled-msrs']
        result = subprocess.run(command, cwd=ROOT, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=30)
        log = ROOT / 'logs/link-msr-stop.log'
        log.write_bytes(result.stdout)
        report = {'scope': 'Direct MSR diagnostic; no emulation or storage integration',
                  'timestamp_utc': datetime.datetime.now(datetime.timezone.utc).isoformat(),
                  'command': command, 'exit_code': result.returncode,
                  'kernel_sha256': digest(kernel),
                  'executable_sha256': digest(Path(command[0])), 'log_sha256': digest(log),
                  'attachments': [], 'L1_L2_L3': 'not demonstrated'}
        (ROOT / 'logs/link-msr-stop.json').write_text(json.dumps(report, indent=2) + '\n')
        self.assertEqual(digest(kernel), expected)
        output = result.stdout.decode(errors='replace')
        samples = re.findall(r'Diagnostic CPUID leaf=([0-9a-f]{8}) eax=([0-9a-f]{8}) ebx=([0-9a-f]{8}) ecx=([0-9a-f]{8}) edx=([0-9a-f]{8})', output)
        self.assertEqual(len(samples), 5, output)
        cpuid = {int(row[0],16): [int(x,16) for x in row[1:]] for row in samples}
        self.assertEqual(set(cpuid), {0,1,0x80000000,0x80000001,0x80000007})
        vendor = struct.pack('<III', cpuid[0][1], cpuid[0][3], cpuid[0][2]).decode('ascii')
        self.assertEqual(vendor, 'AuthenticAMD')
        signature = cpuid[1][0]
        family = (signature >> 8) & 15
        if family == 15:
            family += (signature >> 20) & 255
        model = ((signature >> 4) & 15) | (((signature >> 16) & 15) << 4)
        self.assertEqual(signature, 0x00a60f12)  # Current diagnostic host, not a Link profile.
        self.assertGreaterEqual(cpuid[0x80000000][0], 0x80000007)
        self.assertTrue(cpuid[0x80000007][3] & 0x100)
        self.assertTrue(cpuid[0x80000001][2] & (1 << 9))  # Default OSVW remains advertised.
        report['same_vp_cpuid_at_msr_stop'] = {
            'vendor': vendor, 'signature': hex(signature), 'family': family,
            'model': model, 'stepping': signature & 15,
            'leaves': {hex(k): [hex(v) for v in values] for k, values in cpuid.items()},
            'scope': 'WHP query at the actual stopped VP, without CPUID overrides',
        }
        (ROOT / 'logs/link-msr-stop.json').write_text(json.dumps(report, indent=2) + '\n')
        self.assertEqual(result.returncode, 1, output)
        self.assertIn('Booting the kernel.', output)
        self.assertIn('Diagnostic unhandled MSR read 0xc0010015 at RIP 0xffffffff8154d8ab', output)
        self.assertIn('CPU RIP=ffffffff8154d8ab', output)
        self.assertNotIn('Guest execution stopped at time limit', output)
        self.assertNotIn('Firmware MSR read', output)


if __name__ == '__main__':
    unittest.main()

"""Compare the policy with actual WHP guest CPUID, not a copied Intel profile."""
import datetime
import hashlib
import json
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[2]


class NativeOsxsave(unittest.TestCase):
    def test_guest_transitions(self):
        command = [str(ROOT / 'vmm/build/whp-cpuid-state-probe.exe')]
        result = subprocess.run(command, cwd=ROOT, capture_output=True, timeout=15)
        raw = result.stdout + result.stderr
        log = ROOT / 'logs/whp-cpuid-state-probe.log'
        report = ROOT / 'logs/whp-cpuid-state-probe.json'
        report.unlink(missing_ok=True)
        log.write_bytes(raw)
        self.assertEqual(result.returncode, 0, raw.decode(errors='replace'))
        data = json.loads(result.stdout)
        samples = data['samples']
        self.assertEqual([s['cr4'] for s in samples], ['00000600', '00040600', '00000600'])
        for sample in samples:
            self.assertEqual(sample['modeled_ecx'], sample['guest'][2])
            self.assertEqual(sample['api'], sample['guest'])
            self.assertTrue(sample['equal'])
        self.assertEqual(int(samples[0]['guest'][2], 16) ^ int(samples[1]['guest'][2], 16), 1 << 27)
        self.assertEqual(samples[0]['guest'], samples[2]['guest'])
        data.update(command=command, exit_code=result.returncode,
                    timestamp_utc=datetime.datetime.now(datetime.timezone.utc).isoformat())
        paths = ['vmm/tools/whp_cpuid_state_probe.c', 'vmm/include/cpuid_osxsave.h',
                 'vmm/build/whp-cpuid-state-probe.exe', 'logs/whp-cpuid-state-probe.log']
        data['artifacts'] = {p: hashlib.sha256((ROOT / p).read_bytes()).hexdigest() for p in paths}
        report.write_text(json.dumps(data, indent=2) + '\n')


if __name__ == '__main__':
    unittest.main()

"""Original bootblock timestamp transport; not a complete clock or boot profile."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import struct
import unittest

ROOT = Path(__file__).resolve().parents[2]
SHA = '3867f2efe74abf5b252885955cc8f62e877085bc07d65f7545e4872cf3c05c90'


class LinkFirmwareTsc(unittest.TestCase):
    def test_original_timestamp_reaches_scratchpads(self):
        image = ROOT / 'images/link-stock-ap.bin'
        digest = lambda path: hashlib.sha256(path.read_bytes()).hexdigest()
        self.assertEqual(digest(image), SHA)
        command = [str(ROOT / 'vmm/build/link-firmware-cpu.exe'), str(image)]
        report = ROOT / 'logs/link-firmware-tsc.json'
        report.unlink(missing_ok=True)
        result = subprocess.run(command, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=10, cwd=ROOT)
        (ROOT / 'logs/link-firmware-tsc.log').write_bytes(result.stdout)
        self.assertEqual(digest(image), SHA)
        output = result.stdout.decode(errors='replace')
        self.assertEqual(result.returncode, 3, output)
        samples = re.findall(r'RDTSC elapsed_ns=(\d+) ticks=(\d+) ratio=(\d+)', output)
        self.assertEqual(len(samples), 1, output)
        ns, ticks, ratio = map(int, samples[0])
        self.assertEqual(ratio, 18)
        self.assertEqual(ticks, (ns * 18 // 10) & ((1 << 64) - 1))
        stored = re.search(r'SCRATCH address=([0-9a-f]+) host=([0-9a-f]+) sata=([0-9a-f]+)', output)
        self.assertIsNotNone(stored, output)
        address, low, high = (int(v, 16) for v in stored.groups())
        self.assertEqual(address, 0x8000fad0)
        self.assertEqual((high << 32) | low, ticks)
        self.assertIn('GCS read=00000c00', output)
        self.assertIn('GCS write=00000c00 accepted', output)
        self.assertIn('FDOC write=00001000 accepted', output)
        image_bytes = image.read_bytes()
        component_base = (struct.unpack_from('<I', image_bytes, 0x14)[0] & 255) << 4
        component = struct.unpack_from('<I', image_bytes, component_base)[0]
        self.assertIn(f'FDOD read={component:08x}', output)
        self.assertIn(f'SSFC_CLOCK write={0xf8 | ((component >> 24) & 7):02x} accepted', output)
        self.assertIn('SSFC_CLOCK read=f8', output)
        self.assertIn('SSFC_CLOCK write=f9 accepted', output)
        self.assertIn('SW_CLOCK selector=1 nominal_hz=33000000 ordinary_read_hz=20000000', output)
        self.assertIn('RTC_CONFIG write=00000004 accepted', output)
        self.assertIn('RTC_CONFIG value=00000004', output)
        self.assertIn('GCS value=00000c00 LPC_POST80=10 valid=1 PCI_POST80_valid=0', output)
        self.assertIn('RCBA value=fed1c001', output)
        self.assertIn('CPUID leaf=00000001 subleaf=0000001b CR4=00000200 accepted=1', output)
        self.assertIn('CPUID result=000306a9:00100800:77bae3ff:bfebfbff', output)
        self.assertIn('RDMSR index=00000194 accepted=0', output)
        self.assertIn('Stopped result=1 physical=fffffb38', output)
        self.assertIn('BIOS_CNTL read=20', output)
        rom = re.search(r'ROM bios_control=([0-9a-f]+) demand=(\d+) prefetch=(\d+) hits=(\d+)', output)
        self.assertIsNotNone(rom, output)
        self.assertEqual(int(rom[1], 16), 0x28)
        self.assertGreater(int(rom[2]), 0)
        self.assertGreater(int(rom[3]), 0)
        self.assertGreater(int(rom[4]), 0)
        self.assertIn('CPU_unchanged=1', output)
        self.assertEqual(re.findall(r'POST=([0-9a-f]+)', output), ['01', '10'])
        report.write_text(json.dumps({
            'scope': 'Original bootblock RDTSC to scratchpad transport; no stage handoff',
            'command': command, 'exit_code': result.returncode,
            'image_sha256': SHA, 'executable_sha256': digest(Path(command[0])),
            'log_sha256': hashlib.sha256(result.stdout).hexdigest(),
            'nominal_ratio': ratio, 'elapsed_ns': ns, 'ticks': ticks,
            'rcba': 'fed1c001', 'rtc_config': '00000004', 'unsupported_instruction': 'RDMSR 194h',
            'stopped_at': 'fffffb38', 'stop_result': 1,
            'ssfc_high_byte': 'f9', 'nominal_sw_clock_hz': 33000000,
            'ordinary_read_clock_hz': 20000000,
            'fdoc': '00001000', 'fdod': f'{component:08x}',
            'guest_frequency_selector': (component >> 24) & 7,
            'gcs': '00000c00', 'gcs_profile': 'SPI boot, low No Reboot strap; see link-gcs-inventory.json',
            'bios_control': rom[1], 'demand_fills': int(rom[2]),
            'prefetch_fills': int(rom[3]), 'cache_hits': int(rom[4]),
            'clock_choice': 'Nominal 1.8 GHz inferred from published Link calibration, not a physical MSR dump',
        }, indent=2) + '\n')


if __name__ == '__main__':
    unittest.main()

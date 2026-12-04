"""Pinned upstream signature routines on Windows; not firmware boot enforcement."""
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from inspect_installed import gpt, read_at


class NativeVboot(unittest.TestCase):
    def test_missing_verifier_input_is_operational_error_not_signature_rejection(self):
        exe = ROOT / 'build/vboot-chain-verify.exe'
        with tempfile.TemporaryDirectory() as directory:
            paths = [Path(directory) / name for name in ('root', 'vblock', 'body', 'kernel')]
            for path in paths[:3]:
                path.write_bytes(b'input')
            # A failed input read must not look like a cryptographic rejection.
            p = subprocess.run([str(exe), *map(str, paths)], capture_output=True, timeout=10)
            self.assertEqual(p.returncode, 2, (p.stdout + p.stderr).decode(errors='replace'))

            recovery_key = Path(directory) / 'recovery-key'
            recovery_key.write_bytes(b'input')
            p = subprocess.run([str(exe), '--recovery', str(recovery_key),
                                str(Path(directory) / 'missing-kernel')],
                               capture_output=True, timeout=10)
            self.assertEqual(p.returncode, 2, (p.stdout + p.stderr).decode(errors='replace'))

    def test_original_recovery_kernel_uses_gbb_recovery_key(self):
        exe = ROOT / 'build/vboot-chain-verify.exe'
        ap = (ROOT / 'images/gumboz-stock-ap.bin').read_bytes()
        matches = []
        start = 0
        while (start := ap.find(b'__FMAP__', start)) >= 0:
            if (start + 56 <= len(ap) and ap[start + 8:start + 10] == b'\x01\x01'
                    and struct.unpack_from('<QI', ap, start + 10) == (0xff000000, len(ap))
                    and ap[start + 22:start + 54].split(b'\0')[0] == b'FLASH'):
                matches.append(start)
            start += 8
        self.assertEqual(len(matches), 1)
        fmap = matches[0]
        count = struct.unpack_from('<H', ap, fmap + 54)[0]
        areas = {}
        for i in range(count):
            offset, size, name, _ = struct.unpack_from('<II32sH', ap, fmap + 56 + i * 42)
            areas[name.split(b'\0')[0].decode()] = ap[offset:offset + size]
        gbb = areas['GBB']
        recovery_offset, recovery_size = struct.unpack_from('<II', gbb, 40)
        recovery_key = gbb[recovery_offset:recovery_offset + recovery_size]
        source = ROOT / 'images/chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin'
        with source.open('rb') as f:
            kern = next(p for p in gpt(f, source.stat().st_size, 1) if p['name'] == 'KERN-A')
            kernel_size = min(kern['sectors'] * 512, 64 * 1024 * 1024)
            kernel = read_at(f, kern['start'] * 512, kernel_size)

        with tempfile.TemporaryDirectory() as directory:
            key_path = Path(directory) / 'recovery-key'
            kernel_path = Path(directory) / 'kernel'
            key_path.write_bytes(recovery_key)
            kernel_path.write_bytes(kernel)
            valid = subprocess.run([str(exe), '--recovery', str(key_path), str(kernel_path)],
                                   capture_output=True, timeout=10)
            self.assertEqual(valid.returncode, 0, (valid.stdout + valid.stderr).decode(errors='replace'))
            damaged = bytearray(kernel)
            damaged[112] ^= 1
            kernel_path.write_bytes(damaged)
            rejected = subprocess.run([str(exe), '--recovery', str(key_path), str(kernel_path)],
                                      capture_output=True, timeout=10)
            self.assertEqual(rejected.returncode, 1, (rejected.stdout + rejected.stderr).decode(errors='replace'))

    def test_real_chain_and_rejection_cases(self):
        exe = ROOT / 'build/vboot-chain-verify.exe'
        self.assertTrue(exe.is_file(), 'Build the native upstream verification harness first')
        ap = (ROOT / 'images/gumboz-stock-ap.bin').read_bytes()
        # Firmware code also contains the signature as a string literal. Locate
        # the actual header by the pinned image's version/base/size/name fields.
        candidates = []
        start = 0
        while (start := ap.find(b'__FMAP__', start)) >= 0:
            if (start + 56 <= len(ap) and ap[start + 8:start + 10] == b'\x01\x01'
                    and struct.unpack_from('<QI', ap, start + 10) == (0xff000000, len(ap))
                    and ap[start + 22:start + 54].split(b'\0')[0] == b'FLASH'):
                candidates.append(start)
            start += 8
        self.assertEqual(len(candidates), 1)
        fmap = candidates[0]
        count = struct.unpack_from('<H', ap, fmap + 54)[0]
        areas = {}
        for i in range(count):
            offset, size, name, _ = struct.unpack_from('<II32sH', ap, fmap + 56 + i * 42)
            self.assertLessEqual(offset + size, len(ap))
            areas[name.split(b'\0')[0].decode()] = ap[offset:offset + size]
        gbb = areas['GBB']
        root_offset, root_size = struct.unpack_from('<II', gbb, 24)
        recovery_offset, recovery_size = struct.unpack_from('<II', gbb, 40)
        root = gbb[root_offset:root_offset + root_size]
        wrong = gbb[recovery_offset:recovery_offset + recovery_size]
        disk = ROOT / 'images/cros-box-installed.img'
        with disk.open('rb') as f:
            a = next(p for p in gpt(f, disk.stat().st_size, 1) if p['name'] == 'KERN-A')
            kernel = read_at(f, a['start'] * 512, a['sectors'] * 512)
        def altered(data, offset):
            result = bytearray(data); result[offset] ^= 1
            return bytes(result)
        keyblock_size = struct.unpack_from('<I', kernel, 16)[0]
        fw_keyblock_size = struct.unpack_from('<I', areas['VBLOCK_A'], 16)[0]
        cases = [
            ('valid-A', root, areas['VBLOCK_A'], areas['FW_MAIN_A'], kernel, True),
            ('valid-B', root, areas['VBLOCK_B'], areas['FW_MAIN_B'], kernel, True),
            ('wrong-root', wrong, areas['VBLOCK_A'], areas['FW_MAIN_A'], kernel, False),
            ('firmware-body', root, areas['VBLOCK_A'], altered(areas['FW_MAIN_A'], 128), kernel, False),
            ('firmware-keyblock', root, altered(areas['VBLOCK_A'], 112), areas['FW_MAIN_A'], kernel, False),
            ('firmware-preamble', root, altered(areas['VBLOCK_A'], fw_keyblock_size + 40), areas['FW_MAIN_A'], kernel, False),
            ('kernel-body', root, areas['VBLOCK_A'], areas['FW_MAIN_A'], altered(kernel, 0x10080), False),
            ('kernel-preamble', root, areas['VBLOCK_A'], areas['FW_MAIN_A'], altered(kernel, keyblock_size + 40), False),
            ('kernel-keyblock', root, areas['VBLOCK_A'], areas['FW_MAIN_A'], altered(kernel, 112), False),
            ('truncated-kernel', root, areas['VBLOCK_A'], areas['FW_MAIN_A'], kernel[:64], False),
            ('truncated-firmware', root, areas['VBLOCK_A'][:64], areas['FW_MAIN_A'], kernel, False),
            *[(f'truncated-root-{size}', root[:size], areas['VBLOCK_A'], areas['FW_MAIN_A'], kernel, False)
              for size in (1, 8, 31)],
        ]
        results = []
        with tempfile.TemporaryDirectory() as directory:
            paths = [Path(directory) / name for name in ('root', 'vblock', 'body', 'kernel')]
            for name, key, block, body, kern, valid in cases:
                with self.subTest(name=name):
                    for path, data in zip(paths, (key, block, body, kern)): path.write_bytes(data)
                    p = subprocess.run([str(exe), *map(str, paths)], capture_output=True, timeout=10)
                    results.append({'case': name, 'returncode': p.returncode,
                                    'output': (p.stdout + p.stderr).decode(errors='replace')})
                    self.assertEqual(p.returncode, 0 if valid else 1, results[-1])
        (ROOT / 'logs/native-signature-cases.json').write_text(json.dumps(results, indent=2) + '\n')


if __name__ == '__main__': unittest.main()

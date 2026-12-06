"""Pinned upstream signature routines on Windows; not firmware boot enforcement."""
import json
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from inspect_installed import gpt, read_at
import select_boot_kernel as selector


class NativeVboot(unittest.TestCase):
    def test_latest_atlas_slot_b_chain_and_tamper_rejection(self):
        """Verify Beta Atlas slot B against its paired AP trust data.

        This is an offline signature check using public image contents. It does
        not execute firmware or enforce vboot policy/rollback state.
        """
        exe = ROOT / 'build/vboot-chain-verify.exe'
        self.assertTrue(exe.is_file(), 'Build the native upstream verification harness first')
        image = ROOT / 'images/all-board-recoveries/atlas/chromeos_16883.23.0_atlas_recovery_beta-channel_AtlasMPKeys-v10.bin'
        ap_path = ROOT / 'images/all-board-recovery-firmware/atlas-beta-16883.23/atlas/ap.bin'
        self.assertEqual(hashlib.sha256(image.read_bytes()).hexdigest(),
                         'e0e75d570f89858894c173022643968465974533c64363a01f2b2d8a6f759e19')
        ap = ap_path.read_bytes()
        self.assertEqual(hashlib.sha256(ap).hexdigest(),
                         '0e6630195345cfa0221d5e2b7da89b844de42d619f38b5eaa2faa1902aad3804')

        # Identify the complete-flash FMAP, not an embedded copy of its magic
        # bytes in firmware strings. Require one unique matching map and check
        # every area before slicing it.
        candidates = []
        start = 0
        while (start := ap.find(b'__FMAP__', start)) >= 0:
            if (start + 56 <= len(ap) and ap[start + 8:start + 10] == b'\x01\x01'
                    and struct.unpack_from('<QI', ap, start + 10) == (0xff000000, len(ap))
                    and ap[start + 22:start + 54].split(b'\0')[0] == b'FLASH'):
                candidates.append(start)
            start += 8
        self.assertEqual(len(candidates), 1, 'Expected one matching full-flash FMAP')
        fmap = candidates[0]
        count = struct.unpack_from('<H', ap, fmap + 54)[0]
        descriptor_table_end = fmap + 56 + count * 42
        self.assertLessEqual(descriptor_table_end, len(ap),
                             'FMAP area descriptor table outside AP image')
        areas = {}
        for i in range(count):
            offset, size, raw_name, _ = struct.unpack_from('<II32sH', ap, fmap + 56 + i * 42)
            self.assertLessEqual(offset + size, len(ap), 'FMAP area outside AP image')
            name = raw_name.split(b'\0')[0].decode('ascii')
            self.assertNotIn(name, areas, f'Duplicate FMAP area: {name}')
            areas[name] = ap[offset:offset + size]
        for required in ('GBB', 'VBLOCK_B', 'FW_MAIN_B'):
            self.assertIn(required, areas)

        gbb = areas['GBB']
        root_offset, root_size = struct.unpack_from('<II', gbb, 24)
        self.assertGreater(root_size, 0)
        self.assertLessEqual(root_offset + root_size, len(gbb), 'GBB root key outside area')
        root = gbb[root_offset:root_offset + root_size]
        with image.open('rb') as stream:
            entries = gpt(stream, image.stat().st_size, 1)
            kernels = [p for p in entries if p['name'] == 'KERN-B']
            self.assertEqual(len(kernels), 1)
            kernel_entry = kernels[0]
            self.assertEqual(kernel_entry['index'], 4, 'Atlas expected KERN-B GPT index changed')
            kernel = read_at(stream, kernel_entry['start'] * 512, kernel_entry['sectors'] * 512)
        self.assertEqual(len(kernel), 16 * 1024 * 1024)
        self.assertEqual(hashlib.sha256(kernel).hexdigest(),
                         '47ef4234b6ed5c206918dbd1c72b980ce94a971efb559a69f1866fce2014846e')

        with tempfile.TemporaryDirectory() as directory:
            paths = [Path(directory) / name for name in ('root', 'vblock', 'body', 'kernel')]
            # KERN-B is verified through slot B's VBLOCK and firmware body,
            # whose signed kernel subkey authenticates the kernel partition.
            profile_inputs = selector.firmware_profile_inputs('atlas', 'B')
            self.assertEqual(profile_inputs, (root, areas['VBLOCK_B'], areas['FW_MAIN_B']))
            good_inputs = (*profile_inputs, kernel)
            for path, data in zip(paths, good_inputs):
                path.write_bytes(data)
            verified = subprocess.run([str(exe), *map(str, paths)], capture_output=True, timeout=10)
            self.assertEqual(verified.returncode, 0,
                             (verified.stdout + verified.stderr).decode(errors='replace'))

            damaged_kernel = bytearray(kernel)
            damaged_kernel[0x10080] ^= 1
            paths[3].write_bytes(damaged_kernel)
            rejected = subprocess.run([str(exe), *map(str, paths)], capture_output=True, timeout=10)
            self.assertEqual(rejected.returncode, 1,
                             (rejected.stdout + rejected.stderr).decode(errors='replace'))

    def test_gumboz_and_atlas_trust_bundles_reject_cross_board_kernels(self):
        """A board's pinned AP key must not authenticate the other board's KERN."""
        exe = ROOT / 'build/vboot-chain-verify.exe'
        atlas_image = ROOT / 'images/all-board-recoveries/atlas/chromeos_16883.23.0_atlas_recovery_beta-channel_AtlasMPKeys-v10.bin'
        gumboz_disk = ROOT / 'images/cros-box-zork-16883.23-beta-install.img'
        kernels = {}
        for label, path, partition_name in (
            ('atlas_b', atlas_image, 'KERN-B'),
            ('gumboz_a', gumboz_disk, 'KERN-A'),
        ):
            with path.open('rb') as stream:
                rows = [row for row in gpt(stream, path.stat().st_size, 1)
                        if row['name'] == partition_name]
                self.assertEqual(len(rows), 1)
                row = rows[0]
                kernels[label] = read_at(stream, row['start'] * 512, row['sectors'] * 512)

        bundles = {
            'gumboz_a': selector.firmware_profile_inputs('gumboz', 'A'),
            'atlas_b': selector.firmware_profile_inputs('atlas', 'B'),
        }
        cases = (
            ('Gumboz trust data against Atlas KERN-B', bundles['gumboz_a'], kernels['atlas_b']),
            ('Atlas trust data against Gumboz KERN-A', bundles['atlas_b'], kernels['gumboz_a']),
        )
        with tempfile.TemporaryDirectory() as directory:
            paths = [Path(directory) / name for name in ('root', 'vblock', 'body', 'kernel')]
            for label, bundle, kernel in cases:
                with self.subTest(label=label):
                    for path, data in zip(paths, (*bundle, kernel)):
                        path.write_bytes(data)
                    result = subprocess.run([str(exe), *map(str, paths)],
                                            capture_output=True, timeout=10)
                    self.assertEqual(result.returncode, 1,
                                     (result.stdout + result.stderr).decode(errors='replace'))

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

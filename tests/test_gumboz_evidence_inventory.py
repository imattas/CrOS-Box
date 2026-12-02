"""Offline evidence bookkeeping tests; no hardware semantics are asserted."""
import hashlib
import json
from pathlib import Path
import sys
import subprocess
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from inventory_gumboz_evidence import inventory


class InventoryTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        (self.root / 'source').write_bytes(b'published source')
        self.profile = {
            'sources': {'reference': {
                'url': 'https://example.invalid/reference',
                'local_file': 'source',
                'sha256': hashlib.sha256(b'published source').hexdigest()}},
            'unresolved_exact_profile': {'gpu_nbio_strap0': None},
            'conditional_rom_inference': {'candidate': 'not-an-observation'},
        }

    def test_matching_hash_does_not_establish_hardware(self):
        before = json.dumps(self.profile, sort_keys=True)
        result = inventory(self.root, self.profile)
        self.assertTrue(result['artifact_integrity_ok'])
        self.assertFalse(result['executable_profile_authorized'])
        self.assertEqual(result['unknown_profile_fields'], ['gpu_nbio_strap0'])
        self.assertEqual(json.dumps(self.profile, sort_keys=True), before)

    def test_mismatch_and_missing_are_distinct(self):
        (self.root / 'source').write_bytes(b'changed')
        result = inventory(self.root, self.profile)
        self.assertFalse(result['artifact_integrity_ok'])
        self.assertEqual(result['artifacts'][0]['status'], 'hash_mismatch')
        (self.root / 'source').unlink()
        self.assertEqual(inventory(self.root, self.profile)['artifacts'][0]['status'], 'missing')

    def test_archive_is_verified_separately(self):
        self.profile['sources']['reference'].update(archive_file='absent', archive_sha256='0' * 64)
        result = inventory(self.root, self.profile)
        self.assertEqual([x['status'] for x in result['artifacts']], ['verified', 'missing'])
        self.assertFalse(result['artifact_integrity_ok'])

    def test_no_promotion_when_values_are_filled(self):
        self.profile['unresolved_exact_profile']['gpu_nbio_strap0'] = '0x12345678'
        self.assertFalse(inventory(self.root, self.profile)['executable_profile_authorized'])

    def test_invalid_manifest_and_paths_rejected(self):
        for path in ('../outside', str(self.root / 'source')):
            self.profile['sources']['reference']['local_file'] = path
            with self.assertRaises(ValueError):
                inventory(self.root, self.profile)
        self.profile['sources']['reference']['local_file'] = 'source'
        self.profile['sources']['reference']['sha256'] = 'not a digest'
        with self.assertRaises(ValueError):
            inventory(self.root, self.profile)
        with self.assertRaises(ValueError):
            inventory(self.root, {})

    def test_cli_exit_codes_and_reproducible_report(self):
        manifest = self.root / 'profile.json'
        manifest.write_text(json.dumps(self.profile), encoding='utf-8')
        command = [sys.executable, str(Path(__file__).resolve().parents[1] /
                   'tools/inventory_gumboz_evidence.py'), '--root', str(self.root),
                   '--profile', str(manifest)]
        first = subprocess.run(command, capture_output=True, text=True)
        self.assertEqual(first.returncode, 0, first.stderr)
        self.assertEqual(first.stdout, subprocess.run(command, capture_output=True, text=True).stdout)
        self.assertEqual(json.loads(first.stdout)['profile_sha256'],
                         hashlib.sha256(manifest.read_bytes()).hexdigest())
        (self.root / 'source').unlink()
        self.assertEqual(subprocess.run(command, capture_output=True).returncode, 1)
        manifest.write_text('{broken', encoding='utf-8')
        invalid = subprocess.run(command, capture_output=True, text=True)
        self.assertEqual(invalid.returncode, 2)
        self.assertEqual(invalid.stdout, '')


if __name__ == '__main__':
    unittest.main()

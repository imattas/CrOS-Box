import json
import importlib.util
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    'coral_gpu_identity_evidence',
    ROOT / 'tools' / 'validate_coral_gpu_identity_evidence.py',
)
VALIDATOR = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(VALIDATOR)
BUNDLE = ROOT / 'docs' / 'coral-santa-gpu-identity-evidence.json'


class CoralGpuIdentityEvidenceTests(unittest.TestCase):
    def test_public_sources_record_topology_but_leave_product_identity_unresolved(self):
        evidence = json.loads(BUNDLE.read_text(encoding='utf-8'))
        result = VALIDATOR.validate_evidence(evidence)

        self.assertFalse(result['profile_eligible'])
        self.assertIsNone(evidence['gpu_pci_identity']['vendor_device_id'])
        self.assertIsNone(evidence['gpu_pci_identity']['subsystem_vendor_device_id'])
        self.assertEqual(evidence['platform_topology']['gpu_function'], '00:02.0')
        self.assertTrue(evidence['conditional_cpu_gpu_ids'])

    def test_family_or_conditional_identity_cannot_fill_missing_product_evidence(self):
        evidence = json.loads(BUNDLE.read_text(encoding='utf-8'))
        evidence['gpu_pci_identity']['vendor_device_id'] = '8086:5A85'

        with self.assertRaisesRegex(ValueError, 'product-specific evidence'):
            VALIDATOR.validate_evidence(evidence)

    def test_unpinned_coreboot_reference_is_rejected(self):
        evidence = json.loads(BUNDLE.read_text(encoding='utf-8'))
        evidence['sources'][1]['url'] = 'https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/HEAD/src/mainboard/google/reef/variants/coral/devicetree.cb'

        with self.assertRaisesRegex(ValueError, 'pinned coreboot commit'):
            VALIDATOR.validate_evidence(evidence)


if __name__ == '__main__':
    unittest.main()

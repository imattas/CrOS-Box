import importlib.util
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "i915_candidate_audit", ROOT / "tools" / "audit_i915_candidate.py"
)
AUDIT = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(AUDIT)


class CoralCandidateAuditTests(unittest.TestCase):
    def test_original_coral_image_is_hashed_and_not_promoted_to_a_gpu_identity(self):
        image = ROOT / (
            "images/chromeos_15886.44.0_coral_recovery_stable-channel_mp-v23.bin"
        )
        if not image.is_file():
            self.fail(f"required original recovery image missing: {image}")

        result = AUDIT.inspect_candidate(image, "coral")

        self.assertEqual(
            result["image"]["sha256"],
            "1749edc904b35140071ef0c7a86559dadc726c12caa9f7c15eaaccfb513f5fc1",
        )
        self.assertEqual(
            result["partitions"]["KERN-A"]["sha256"],
            "60f4f0f9c5ca84a55391604c7ee3a980c0c7f7ccc8805f5f828f445e2d823f4d",
        )
        self.assertEqual(
            result["partitions"]["ROOT-A"]["sha256"],
            "3b686b650327f7d62d49abe1d7656e884662fc26b8b86741bdec6abf011d6569",
        )
        self.assertEqual(
            result["kernel"]["sha256"],
            "0e3980995f715556c3d0f3a977a1f09446a404c96b55f8328168b174965b0b1c",
        )
        self.assertIn("i915.modeset=1", result["kernel"]["commandline"])
        self.assertEqual(result["kernel"]["config"]["full_config_status"], "not packaged")
        self.assertFalse(result["kernel"]["config"]["embedded_ikconfig_marker_found"])
        self.assertIn(
            "kernel/drivers/gpu/drm/i915/i915.ko",
            result["kernel"]["config"]["i915_builtin_entries"],
        )
        renderer = result["root_a"]["renderer"][0]
        self.assertEqual(renderer["path"], "/usr/lib64/dri/i965_dri.so")
        self.assertEqual(renderer["bytes"], 12228040)
        self.assertEqual(
            renderer["sha256"],
            "c4e24cacfa99be47a63b2da11252a91e6ab9cf628b46029a008f09da8e64e4e0",
        )
        firmware = {item["name"]: item["present"]
                    for item in result["root_a"]["i915_firmware_metadata"]}
        self.assertTrue(firmware["i915/bxt_dmc_ver1_07.bin"])
        self.assertTrue(firmware["i915/bxt_guc_62.0.0.bin"])
        self.assertFalse(firmware["i915/bxt_huc_2.0.0.bin"])
        self.assertEqual(
            result["firmware_candidate"]["sha256"],
            "be7a21f9ad0e788726662abffb79436024f4bb9f0c5c0d1409eb0ce3ed3c6af5",
        )
        self.assertEqual(result["initramfs"]["gpu_module_paths"], [])
        self.assertEqual(result["initramfs"]["firmware_paths"], [])
        self.assertEqual(result["gpu_pci_identity"]["status"], "unresolved")
        self.assertEqual(result["guest_run"]["status"], "not attempted")

    def test_wrong_board_image_is_rejected_before_candidate_assessment(self):
        image = ROOT / "images/chromeos_15886.44.0_coral_recovery_stable-channel_mp-v23.bin"
        if not image.is_file():
            self.fail(f"required original recovery image missing: {image}")

        with self.assertRaisesRegex(ValueError, "does not match board image index"):
            AUDIT.inspect_candidate(image, "nautilus")


if __name__ == "__main__":
    unittest.main()

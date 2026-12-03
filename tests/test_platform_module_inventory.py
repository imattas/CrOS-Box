import importlib.util
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "inventory_platform_modules", ROOT / "tools" / "inventory_platform_modules.py"
)
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class PlatformModuleInventoryTests(unittest.TestCase):
    def test_separates_builtin_and_loadable_driver_evidence(self):
        result = MODULE.summarize_modules(
            ["kernel/drivers/ata/ahci.ko", "kernel/drivers/gpu/drm/i915/i915.ko"],
            [
                "kernel/drivers/nvme/host/nvme.ko: kernel/drivers/...",
                "kernel/drivers/net/wireless/iwlwifi/iwlwifi.ko: kernel/drivers/...",
                "kernel/drivers/char/tpm/tpm_tis.ko: kernel/drivers/...",
                "kernel/drivers/input/serio/i8042.ko: kernel/drivers/...",
            ],
        )
        self.assertIn("kernel/drivers/ata/ahci.ko", result["built_in"]["storage"])
        self.assertIn("kernel/drivers/nvme/host/nvme.ko", result["modules"]["storage"])
        self.assertIn("kernel/drivers/net/wireless/iwlwifi/iwlwifi.ko", result["modules"]["network"])
        self.assertIn("kernel/drivers/char/tpm/tpm_tis.ko", result["modules"]["security_ec"])
        self.assertIn("kernel/drivers/input/serio/i8042.ko", result["modules"]["input"])
        self.assertEqual(result["evidence_kind"], "packaged module metadata only")

    def test_does_not_invent_support_for_unmatched_entries(self):
        result = MODULE.summarize_modules(
            ["kernel/drivers/char/random.ko"],
            ["kernel/drivers/misc/example.ko: kernel/drivers/char/random.ko"],
        )
        self.assertTrue(all(not paths for paths in result["built_in"].values()))
        self.assertTrue(all(not paths for paths in result["modules"].values()))


if __name__ == "__main__":
    unittest.main()

import sys
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from inventory_board_identity import collect_identities, summarize_images


class BoardIdentityInventoryTests(unittest.TestCase):
    def test_collects_deduplicated_identity_maps_and_ignores_other_fields(self):
        config = {
            "devices": [
                {"identity": {"frid": "Google_Nautilus", "platform-name": "Poppy",
                              "sku-id": 0, "ignored": "value"}},
                {"identity": {"frid": "Google_Nautilus", "platform-name": "Poppy",
                              "sku-id": 0}},
                {"identity": {"frid": "Google_Nautilus", "platform-name": "Poppy"}},
            ]
        }
        self.assertEqual(collect_identities(config), [
            {"frid": "Google_Nautilus", "platform-name": "Poppy", "sku-id": 0},
            {"frid": "Google_Nautilus", "platform-name": "Poppy"},
        ])

    def test_no_identity_returns_empty_list(self):
        self.assertEqual(collect_identities({"name": "board", "devices": []}), [])

    def test_coverage_counts_fallback_and_missing_config(self):
        images = [
            {"files": {"/usr/share/chromeos-config/yaml/config.yaml": {"status": "present"}},
             "identities": [{"frid": "Google_A", "sku-id": 0}, {"frid": "Google_A"}]},
            {"files": {"/usr/share/chromeos-config/yaml/config.yaml": {"status": "present"}},
             "identities": [{"platform-name": "Legacy"}]},
            {"files": {"/usr/share/chromeos-config/yaml/config.yaml": {"status": "missing"}}},
        ]
        self.assertEqual(summarize_images(images), {
            "config_yaml_present": 2,
            "config_yaml_missing": 1,
            "with_identity_maps": 2,
            "with_frid": 1,
            "with_sku_id": 1,
            "without_frid": 1,
            "without_sku_id": 1,
        })


if __name__ == "__main__":
    unittest.main()

import json
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
SCHEMA = json.loads((ROOT / "profiles/manifests/schema.json").read_text(encoding="utf-8"))
STATUSES = set(SCHEMA["allowed_statuses"])


class BoardManifestTests(unittest.TestCase):
    def test_all_supported_boards_have_required_fields_and_statuses(self):
        for path in sorted((ROOT / "boards").glob("*/board.json")):
            with self.subTest(board=path.parent.name):
                board = json.loads(path.read_text(encoding="utf-8"))
                for field in SCHEMA["required_board_fields"]:
                    self.assertIn(field, board)
                self.assertIn(board["evidence_status"], STATUSES)
                for section in ("cpu", "pci", "storage", "gpu", "ec", "tpm", "firmware"):
                    self.assertIn(board[section]["status"], STATUSES)

    def test_unresolved_graphics_or_firmware_has_explicit_contracts(self):
        for path in sorted((ROOT / "boards").glob("*/board.json")):
            board = json.loads(path.read_text(encoding="utf-8"))
            blocked = board["gpu"]["status"] == "evidence-blocked" or board["firmware"]["status"] == "evidence-blocked"
            if blocked:
                self.assertTrue(board["unsupported_contracts"], path.parent.name)

    def test_eve_virtio_packaging_boundary_is_recorded(self):
        board = json.loads((ROOT / "boards/eve/board.json").read_text(encoding="utf-8"))
        packaging = board["gpu"]["packaging"]
        self.assertEqual(packaging["kernel_config"], "CONFIG_DRM_VIRTIO_GPU=m")
        self.assertFalse(packaging["initramfs_module"])
        self.assertTrue(packaging["root_a_module"])

    def test_gumboz_manifest_names_the_latest_guest_image_with_evidence(self):
        board = json.loads((ROOT / "boards/gumboz/board.json").read_text(encoding="utf-8"))
        image = board["guest_image"]
        self.assertEqual(image["version"], "16883.23.0 beta")
        self.assertEqual(image["channel"], "beta-channel")
        self.assertEqual(
            image["hash"],
            "711a5ab6d7aa936294b8f24a4e4d0072c2d2f654bc3510cef036e6e8b0ad9aec",
        )
        self.assertIn("desktop-milestone.md", image["source"])


if __name__ == "__main__":
    unittest.main()

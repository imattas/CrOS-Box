import importlib.util
import json
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "index_recovery_firmware", ROOT / "tools" / "index_recovery_firmware.py"
)
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class RecoveryFirmwareIndexTests(unittest.TestCase):
    def setUp(self):
        self.manifest = {
            "scope": "read-only extraction",
            "board_count": 1,
            "completed": [
                {
                    "catalog_board": "board-a",
                    "platform_version": "1.2.3",
                    "recovery_sha256": "a" * 64,
                    "updater_sha256": "b" * 64,
                    "extracted": [
                        {
                            "board": "board-a-rev1",
                            "kind": "ap",
                            "member": "images/bios.bin",
                            "path": "C:\\private\\ap.bin",
                            "bytes": 1024,
                            "sha256": "c" * 64,
                        },
                        {
                            "board": "board-a-rev1",
                            "kind": "ec",
                            "member": "images/ec.bin",
                            "path": "C:\\private\\ec.bin",
                            "bytes": 512,
                            "sha256": "d" * 64,
                        },
                    ],
                }
            ],
            "errors": [],
        }

    def test_index_preserves_variant_and_source_identity_without_local_paths(self):
        index = MODULE.build_index(self.manifest)
        self.assertEqual(index["catalog_board_count"], 1)
        self.assertEqual(index["firmware_record_count"], 2)
        self.assertEqual(index["unique_sha256_count"], 2)
        self.assertEqual(
            [(item["board"], item["kind"]) for item in index["firmware"]],
            [("board-a-rev1", "ap"), ("board-a-rev1", "ec")],
        )
        self.assertEqual(index["firmware"][0]["recovery_sha256"], "a" * 64)
        self.assertNotIn("path", json.dumps(index))

    def test_rejects_malformed_firmware_hash(self):
        self.manifest["completed"][0]["extracted"][0]["sha256"] = "not-a-hash"
        with self.assertRaisesRegex(ValueError, "sha256"):
            MODULE.build_index(self.manifest)

    def test_rejects_duplicate_board_kind_in_one_release(self):
        self.manifest["completed"][0]["extracted"].append(
            dict(self.manifest["completed"][0]["extracted"][0])
        )
        with self.assertRaisesRegex(ValueError, "duplicate"):
            MODULE.build_index(self.manifest)


if __name__ == "__main__":
    unittest.main()

import hashlib
import io
import json
import sys
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from inventory_recovery_firmware import inventory_firmware_bundle


def firmware_bundle(host_path="images/ap.bin"):
    manifest = {
        "testboard": {
            "host": {
                "image": host_path,
                "versions": {"ro": "RO-1", "rw": "RW-2"},
                "keys": {"root": "root-fingerprint"},
            },
            "ec": {
                "image": "images/ec.bin",
                "versions": {"ro": "EC-1", "rw": "EC-2"},
            },
            "patches": {"rootkey": "keyset/rootkey.testboard"},
        }
    }
    stream = io.BytesIO()
    with zipfile.ZipFile(stream, "w") as archive:
        archive.writestr("manifest.json", json.dumps(manifest))
        archive.writestr("images/ap.bin", b"test-ap-firmware")
        archive.writestr("images/ec.bin", b"test-ec-firmware")
        archive.writestr("keyset/rootkey.testboard", b"test-key-metadata")
    return stream.getvalue()


class FirmwareBundleInventoryTests(unittest.TestCase):
    def test_reports_profiles_versions_and_hashes_without_exporting_payloads(self):
        report = inventory_firmware_bundle(firmware_bundle())

        self.assertEqual(set(report["profiles"]), {"testboard"})
        profile = report["profiles"]["testboard"]
        self.assertEqual(profile["host"]["versions"], {"ro": "RO-1", "rw": "RW-2"})
        self.assertEqual(profile["host"]["sha256"], hashlib.sha256(b"test-ap-firmware").hexdigest())
        self.assertEqual(profile["ec"]["sha256"], hashlib.sha256(b"test-ec-firmware").hexdigest())
        self.assertEqual(profile["patches"]["rootkey"], "keyset/rootkey.testboard")

    def test_rejects_manifest_paths_that_escape_bundle_namespace(self):
        with self.assertRaisesRegex(ValueError, "unsafe firmware path"):
            inventory_firmware_bundle(firmware_bundle("../ap.bin"))

    def test_rejects_manifest_references_missing_from_bundle(self):
        data = firmware_bundle("images/missing.bin")
        with self.assertRaisesRegex(ValueError, "missing from updater bundle"):
            inventory_firmware_bundle(data)

    def test_reports_legacy_updater_format_as_unsupported(self):
        with self.assertRaisesRegex(ValueError, "not a readable ZIP bundle"):
            inventory_firmware_bundle(b"legacy shell updater without ZIP payload")


if __name__ == "__main__":
    unittest.main()

import hashlib
import io
import json
import sys
import unittest
import zipfile
import binascii
import gzip
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from inventory_recovery_firmware import (
    inventory_firmware_bundle,
    inventory_shar_bundle,
    scan_recovery_image,
)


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


def shar_bundle(output_path="VERSION"):
    payload = b"BIOS version: Google_Link.2695.1.169\n"
    compressed = gzip.compress(payload, mtime=0)
    encoded = b"".join(
        binascii.b2a_uu(compressed[offset:offset + 45])
        for offset in range(0, len(compressed), 45)
    ) + binascii.b2a_uu(b"")
    return (
        b'#!/bin/sh\nTARGET_RO_FWID="Google_Link.2695.1.169"\n'
        b'TARGET_ECID="link_v1.2.145-352afa8"\n'
        b'TARGET_PLATFORM="Google_Link"\n'
        b"  sed 's/^X//' << 'SHAR_EOF' | uudecode &&\n"
        b"begin 600 _fwupdate/gzi\n" + encoded + b"end\nSHAR_EOF\n"
        + b"gzip -dc ${lock_dir}/gzi > '" + output_path.encode() + b"' && \\\n"
    )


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

    def test_reads_legacy_shar_versions_and_hashes_in_memory(self):
        report = inventory_shar_bundle(shar_bundle())

        self.assertEqual(report["format"], "gnu-shar")
        self.assertEqual(report["target"]["target_ro_fwid"], "Google_Link.2695.1.169")
        self.assertEqual(report["target"]["target_ecid"], "link_v1.2.145-352afa8")
        self.assertEqual(report["files"]["VERSION"]["sha256"], hashlib.sha256(
            b"BIOS version: Google_Link.2695.1.169\n"
        ).hexdigest())

    def test_rejects_unsafe_shar_output_names(self):
        with self.assertRaises(ValueError):
            inventory_shar_bundle(shar_bundle("../VERSION"))

    def test_original_link_recovery_contains_hash_validated_board_firmware(self):
        image = ROOT / "images/chromeos_10895.78.0_link_recovery_stable-channel_mp-v5.bin"
        report = scan_recovery_image(image)

        self.assertEqual(report["image_sha256"], "577740062673923b63e03558171863ef8c17ea4194dd69f835a54126c8f48571")
        self.assertEqual(report["firmware_inventory_status"], "complete legacy GNU shar")
        self.assertEqual(report["target"]["target_platform"], "Google_Link")
        self.assertEqual(report["target"]["target_ro_fwid"], "Google_Link.2695.1.169")
        self.assertEqual(report["target"]["target_ecid"], "link_v1.2.145-352afa8")
        self.assertTrue(all(
            item["md5_matches"]
            for item in report["files"].values()
            if "md5_expected" in item
        ))
        self.assertEqual(report["profiles"]["Google_Link"]["host"]["size"], 8 * 1024 * 1024)
        self.assertEqual(report["profiles"]["Google_Link"]["ec"]["size"], 260096)


if __name__ == "__main__":
    unittest.main()

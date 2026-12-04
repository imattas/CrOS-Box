import importlib.util
from pathlib import Path
import struct
import unittest

ROOT = Path(__file__).resolve().parents[1]
BABYMEGA_AP = ROOT / "images/recovery-firmware/coral-stable/babymega/ap.bin"
CORAL_BETA = ROOT / (
    "images/all-board-recoveries/coral/"
    "chromeos_16883.23.0_coral_recovery_beta-channel_CoralMPKeys-v28.bin"
)
spec = importlib.util.spec_from_file_location(
    "recovery_kernel_verifier", ROOT / "tools" / "verify_recovery_kernel.py"
)
verifier = importlib.util.module_from_spec(spec)
spec.loader.exec_module(verifier)


def ap_fixture(recovery_key=b"recovery-public-key"):
    image = bytearray(4096)
    fmap_offset = 0x200
    gbb_offset = 0x400
    key_offset = 128
    key_location = gbb_offset + key_offset
    image[gbb_offset:gbb_offset + 4] = b"$GBB"
    struct.pack_into("<HHI", image, gbb_offset + 4, 1, 2, 128)
    struct.pack_into("<II", image, gbb_offset + 40, key_offset, len(recovery_key))
    image[key_location:key_location + len(recovery_key)] = recovery_key

    image[fmap_offset:fmap_offset + 8] = b"__FMAP__"
    image[fmap_offset + 8:fmap_offset + 10] = b"\x01\x01"
    struct.pack_into("<QI", image, fmap_offset + 10, 0x100000000 - len(image), len(image))
    image[fmap_offset + 22:fmap_offset + 27] = b"FLASH"
    struct.pack_into("<H", image, fmap_offset + 54, 1)
    struct.pack_into("<II32sH", image, fmap_offset + 56, gbb_offset, 512, b"GBB", 0)
    return bytes(image)


class RecoveryKernelVerifier(unittest.TestCase):
    def test_latest_coral_babymega_kernel_is_signed_by_matching_ap_key(self):
        self.assertTrue(BABYMEGA_AP.is_file(), "required Babymega AP image is missing")
        self.assertTrue(CORAL_BETA.is_file(), "required Coral Beta recovery image is missing")
        report = verifier.verify(BABYMEGA_AP, CORAL_BETA)
        self.assertEqual(
            report["ap_sha256"],
            "3f30c8cc6598c5869defe464f66e2d47f2c537079a6f6ef01e20c6e899af3861",
        )
        self.assertEqual(
            report["recovery_image_sha256"],
            "3cc537e9288513d5c74e0884b36123ea79f15ba7275543624796022130fd0fcc",
        )
        self.assertEqual(
            report["kernel_partition_sha256"],
            "8bc65dbf072320e7fa0f5059c8659dad8ed85499f0c5479ee5cfd2859bf5f25d",
        )
        self.assertTrue(report["signature_verified"])

    def test_extracts_gbb_recovery_key_from_matching_flash_map(self):
        image = ap_fixture()
        key, metadata = verifier.extract_recovery_key(image)
        self.assertEqual(key, b"recovery-public-key")
        self.assertEqual(metadata["fmap_offset"], 0x200)
        self.assertEqual(metadata["gbb_offset"], 0x400)

    def test_extracts_recovery_key_from_legacy_link_fmap_v10(self):
        image = bytearray(ap_fixture())
        fmap = 0x200
        image[fmap + 8:fmap + 10] = b"\x01\x00"
        struct.pack_into("<QI", image, fmap + 10, 0, len(image))
        image[fmap + 22:fmap + 54] = b"FMAP" + bytes(28)
        key, metadata = verifier.extract_recovery_key(bytes(image))
        self.assertEqual(key, b"recovery-public-key")
        self.assertEqual(metadata["fmap_version"], "1.0")

    def test_extracts_key_from_full_flash_fmap_with_zero_base(self):
        image = bytearray(ap_fixture())
        fmap = 0x200
        struct.pack_into("<QI", image, fmap + 10, 0, len(image))
        image[fmap + 22:fmap + 54] = b"FLASH" + bytes(27)
        key, metadata = verifier.extract_recovery_key(bytes(image))
        self.assertEqual(key, b"recovery-public-key")
        self.assertEqual(metadata["fmap_version"], "1.1")

    def test_rejects_missing_or_ambiguous_flash_map(self):
        with self.assertRaisesRegex(ValueError, "FMAP"):
            verifier.extract_recovery_key(bytes(4096))
        duplicate = bytearray(ap_fixture())
        duplicate[0x300:0x300 + 64] = duplicate[0x200:0x200 + 64]
        duplicate[0x300 + 54:0x300 + 56] = b"\x01\x00"
        with self.assertRaisesRegex(ValueError, "ambiguous"):
            verifier.extract_recovery_key(bytes(duplicate))

    def test_rejects_recovery_key_outside_gbb_area(self):
        image = bytearray(ap_fixture())
        struct.pack_into("<II", image, 0x400 + 40, 500, 32)
        with self.assertRaisesRegex(ValueError, "recovery key"):
            verifier.extract_recovery_key(bytes(image))


if __name__ == "__main__":
    unittest.main()

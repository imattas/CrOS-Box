import hashlib
import tempfile
import unittest
import zipfile
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.fetch_all_board_recoveries import select_recovery_images, unpack_image


class RecoveryFetchTests(unittest.TestCase):
    def test_selects_newest_stable_image_or_latest_available_channel(self):
        catalog = {
            "alpha": {
                "brand_names": ["Alpha Chromebook"],
                "images": [
                    {"url": "https://dl.google.com/dl/edgedl/chromeos/recovery/a.zip",
                     "channel": "stable-channel", "last_modified": "10"},
                    {"url": "https://dl.google.com/dl/edgedl/chromeos/recovery/b.zip",
                     "channel": "stable-channel", "last_modified": "20"},
                    {"url": "https://dl.google.com/dl/edgedl/chromeos/recovery/c.zip",
                     "channel": "dev-channel", "last_modified": "30"},
                ],
            },
            "beta": {
                "images": [
                    {"url": "https://dl.google.com/dl/edgedl/chromeos/recovery/d.zip",
                     "channel": "beta-channel", "last_modified": "40"},
                ],
            },
            "no-google-url": {
                "images": [{"url": "https://example.invalid/image.zip",
                             "channel": "stable-channel", "last_modified": "50"}],
            },
        }

        selected = select_recovery_images(catalog)

        self.assertEqual([row["board"] for row in selected], ["alpha", "beta"])
        self.assertTrue(selected[0]["url"].endswith("/b.zip"))
        self.assertTrue(selected[1]["url"].endswith("/d.zip"))

    def test_unpacks_single_recovery_image_and_hashes_the_payload(self):
        payload = b"known recovery image bytes"
        expected_sha256 = "98a06c28e93ef0b3148675c1c650ddfec64c59eca3333d15f1fa9ed040941f4e"
        self.assertEqual(hashlib.sha256(payload).hexdigest(), expected_sha256)
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            archive = root / "recovery.zip"
            destination_dir = root / "board"
            with zipfile.ZipFile(archive, "w", compression=zipfile.ZIP_DEFLATED) as bundle:
                bundle.writestr("recovery.bin", payload)

            image, digest = unpack_image(archive, destination_dir, "recovery.bin")

            self.assertEqual(image.read_bytes(), payload)
            self.assertEqual(digest, expected_sha256)

    def test_rejects_archives_with_multiple_raw_images(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            archive = root / "ambiguous.zip"
            with zipfile.ZipFile(archive, "w") as bundle:
                bundle.writestr("first.bin", b"one")
                bundle.writestr("second.bin", b"two")

            with self.assertRaisesRegex(ValueError, "expected one recovery \.bin member"):
                unpack_image(archive, root / "board", "recovery.bin")


if __name__ == "__main__":
    unittest.main()

import hashlib
from io import BytesIO
import tempfile
import unittest
import zipfile
from pathlib import Path
import sys
from unittest.mock import patch
from urllib.error import HTTPError

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools import fetch_all_board_recoveries as recovery
from tools.fetch_all_board_recoveries import select_recovery_images, unpack_image


def google_url(board, version, channel):
    return (
        "https://dl.google.com/dl/edgedl/chromeos/recovery/"
        f"chromeos_{version}_{board}_recovery_{channel}_mp.bin.zip"
    )


class ProbeResponse(BytesIO):
    status = 206
    headers = {"Content-Range": "bytes 0-3/123"}

    def __init__(self, url, content=b"PK\x03\x04"):
        super().__init__(content)
        self.url = url

    def geturl(self):
        return self.url


class RecoveryFetchTests(unittest.TestCase):
    def test_ranks_numeric_platform_versions_across_channels_before_timestamps(self):
        catalog = {
            "alpha": {
                "brand_names": ["Alpha Chromebook"],
                "images": [
                    {"url": google_url("alpha", "9.0", "stable-channel"),
                     "platform_version": "9.0", "channel": "stable-channel",
                     "last_modified": "99"},
                    {"url": google_url("alpha", "10.9", "stable-channel"),
                     "platform_version": "10.9", "channel": "stable-channel",
                     "last_modified": "20"},
                    {"url": google_url("alpha", "10.10", "dev-channel"),
                     "platform_version": "10.10", "channel": "dev-channel",
                     "last_modified": "10"},
                ],
            },
            "beta": {
                "images": [
                    {"url": google_url("beta", "8.1", "beta-channel"),
                     "platform_version": "8.1", "channel": "beta-channel",
                     "last_modified": "40"},
                ],
            },
            "no-google-url": {
                "images": [{"url": "https://example.invalid/image.zip",
                             "channel": "stable-channel", "last_modified": "50"}],
            },
        }

        selected = select_recovery_images(catalog)

        self.assertEqual([row["board"] for row in selected], ["alpha", "beta"])
        self.assertEqual(selected[0]["url"], google_url("alpha", "10.10", "dev-channel"))
        self.assertEqual(selected[1]["url"], google_url("beta", "8.1", "beta-channel"))

    def test_combines_official_board_rows_and_preserves_catalog_kernel_release(self):
        url = google_url("alpha", "10.9", "beta-channel")
        extra = google_url("extra-board", "11.1", "stable-channel")
        historical = {"alpha": {"brand_names": ["Alpha One"], "images": [
            {"url": url, "platform_version": "10.9", "channel": "beta-channel",
             "linux_version": "6.6.1-test"},
        ]}}
        official = [
            {"url": url, "name": "Alpha Two", "zipfilesize": 123},
            {"url": url, "name": "Alpha Three", "zipfilesize": 123},
            {"url": extra, "name": "Extra Board", "zipfilesize": 456},
        ]

        catalog = recovery.merge_catalogs(historical, official)

        self.assertEqual(catalog["alpha"]["brand_names"], ["Alpha One", "Alpha Three", "Alpha Two"])
        self.assertEqual(len(catalog["alpha"]["images"]), 1)
        candidate = catalog["alpha"]["images"][0]
        self.assertEqual(candidate["linux_version"], "6.6.1-test")
        self.assertEqual(candidate["catalog_archive_bytes"], 123)
        self.assertEqual(candidate["sources"], ["historical", "google"])
        self.assertEqual(select_recovery_images(catalog)[1]["channel"], "stable-channel")

    def test_availability_falls_back_only_when_google_reports_missing(self):
        dev = google_url("alpha", "11.0", "dev-channel")
        beta = google_url("alpha", "10.10", "beta-channel")
        catalog = recovery.merge_catalogs({}, [{"url": dev}, {"url": beta}])
        candidates = recovery.rank_recovery_images(catalog)["alpha"]
        missing = HTTPError(dev, 404, "not found", {}, None)
        with patch.object(recovery, "_request", side_effect=[missing, ProbeResponse(beta)]) as request:
            result = recovery.resolve_recovery(candidates)
        self.assertEqual(result["selection"]["url"], beta)
        self.assertEqual(result["selection"]["remote_archive_bytes"], 123)
        self.assertEqual([check["http_status"] for check in result["checked_candidates"]], [404, 206])
        self.assertEqual(request.call_args.args[:3], (beta, "GET", {"Range": "bytes=0-3"}))

        temporary = HTTPError(dev, 503, "try again later", {}, None)
        with patch.object(recovery, "_request", side_effect=temporary) as request:
            result = recovery.resolve_recovery(candidates)
        self.assertIsNone(result["selection"])
        self.assertEqual(result["status"], "unknown")
        self.assertEqual(request.call_count, 1)

    def test_archive_probe_requires_zip_prefix_and_expected_length(self):
        url = google_url("alpha", "10.10", "beta-channel")
        candidate = {"url": url, "catalog_archive_bytes": 999}
        with patch.object(recovery, "_request", return_value=ProbeResponse(url)):
            result = recovery.probe_archive(candidate)
        self.assertEqual(result["status"], "unknown")
        self.assertIn("catalog", result["error"])

        with patch.object(recovery, "_request", return_value=ProbeResponse(url, b"<htm")):
            result = recovery.probe_archive({"url": url})
        self.assertEqual(result["status"], "unknown")
        self.assertIn("ZIP", result["error"])

    def test_hashes_full_kernel_partitions_and_reads_a_bounded_extraction_prefix(self):
        partitions = [
            {"name": "KERN-A", "type_guid": recovery.KERNEL_GUID, "start": 1, "sectors": 2},
            {"name": "KERN-B", "type_guid": recovery.KERNEL_GUID, "start": 3, "sectors": 1},
        ]
        with tempfile.TemporaryDirectory() as temp:
            image = Path(temp) / "recovery.bin"
            image.write_bytes(b"\0" * 512 + b"A" * 512 + b"P" * 512 + b"B" * 512)
            with (patch.object(recovery, "gpt", return_value=partitions),
                  patch.object(recovery, "KERNEL_READ_LIMIT", 512),
                  patch.object(recovery, "extract_kernel", side_effect=[(b"x86", ""), ValueError("not x86")]) as extract):
                result = recovery.kernel_evidence(image)

        self.assertEqual(extract.call_args_list[0].args, (b"A" * 512,))
        self.assertEqual(result["kernels"]["KERN-A"]["partition_sha256"],
                         hashlib.sha256(b"A" * 512 + b"P" * 512).hexdigest())
        self.assertEqual(result["kernels"]["KERN-A"]["x86_bzimage_sha256"],
                         hashlib.sha256(b"x86").hexdigest())
        self.assertEqual(result["kernels"]["KERN-B"]["partition_sha256"],
                         hashlib.sha256(b"B" * 512).hexdigest())
        self.assertEqual(result["kernels"]["KERN-B"]["x86_bzimage_error"], "not x86")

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

            with self.assertRaisesRegex(ValueError, r"expected one recovery \.bin member"):
                unpack_image(archive, root / "board", "recovery.bin")


if __name__ == "__main__":
    unittest.main()

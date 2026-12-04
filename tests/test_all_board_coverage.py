from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools import inventory_all_recovery_boards as board_coverage


def board(name, *, available=True):
    release = {
        "url": (
            "https://dl.google.com/dl/edgedl/chromeos/recovery/"
            f"chromeos_16883.23.0_{name}_recovery_beta-channel_mp.bin.zip"
        ),
        "channel": "beta-channel",
        "platform_version": "16883.23.0",
        "linux_version": "test-kernel",
    }
    return {
        "board": name,
        "products": [],
        "catalog_count": 2,
        "status": "available" if available else "unknown",
        "highest_catalogued": release,
        "selection": release if available else None,
        "artifact": None,
    }


def manifest(boards):
    return {
        "checked_at_utc": "2026-12-04T19:30:00+00:00",
        "google_catalog_url": "https://dl.google.com/dl/edgedl/chromeos/recovery/recovery2.json",
        "google_catalog_sha256": "a" * 64,
        "catalog_url": "https://example.invalid/data.json",
        "catalog_sha256": "b" * 64,
        "board_count": len(boards),
        "boards": boards,
    }


class BoardCoverageTests(unittest.TestCase):
    def test_report_preserves_selected_build_channel_and_distinguishes_kernel_hashes(self):
        beta = board("candidate")
        beta["highest_catalogued"] = {
            "url": "https://dl.google.com/dl/edgedl/chromeos/recovery/missing.zip",
            "channel": "dev-channel",
            "platform_version": "16899.0.0",
        }
        beta["artifact"] = {
            "raw_image_sha256": "c" * 64,
            "kernels": {"KERN-A": {"partition_sha256": "d" * 64, "x86_bzimage_sha256": "e" * 64}},
        }
        report = board_coverage.build_report(manifest([beta]))
        self.assertIn("[16883.23.0 (beta-channel)]", report)
        self.assertNotIn("16899.0.0", report)
        self.assertIn("test-kernel", report)
        self.assertIn(f"`{'c' * 64}` | `{'d' * 64}` | — | `{'e' * 64}` | —", report)

    def test_project_evidence_labels_survive_report_generation(self):
        self.assertIn("soraka", board_coverage.PROJECT_STATUS)
        self.assertIn("brask", board_coverage.PROJECT_STATUS)
        self.assertIn("rammus", board_coverage.PROJECT_STATUS)
        report = board_coverage.build_report(manifest([board(name) for name in board_coverage.PROJECT_STATUS]))
        self.assertIn(
            f"{len(board_coverage.PROJECT_STATUS)} have existing CrOS-Box evidence",
            report,
        )
        for name, status in board_coverage.PROJECT_STATUS.items():
            row = next(line for line in report.splitlines() if line.startswith(f"| {name} |"))
            self.assertIn(status, row)

    def test_unknown_availability_is_visible_and_not_counted_as_served(self):
        report = board_coverage.build_report(manifest([board("coral"), board("uninspected", available=False)]))
        self.assertIn("archive prefix for 1 of 2 boards", report)
        self.assertIn("1 BETA", report)
        self.assertIn("built-in i915", report)
        row = next(line for line in report.splitlines() if line.startswith("| uninspected |"))
        self.assertIn("Availability unknown", row)
        self.assertIn("CrOS-Box image/profile not inspected", row)
        self.assertNotIn("test-kernel", row)

    def test_partial_manifest_cannot_be_reported_as_complete(self):
        incomplete = manifest([board("first")])
        incomplete["board_count"] = 2
        with self.assertRaisesRegex(ValueError, "incomplete"):
            board_coverage.build_report(incomplete)


if __name__ == "__main__":
    unittest.main()

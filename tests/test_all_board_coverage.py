import importlib.util
from datetime import date
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location(
    "board_coverage", ROOT / "tools" / "inventory_all_recovery_boards.py"
)
board_coverage = importlib.util.module_from_spec(spec)
spec.loader.exec_module(board_coverage)


class BoardCoverageTests(unittest.TestCase):
    def test_latest_recovery_selects_highest_version_across_channels(self):
        stable = {
            "platform_version": "16868.37.0",
            "channel": "stable-channel",
            "last_modified": 100,
        }
        beta = {
            "platform_version": "16883.23.0",
            "channel": "beta-channel",
            "last_modified": 1,
        }
        self.assertIs(board_coverage.latest_build([stable, beta]), beta)

    def test_report_identifies_selected_recovery_channel(self):
        catalog = {
            "candidate": {
                "brand_names": [],
                "images": [
                    {
                        "url": "https://dl.google.com/dl/edgedl/chromeos/recovery/stable.zip",
                        "channel": "stable-channel",
                        "platform_version": "16868.37.0",
                        "last_modified": 100,
                    },
                    {
                        "url": "https://dl.google.com/dl/edgedl/chromeos/recovery/beta.zip",
                        "channel": "beta-channel",
                        "platform_version": "16883.23.0",
                        "last_modified": 1,
                    },
                ],
            }
        }
        report = board_coverage.build_report(catalog, date(2026, 12, 4))
        self.assertIn("[16883.23.0 (beta-channel)]", report)
        self.assertIn("https://dl.google.com/dl/edgedl/chromeos/recovery/beta.zip", report)

    def test_project_evidence_labels_survive_report_generation(self):
        self.assertIn("soraka", board_coverage.PROJECT_STATUS)
        self.assertIn("brask", board_coverage.PROJECT_STATUS)
        self.assertIn("rammus", board_coverage.PROJECT_STATUS)
        catalog = {
            name: {
                "brand_names": [],
                "images": [
                    {
                        "url": (
                            "https://dl.google.com/dl/edgedl/chromeos/recovery/"
                            f"chromeos_1.0_{name}_recovery_stable-channel.bin.zip"
                        ),
                        "channel": "stable-channel",
                        "last_modified": 1,
                        "platform_version": "1.0",
                        "linux_version": "test-kernel",
                    }
                ],
            }
            for name in board_coverage.PROJECT_STATUS
        }

        report = board_coverage.build_report(catalog, date(2026, 12, 3))

        self.assertIn(
            f"{len(board_coverage.PROJECT_STATUS)} have existing CrOS-Box evidence",
            report,
        )
        for name, status in board_coverage.PROJECT_STATUS.items():
            row = next(line for line in report.splitlines() if line.startswith(f"| {name} |"))
            self.assertIn(status, row)

    def test_uninspected_board_stays_distinct_from_evidence_profiles(self):
        catalog = {
            "coral": {
                "brand_names": [],
                "images": [
                    {
                        "url": "https://dl.google.com/dl/edgedl/chromeos/recovery/coral.zip",
                        "channel": "stable-channel",
                        "last_modified": 1,
                    }
                ],
            },
            "uninspected": {
                "brand_names": [],
                "images": [
                    {
                        "url": "https://dl.google.com/dl/edgedl/chromeos/recovery/new.zip",
                        "channel": "stable-channel",
                        "last_modified": 1,
                    }
                ],
            },
        }

        report = board_coverage.build_report(catalog, date(2026, 12, 3))

        self.assertIn("| coral |", report)
        self.assertIn("built-in i915", report)
        self.assertIn("| uninspected |", report)
        self.assertIn("CrOS-Box image/profile not inspected", report)


if __name__ == "__main__":
    unittest.main()

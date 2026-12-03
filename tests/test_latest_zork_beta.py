"""Latest listed Zork recovery install and original normal-init boot regression.

This uses the preserved Google Beta source and a separate writable install
target. It proves installation/verity/serial userspace only, not a desktop.
"""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "images/all-board-recoveries/zork/chromeos_16883.23.0_zork_recovery_beta-channel_ZorkMPKeys-v15.bin"
DISK = ROOT / "images/cros-box-zork-16883.23-beta-install.img"
KERNEL = ROOT / "images/zork-16883.23-beta-installed-kern-a-vmlinuz"
INSPECTION_KERNEL = ROOT / "images/zork-16883.23-beta-regression-kern-a-vmlinuz"
INSPECTION_REPORT = ROOT / "logs/zork-16883.23-beta-regression-inputs.json"
BOOT_PREFIX = ROOT / "logs/zork-16883.23-beta-regression-boot"
EXPECTED_SOURCE_SHA256 = "711a5ab6d7aa936294b8f24a4e4d0072c2d2f654bc3510cef036e6e8b0ad9aec"

sys.path.insert(0, str(ROOT / "tools"))
from inspect_installed import inspect


class LatestZorkBetaInstall(unittest.TestCase):
    def test_installed_partitions_match_original_recovery(self):
        with SOURCE.open("rb") as source:
            source_sha256 = hashlib.file_digest(source, "sha256").hexdigest()
        self.assertEqual(source_sha256, EXPECTED_SOURCE_SHA256)
        inspect(DISK, INSPECTION_KERNEL, INSPECTION_REPORT, SOURCE)
        report = json.loads(INSPECTION_REPORT.read_text(encoding="utf-8"))
        self.assertTrue(report["gpt_crc_valid_both_copies"])
        self.assertEqual(report["recovery_source_sha256"], EXPECTED_SOURCE_SHA256)
        self.assertEqual(report["extracted_kernel_sha256"], hashlib.sha256(KERNEL.read_bytes()).hexdigest())
        for partition in ("KERN-A", "KERN-B", "ROOT-A", "ROOT-B"):
            self.assertTrue(report["comparisons"][partition]["matches"], partition)
        self.assertIn("init=/sbin/init", report["original_kernel_config"])
        self.assertIn("root_hexdigest=", report["original_kernel_config"])
        self.assertNotIn("rdinit=", report["original_kernel_config"])

    def test_original_installed_kernel_reaches_serial_login(self):
        command = [
            sys.executable,
            str(ROOT / "tools/boot_installed_tpm.py"),
            "--disk", str(DISK),
            "--kernel-file", str(KERNEL),
            "--seconds", "35",
            "--log-prefix", str(BOOT_PREFIX),
        ]
        result = subprocess.run(command, capture_output=True, timeout=60)
        log = Path(str(BOOT_PREFIX) + ".log").read_bytes()
        self.assertEqual(result.returncode, 0, result.stderr + log[-3000:])
        for marker in (
            b"device-mapper: verity: sha256",
            b"VFS: Mounted root (ext2 filesystem) readonly on device 254:0",
            b"Run /sbin/init as init process",
            b"localhost login:",
        ):
            self.assertIn(marker, log)
        self.assertNotIn(b"Kernel panic", log)
        self.assertNotIn(b"Unhandled guest exit", log)


if __name__ == "__main__":
    unittest.main()

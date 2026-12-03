"""Boot original Nami /sbin/init from an isolated writable diagnostic clone."""

from __future__ import annotations

import hashlib
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from inspect_installed import extract_kernel, partition_hash, read_at  # noqa: E402
from select_boot_kernel import validated_partitions  # noqa: E402

IMAGE = ROOT / (
    "images/all-board-recoveries/nami/"
    "chromeos_16883.23.0_nami_recovery_beta-channel_NamiMPKeys-v13.bin"
)
IMAGE_SHA256 = "61df07820402f72b49d4186c36b8ee0a9df8f289b09d4115b1b5dccc650ba24e"
KERNEL_SHA256 = "019b61871b74cd5246137b2b6ca3cec972e862474beb2d36cda855598a8f6353"
KERNEL_RELEASE = "5.4.302-23889-g53878e86bcb0"
TARGET = ROOT / "build/nami-16883.23-writable-diagnostic.img"
MANIFEST = ROOT / "build/nami-16883.23-writable-diagnostic.img.diagnostic-state.json"
LOG = ROOT / "logs/nami-16883.23-writable-normal-init.log"
PRESERVED_PARTITIONS = ("KERN-A", "KERN-B", "ROOT-A", "ROOT-B")


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def disk_partitions(path: Path) -> dict:
    with path.open("rb") as stream:
        parts = validated_partitions(stream, path.stat().st_size)
        return {part["name"]: part for part in parts}


def assert_preserved_guest_payloads(test: unittest.TestCase, manifest: dict) -> None:
    parts = disk_partitions(TARGET)
    with TARGET.open("rb") as stream:
        for name in PRESERVED_PARTITIONS:
            test.assertEqual(parts[name]["guid"], manifest["partitions"][name]["guid"])
            test.assertEqual(
                partition_hash(stream, parts[name]),
                manifest["partitions"][name]["sha256"],
                f"original {name} payload changed in writable diagnostic target",
            )


class NamiWritableNormalInit(unittest.TestCase):
    def test_original_root_init_runs_on_writable_same_board_target(self):
        self.assertTrue(IMAGE.is_file(), f"required official Nami image missing: {IMAGE}")
        self.assertTrue(TARGET.is_file(), f"required writable diagnostic target missing: {TARGET}")
        self.assertTrue(MANIFEST.is_file(), f"diagnostic target manifest missing: {MANIFEST}")

        image_before = sha256_file(IMAGE)
        self.assertEqual(image_before, IMAGE_SHA256, "Nami recovery image hash changed")
        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
        self.assertEqual(manifest["format"], "cros-box-writable-diagnostic-target-v1")
        self.assertEqual(manifest["source_sha256"], IMAGE_SHA256)
        self.assertTrue(manifest["state_filesystem_resized"])
        self.assertTrue(manifest["non_state_payloads_preserved"])
        assert_preserved_guest_payloads(self, manifest)

        with IMAGE.open("rb") as stream:
            recovery_parts = validated_partitions(stream, IMAGE.stat().st_size)
            kern_a = next(part for part in recovery_parts if part["name"] == "KERN-A")
            kern_b = next(part for part in recovery_parts if part["name"] == "KERN-B")
            kernel, signed_config = extract_kernel(
                read_at(stream, kern_b["start"] * 512, kern_b["sectors"] * 512)
            )
        self.assertEqual(hashlib.sha256(kernel).hexdigest(), KERNEL_SHA256)
        target_parts = disk_partitions(TARGET)
        self.assertEqual(target_parts["KERN-A"]["guid"], kern_a["guid"])

        append = (
            signed_config.replace("%U", kern_a["guid"])
            + " console=ttyS0,115200 earlyprintk=serial,ttyS0,115200,keep "
            + "loglevel=7 nokaslr noapic pci=conf1"
        )
        runtime = ROOT / "build/cros-box.exe"
        self.assertTrue(runtime.is_file(), f"native Windows VMM missing: {runtime}")
        with tempfile.TemporaryDirectory(prefix="nami-normal-init-", dir=ROOT / "build") as temp_dir:
            kernel_path = Path(temp_dir) / "nami-kern-b-vmlinuz"
            kernel_path.write_bytes(kernel)
            result = subprocess.run(
                [
                    str(runtime),
                    "--kernel", str(kernel_path),
                    "--target", str(TARGET),
                    "--append", append,
                    "--virtio-net-probe",
                    "--run-seconds", "45",
                ],
                cwd=ROOT,
                capture_output=True,
                text=True,
                timeout=75,
            )

        output = result.stdout + result.stderr
        LOG.parent.mkdir(parents=True, exist_ok=True)
        LOG.write_text(output, encoding="utf-8")
        self.assertEqual(result.returncode, 0, output[-5000:])
        self.assertIn(KERNEL_RELEASE, output)
        self.assertIn("device-mapper: ioctl: dm-0 (vroot) is ready", output)
        self.assertIn("VFS: Mounted root (ext2 filesystem) readonly", output)
        self.assertIn("Run /sbin/init as init process", output)
        self.assertIn("udevd[", output)
        self.assertIn("Experimental VirtIO-net PCI guest-bind probe", output)
        self.assertIn("Target NVMe:", output)
        # A previously booted diagnostic target can be clean on later startups;
        # the first captured startup separately recorded 605 target writes.
        self.assertRegex(output, r"Target NVMe: \d+ reads, \d+ writes")
        self.assertIn("virtio-pci 0000:00:05.0: enabling device", output)
        self.assertNotIn("virtio_net", output)
        self.assertNotIn("eth0", output)
        self.assertNotIn("Kernel panic", output)
        self.assertNotIn("Waiting for root device", output)
        self.assertNotIn("Hash device is too small", output)
        self.assertIn("Guest execution stopped at time limit", output)

        assert_preserved_guest_payloads(self, manifest)
        self.assertEqual(sha256_file(IMAGE), IMAGE_SHA256, "guest run modified source recovery image")
        self.assertEqual(image_before, IMAGE_SHA256)


if __name__ == "__main__":
    unittest.main()

"""Boot the pinned original Nami kernel and exercise its packaged virtio_net driver."""

from __future__ import annotations

import hashlib
import json
import shlex
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from inspect_installed import extract_kernel, read_at  # noqa: E402
from inspect_recovery_boot_binding import audit  # noqa: E402
from select_boot_kernel import validated_partitions  # noqa: E402

IMAGE = ROOT / "images/all-board-recoveries/nami/chromeos_16883.23.0_nami_recovery_beta-channel_NamiMPKeys-v13.bin"
IMAGE_SHA256 = "61df07820402f72b49d4186c36b8ee0a9df8f289b09d4115b1b5dccc650ba24e"
KERNEL_SHA256 = "019b61871b74cd5246137b2b6ca3cec972e862474beb2d36cda855598a8f6353"
KERNEL_RELEASE = "5.4.302-23889-g53878e86bcb0"


def sha256_file(path: Path) -> str:
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


class NamiVirtioNetGuest(unittest.TestCase):
    def test_board_ledger_matches_the_pinned_guest_contract(self):
        board = json.loads(
            (ROOT / "boards/nami/board.json").read_text(encoding="utf-8")
        )
        self.assertEqual(board["board"], "nami")
        self.assertEqual(board["guest_image"]["version"], "16883.23.0 beta")
        self.assertEqual(board["guest_image"]["hash"], IMAGE_SHA256)
        self.assertEqual(board["network"]["status"], "guest-integrated")
        self.assertEqual(
            board["network"]["device"], "Synthetic VirtIO-net 1af4:1041 at 00:05.0"
        )
        self.assertIn("No packet transmission or reception", board["network"]["limits"])

    def test_runtime_keeps_npcap_opt_in_and_rejects_conflicting_capture_profiles(self):
        runtime = ROOT / "build/cros-box.exe"
        self.assertTrue(runtime.is_file(), f"native Windows VMM missing: {runtime}")

        fcs_without_adapter = subprocess.run(
            [str(runtime), "--virtio-net-fcs-absent", "--probe"],
            cwd=ROOT, capture_output=True, text=True, timeout=5,
        )
        self.assertEqual(fcs_without_adapter.returncode, 2)
        self.assertIn("requires --virtio-net-npcap", fcs_without_adapter.stderr)

        both_capture_profiles = subprocess.run(
            [str(runtime), "--kernel", "not-opened-by-validation",
             "--virtio-net-npcap", r"\Device\NPF_{00000000-0000-0000-0000-000000000001}",
             "--e1000-npcap", r"\Device\NPF_{00000000-0000-0000-0000-000000000001}"],
            cwd=ROOT, capture_output=True, text=True, timeout=5,
        )
        self.assertEqual(both_capture_profiles.returncode, 2)
        self.assertIn("cannot be combined", both_capture_profiles.stderr)

    def test_original_kernel_mounts_root_and_initializes_original_virtio_net(self):
        self.assertTrue(IMAGE.is_file(), f"required official Nami image missing: {IMAGE}")
        self.assertEqual(sha256_file(IMAGE), IMAGE_SHA256, "Nami recovery image hash changed")

        binding = audit(IMAGE)
        self.assertTrue(binding["kern_b"]["matches_kern_a_hash"])
        self.assertEqual(binding["recovery_dm_verity"]["root_partition"]["name"], "ROOT-A")
        kern_a_guid = binding["kern_a"]["guid"]

        with IMAGE.open("rb") as stream:
            partitions = validated_partitions(stream, IMAGE.stat().st_size)
            kern_b = next(part for part in partitions if part["name"] == "KERN-B")
            kernel, config = extract_kernel(
                read_at(stream, kern_b["start"] * 512, kern_b["sectors"] * 512)
            )
        self.assertEqual(hashlib.sha256(kernel).hexdigest(), KERNEL_SHA256)

        signed_args = shlex.split(config)
        dm_value = next(arg.partition("=")[2] for arg in signed_args if arg.startswith("dm="))
        dm_value = dm_value.replace("%U", kern_a_guid)
        diagnostic_init = (
            "mount -t proc proc /proc; mount -t sysfs sysfs /sys; "
            "/sbin/modprobe -v virtio_net; exec /bin/sleep 15"
        )
        append = (
            "console=ttyS0,115200 earlyprintk=serial,ttyS0,115200,keep loglevel=7 "
            "init=/bin/sh root=/dev/dm-0 rootwait ro dm_verity.error_behavior=3 "
            "dm_verity.max_bios=-1 dm_verity.dev_wait=1 "
            f'dm="{dm_value}" noinitrd kern_guid={kern_a_guid} noapic pci=conf1 '
            f'-c "{diagnostic_init}"'
        )
        self.assertLess(len(append), 1024, "diagnostic command line would be truncated")

        runtime = ROOT / "build/cros-box.exe"
        self.assertTrue(runtime.is_file(), f"native Windows VMM missing: {runtime}")
        with tempfile.TemporaryDirectory(prefix="nami-vnet-", dir=ROOT / "build") as temp_dir:
            kernel_path = Path(temp_dir) / "nami-kern-b-vmlinuz"
            kernel_path.write_bytes(kernel)
            command = [
                str(runtime),
                "--kernel", str(kernel_path),
                "--disk", str(IMAGE),
                "--append", append,
                "--virtio-net-probe",
                "--run-seconds", "10",
            ]
            result = subprocess.run(
                command, cwd=ROOT, capture_output=True, text=True, timeout=35
            )

        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        output = result.stdout + result.stderr
        self.assertIn(KERNEL_RELEASE, output)
        self.assertIn("device-mapper: ioctl: dm-0 (vroot) is ready", output)
        self.assertIn("VFS: Mounted root (ext2 filesystem) readonly", output)
        self.assertIn("virtio-pci 0000:00:05.0: enabling device", output)
        self.assertIn("pci 0000:00:05.0: [1af4:1041] type 00 class 0x020000", output)
        self.assertIn('cmdline="/sbin/modprobe -v virtio_net"', output)
        self.assertRegex(output, r"MMIO write GPA=0xd2200014 size=1 value=0xf\b")
        for queue_register in ("0xd2200020", "0xd2200028", "0xd2200030"):
            with self.subTest(queue_register=queue_register):
                self.assertGreaterEqual(output.count(f"MMIO write GPA={queue_register}"), 2)
        self.assertNotIn("PCI INT A: no GSI", output)
        self.assertNotIn("Kernel panic", output)
        self.assertIn("Guest execution stopped at time limit", output)


if __name__ == "__main__":
    unittest.main()

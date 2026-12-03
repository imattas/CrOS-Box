"""Load Nautilus Beta's original e1000 module against the virtual PCI device."""

from __future__ import annotations

import hashlib
import re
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

IMAGE = ROOT / (
    "images/all-board-recoveries/nautilus/"
    "chromeos_16883.23.0_nautilus_recovery_beta-channel_NautilusMPKeys-v10.bin"
)
IMAGE_SHA256 = "6a0d3913dae9f80aa560741882a12d415a9521d4d33300843167d9662b876495"
KERNEL_SHA256 = "394683e3b06951310092f45071a28ec0c7a0d2e9def4884b7d8af9979c64819d"
KERNEL_RELEASE = "6.6.147-09792-gc3031f3e2ec6"
LOG = ROOT / "logs/nautilus-16883.23-e1000-modprobe-regression.log"


def sha256_file(path: Path) -> str:
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


class NautilusE1000Guest(unittest.TestCase):
    def test_original_module_binds_to_virtual_e1000_and_reaches_mmio(self):
        self.assertTrue(IMAGE.is_file(), f"required official Nautilus image missing: {IMAGE}")
        self.assertEqual(sha256_file(IMAGE), IMAGE_SHA256, "Nautilus recovery image hash changed")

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
            "mount -t devtmpfs devtmpfs /dev; "
            "echo E1000_MODPROBE_BEGIN; /sbin/modprobe -v e1000; "
            "echo E1000_MODPROBE_RC=$?; dmesg | tail -n 80; "
            "exec /bin/sleep 15"
        )
        append = (
            "console=ttyS0,115200 earlyprintk=serial,ttyS0,115200,keep loglevel=7 "
            "init=/bin/sh root=/dev/dm-0 rootwait ro dm_verity.error_behavior=3 "
            "dm_verity.max_bios=-1 dm_verity.dev_wait=1 "
            f'dm="{dm_value}" noinitrd kern_guid={kern_a_guid} noapic pci=conf1 -- '
            f'-c "{diagnostic_init}"'
        )
        self.assertLess(len(append), 1024, "diagnostic command line would be truncated")

        runtime = ROOT / "build/cros-box.exe"
        self.assertTrue(runtime.is_file(), f"native Windows VMM missing: {runtime}")
        with tempfile.TemporaryDirectory(prefix="nautilus-e1000-", dir=ROOT / "build") as temp_dir:
            kernel_path = Path(temp_dir) / "nautilus-kern-b-vmlinuz"
            kernel_path.write_bytes(kernel)
            command = [
                str(runtime),
                "--kernel", str(kernel_path),
                "--disk", str(IMAGE),
                "--append", append,
                "--e1000-probe",
                "--run-seconds", "12",
            ]
            result = subprocess.run(
                command, cwd=ROOT, capture_output=True, text=True, timeout=40
            )

        self.assertEqual(
            sha256_file(IMAGE), IMAGE_SHA256,
            "Nautilus recovery source changed during the read-only guest run",
        )
        output = result.stdout + result.stderr
        LOG.parent.mkdir(parents=True, exist_ok=True)
        LOG.write_text(output, encoding="utf-8")
        self.assertEqual(result.returncode, 0, output)
        self.assertIn(KERNEL_RELEASE, output)
        self.assertIn("device-mapper: ioctl: dm-0 (vroot) is ready", output)
        self.assertIn("VFS: Mounted root (ext2 filesystem) readonly", output)
        self.assertIn("pci 0000:00:04.0: [8086:100e]", output)
        self.assertRegex(
            output,
            r'LoadPin: kernel-module pinned obj="/lib/modules/'
            + re.escape(KERNEL_RELEASE)
            + r'/kernel/drivers/net/ethernet/intel/e1000/e1000\.ko\.gz" '
            r'pid=\d+ cmdline="/sbin/modprobe -v e1000"',
        )
        self.assertIn("pci 0000:00:04.0: attach allowed to drvr e1000", output)
        self.assertIn("e1000 0000:00:04.0 eth0: Intel(R) PRO/1000 Network Connection", output)
        self.assertIn("e1000 probe MMIO", output)
        self.assertNotRegex(output, r"e1000 probe MMIO .* unsupported")
        self.assertNotIn("Kernel panic", output)
        self.assertIn("Guest execution stopped at time limit", output)


if __name__ == "__main__":
    unittest.main()

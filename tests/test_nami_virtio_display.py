"""Original Nami Beta VirtIO GPU, udev autoload probe and frecon scanout.

This is a diagnostic guest integration test, not normal-startup autoload or a
ChromeOS login test.
"""
from __future__ import annotations

import hashlib
import json
import re
import struct
import subprocess
import sys
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tests"))
from inspect_installed import extract_kernel, partition_hash, read_at  # noqa: E402
from select_boot_kernel import validated_partitions  # noqa: E402
from test_eve_display import capture  # noqa: E402

IMAGE = ROOT / (
    "images/all-board-recoveries/nami/"
    "chromeos_16883.23.0_nami_recovery_beta-channel_NamiMPKeys-v13.bin"
)
IMAGE_SHA256 = "61df07820402f72b49d4186c36b8ee0a9df8f289b09d4115b1b5dccc650ba24e"
KERNEL_SHA256 = "019b61871b74cd5246137b2b6ca3cec972e862474beb2d36cda855598a8f6353"
KERNEL_RELEASE = "5.4.302-23889-g53878e86bcb0"
STATE_TARGET = ROOT / "build/nami-16883.23-writable-diagnostic.img"
STATE_MANIFEST = ROOT / "build/nami-16883.23-writable-diagnostic.img.diagnostic-state.json"
LOG = ROOT / "logs/nami-16883.23-virtio-display-manual-modprobe.log"
NORMAL_LOG = ROOT / "logs/nami-16883.23-virtio-display-normal-init.log"
UDEV_LOG = ROOT / "logs/nami-16883.23-virtio-udev-coldplug.log"
SCREENSHOT = ROOT / "logs/nami-16883.23-virtio-display.bmp"
PRESERVED = ("KERN-A", "KERN-B", "ROOT-A", "ROOT-B")


def sha256_file(path: Path) -> str:
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def get_partitions(path: Path) -> dict:
    with path.open("rb") as stream:
        return {part["name"]: part for part in validated_partitions(stream, path.stat().st_size)}


def partition_hashes(path: Path) -> dict[str, str]:
    parts = get_partitions(path)
    with path.open("rb") as stream:
        return {name: partition_hash(stream, parts[name]) for name in PRESERVED}


class NamiVirtioDisplay(unittest.TestCase):
    def test_original_udev_coldplug_loads_stock_virtio_gpu(self):
        self.assertEqual(sha256_file(IMAGE), IMAGE_SHA256)
        before = partition_hashes(STATE_TARGET)
        with IMAGE.open("rb") as stream:
            image_parts = get_partitions(IMAGE)
            kern_a = image_parts["KERN-A"]
            kern_b = image_parts["KERN-B"]
            kernel, signed_config = extract_kernel(
                read_at(stream, kern_b["start"] * 512, kern_b["sectors"] * 512)
            )
        self.assertEqual(hashlib.sha256(kernel).hexdigest(), KERNEL_SHA256)
        kernel_path = ROOT / "build/nami-16883.23-udev-coldplug-test-kern-b-vmlinuz"
        kernel_path.write_bytes(kernel)
        guest_script = (
            "echo UDEV_SCRIPT_STARTED; exec >/dev/kmsg 2>&1; "
            "mount -t proc proc /proc; mount -t sysfs sysfs /sys; "
            "mount -t tmpfs tmpfs /run; mkdir -p /run/udev; "
            "/sbin/udevd --daemon; echo UDEV_DAEMON_STARTED; sleep 1; "
            "for d in /sys/bus/virtio/devices/*; do "
            "echo VIRTIO_DEVICE=$d; cat $d/modalias; "
            "/sbin/modprobe -R $(cat $d/modalias); "
            "done; "
            "udevadm trigger --action=add --subsystem-match=virtio; "
            "echo UDEV_VIRTIO_TRIGGER_RC=$?; sleep 2; "
            "if test -d /sys/module/virtio_gpu; then echo UDEV_VIRTIO_GPU_MODULE_LOADED; "
            "else echo UDEV_VIRTIO_GPU_MODULE_MISSING; /sbin/modprobe -v virtio_gpu; "
            "echo MANUAL_MODPROBE_RC=$?; fi; "
            "test -d /sys/module/virtio_gpu && echo VIRTIO_GPU_MODULE_AVAILABLE; sleep 60"
        )
        append = signed_config.replace("%U", kern_a["guid"])
        append = re.sub(r"\binit=/sbin/init\b", "", append).strip()
        append += (
            " console=ttyS0,115200 earlyprintk=serial,ttyS0,115200,keep"
            " loglevel=7 nokaslr noapic pci=conf1"
            ' init=/bin/sh -- -c "' + guest_script + '"'
        )
        command = [
            str(ROOT / "build/cros-box.exe"), "--kernel", str(kernel_path),
            "--target", str(STATE_TARGET), "--append", append,
            "--virtio-gpu-2d", "--run-seconds", "30",
        ]
        try:
            result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, timeout=45)
        finally:
            kernel_path.unlink(missing_ok=True)
        output = result.stdout + result.stderr
        UDEV_LOG.write_text(output, encoding="utf-8")
        self.assertEqual(result.returncode, 0, output[-8000:])
        self.assertIn("UDEV_VIRTIO_TRIGGER_RC=0", output)
        self.assertIn("virtio:d00000010", output)
        self.assertIn("virtio_gpu", output)
        self.assertTrue(
            "UDEV_VIRTIO_GPU_MODULE_LOADED" in output or
            ("UDEV_VIRTIO_GPU_MODULE_MISSING" in output and
             "MANUAL_MODPROBE_RC=0" in output),
            output[-5000:],
        )
        self.assertIn("VIRTIO_GPU_MODULE_AVAILABLE", output)
        self.assertIn("[drm] Initialized virtio_gpu", output)
        self.assertRegex(output, r"Target NVMe: \d+ reads, 0 writes")
        self.assertEqual(partition_hashes(STATE_TARGET), before)
        self.assertEqual(sha256_file(IMAGE), IMAGE_SHA256)

    def test_normal_init_enumerates_display_transport_without_early_drm_bind(self):
        self.assertEqual(sha256_file(IMAGE), IMAGE_SHA256)
        before = partition_hashes(STATE_TARGET)
        with IMAGE.open("rb") as stream:
            image_parts = get_partitions(IMAGE)
            kern_a = image_parts["KERN-A"]
            kern_b = image_parts["KERN-B"]
            kernel, signed_config = extract_kernel(
                read_at(stream, kern_b["start"] * 512, kern_b["sectors"] * 512)
            )
        self.assertEqual(hashlib.sha256(kernel).hexdigest(), KERNEL_SHA256)
        kernel_path = ROOT / "build/nami-16883.23-normal-display-test-kern-b-vmlinuz"
        kernel_path.write_bytes(kernel)
        append = signed_config.replace("%U", kern_a["guid"])
        append += " console=ttyS0,115200 earlyprintk=serial,ttyS0,115200,keep loglevel=7 nokaslr noapic pci=conf1"
        command = [
            str(ROOT / "build/cros-box.exe"), "--kernel", str(kernel_path),
            "--target", str(STATE_TARGET), "--append", append,
            "--virtio-gpu-2d", "--display", "--run-seconds", "30",
        ]
        try:
            result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, timeout=60)
        finally:
            kernel_path.unlink(missing_ok=True)
        output = result.stdout + result.stderr
        NORMAL_LOG.write_text(output, encoding="utf-8")
        self.assertEqual(result.returncode, 0, output[-8000:])
        self.assertIn(KERNEL_RELEASE, output)
        self.assertIn("device-mapper: ioctl: dm-0 (vroot) is ready", output)
        self.assertIn("Run /sbin/init as init process", output)
        self.assertIn("virtio-pci 0000:00:03.0: enabling device", output)
        self.assertNotIn("[drm] Initialized virtio_gpu", output)
        self.assertRegex(output, r"Target NVMe: \d+ reads, 0 writes")
        self.assertEqual(partition_hashes(STATE_TARGET), before)
        self.assertEqual(sha256_file(IMAGE), IMAGE_SHA256)

    def test_original_driver_and_frecon_render_to_host_scanout(self):
        self.assertTrue(IMAGE.is_file(), f"required original Nami image missing: {IMAGE}")
        self.assertTrue(STATE_TARGET.is_file(), f"required writable target missing: {STATE_TARGET}")
        self.assertTrue(STATE_MANIFEST.is_file(), f"required target manifest missing: {STATE_MANIFEST}")
        image_before = sha256_file(IMAGE)
        self.assertEqual(image_before, IMAGE_SHA256)
        manifest = json.loads(STATE_MANIFEST.read_text(encoding="utf-8"))
        self.assertEqual(manifest["format"], "cros-box-writable-diagnostic-target-v1")
        self.assertEqual(manifest["source_sha256"], IMAGE_SHA256)
        self.assertTrue(manifest["non_state_payloads_preserved"])
        original_target_hashes = partition_hashes(STATE_TARGET)
        for name in PRESERVED:
            self.assertEqual(original_target_hashes[name], manifest["partitions"][name]["sha256"])

        with IMAGE.open("rb") as stream:
            image_parts = get_partitions(IMAGE)
            kern_a = image_parts["KERN-A"]
            kern_b = image_parts["KERN-B"]
            kernel, signed_config = extract_kernel(
                read_at(stream, kern_b["start"] * 512, kern_b["sectors"] * 512)
            )
        self.assertEqual(hashlib.sha256(kernel).hexdigest(), KERNEL_SHA256)
        self.assertEqual(kern_a["guid"], get_partitions(STATE_TARGET)["KERN-A"]["guid"])

        kernel_path = ROOT / "build/nami-16883.23-display-test-kern-b-vmlinuz"
        kernel_path.write_bytes(kernel)
        try:
            append = signed_config.replace("%U", kern_a["guid"])
            append = re.sub(r"\binit=/sbin/init\b", "", append).strip()
            append += (
                " console=ttyS0,115200 earlyprintk=serial,ttyS0,115200,keep"
                " loglevel=7 nokaslr noapic pci=conf1"
            )
            guest_script = (
                "exec >/dev/kmsg 2>&1; echo CROSBOX_NAMI_VIRTIO_DIAGNOSTIC; "
                "mount -t proc proc /proc; mount -t sysfs sysfs /sys; "
                "/sbin/modprobe -v virtio_gpu; echo MODPROBE_RC=$?; "
                "mount -t tmpfs tmpfs /run; mkdir -p /run/frecon /dev/pts; "
                "mount -t devpts devpts /dev/pts; "
                "/sbin/frecon --enable-vts --no-login & sleep 1; "
                "if test -L /run/frecon/vt1; then echo FRECON_READY; sleep 3; "
                "echo ORIGINAL_NAMI_FRECON_DIAGNOSTIC >/run/frecon/vt1; "
                "echo WRITE_RC=$?; fi; sleep 60"
            )
            append += ' init=/bin/sh -- -c "' + guest_script + '"'
            runtime = ROOT / "build/cros-box.exe"
            self.assertTrue(runtime.is_file(), f"native Windows VMM missing: {runtime}")
            command = [
                str(runtime), "--kernel", str(kernel_path), "--target", str(STATE_TARGET),
                "--append", append, "--virtio-gpu-2d", "--display", "--run-seconds", "40",
            ]
            LOG.parent.mkdir(parents=True, exist_ok=True)
            captured = None
            with LOG.open("wb") as output:
                process = subprocess.Popen(command, stdout=output, stderr=subprocess.STDOUT, cwd=ROOT)
                try:
                    deadline = time.monotonic() + 35
                    while time.monotonic() < deadline and process.poll() is None:
                        raw = LOG.read_bytes()
                        if (b"WRITE_RC=0" in raw and
                                b"Windows scanout presented 1024x768" in raw):
                            time.sleep(0.5)
                            captured = capture(process.pid)
                            break
                        time.sleep(0.1)
                    self.assertIsNotNone(captured, LOG.read_bytes()[-8000:])
                    self.assertEqual(process.wait(timeout=50), 0, LOG.read_bytes()[-8000:])
                finally:
                    if process.poll() is None:
                        process.kill()
                        process.wait()

            raw = LOG.read_bytes()
            for marker in (
                KERNEL_RELEASE.encode(), b"device-mapper: ioctl: dm-0 (vroot) is ready",
                b"VFS: Mounted root (ext2 filesystem) readonly", b"MODPROBE_RC=0",
                b"[drm] Initialized virtio_gpu", b"Frecon using drm driver virtio_gpu",
                b"FRECON_READY", b"WRITE_RC=0", b"Windows scanout presented 1024x768",
            ):
                self.assertIn(marker, raw)
            for marker in (b"Kernel panic", b"GPU command rejected", b"Windows presenter failed"):
                self.assertNotIn(marker, raw)
            self.assertRegex(raw.decode(errors="replace"), r"Target NVMe: \d+ reads, 0 writes")

            pixels, width, height = captured
            self.assertEqual((width, height), (1024, 768))
            self.assertGreaterEqual(len(set(pixels[i:i + 4] for i in range(0, len(pixels), 4))), 2)
            bright_top = sum(
                pixels[(y * width + x) * 4] != 0
                for y in range(min(80, height)) for x in range(width)
            )
            self.assertGreater(bright_top, 100)
            header = struct.pack("<2sIHHI", b"BM", 54 + len(pixels), 0, 0, 54)
            header += struct.pack("<IiiHHIIiiII", 40, width, -height, 1, 32, 0, len(pixels), 0, 0, 0, 0)
            SCREENSHOT.write_bytes(header + pixels)
        finally:
            kernel_path.unlink(missing_ok=True)

        self.assertEqual(partition_hashes(STATE_TARGET), original_target_hashes)
        self.assertEqual(sha256_file(IMAGE), IMAGE_SHA256, "guest run modified the original recovery image")


if __name__ == "__main__":
    unittest.main()

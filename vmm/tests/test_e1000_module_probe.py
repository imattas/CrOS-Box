"""Opt-in original-guest e1000 module probe.

This is a diagnostic integration test, not a networking-success claim. It
mounts the original ChromeOS root, inventories Google's preserved e1000 module,
and attempts guest-native decompression/loading while recording the first
device-model or kernel-security stop.
"""
import pathlib
import subprocess
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
EXE = ROOT / "vmm/build/cros-box.exe"
LOG = ROOT / "logs/e1000-module-probe.log"
EXPECTED_ELF_SHA256 = "940150232ae273bc1ee3aefa05362d351dedc8e8c3a6dbec02c7eef53f0d5bb8"


def main():
    command = ("console=ttyS0,115200 nokaslr noapic pci=conf1 "
               "root=/dev/nvme0n1p3 ro rdinit=/bin/sh")
    with LOG.open("wb") as output:
        process = subprocess.Popen(
             [str(EXE), "--kernel", str(ROOT / "images/stock-recovery-vmlinuz"),
             "--disk", str(ROOT / "images/chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin"),
             "--nvram", str(ROOT / "images/cros-box-installed.img.e1000mod.nvram"),
             "--append", command, "--serial-stdin", "--e1000-probe",
             "--run-seconds", "12"],
            stdin=subprocess.PIPE, stdout=output, stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic() + 10
            while time.monotonic() < deadline and process.poll() is None:
                data = LOG.read_bytes()
                if b"job control" in data or b"~ #" in data:
                    break
                time.sleep(0.1)
            if process.poll() is None:
                process.stdin.write(
                    b"mount -t proc proc /proc\n"
                    b"mount -t sysfs sysfs /sys\n"
                    b"mount -t devtmpfs devtmpfs /dev\n"
                    b"mkdir -p /mnt\n"
                    b"mount -t ext4 -o ro /dev/nvme0n1p3 /mnt\n"
                    b"echo E1000_MODULE_PATHS\n"
                    b"find /mnt -type f -name 'e1000.ko*' -print\n"
                    b"find /mnt -type f -name 'modules.dep*' -print\n"
                    b"mkdir -p /lib/modules\n"
                    b"mount -o bind /mnt/lib/modules /lib/modules\n"
                    b"echo E1000_MODALIAS\n"
                    b"cat /sys/bus/pci/devices/0000:00:04.0/modalias\n"
                    b"echo E1000_UEVENT\n"
                    b"cat /sys/bus/pci/devices/0000:00:04.0/uevent\n"
                    b"which gzip; which zcat; which insmod\n"
                    b"gzip -dc /mnt/lib/modules/6.6.143-09594-gf1167629f209/kernel/drivers/net/ethernet/intel/e1000/e1000.ko.gz > /tmp/e1000.ko\n"
                    b"sha256sum /tmp/e1000.ko\n"
                    b"insmod /tmp/e1000.ko\n"
                    b"echo E1000_INSMOD_RC=$?\n"
                    b"modprobe e1000\n"
                    b"echo E1000_MODPROBE_RC=$?\n"
                    b"dmesg | tail -n 80\n")
                process.stdin.flush()
            process.wait(timeout=15)
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()
            process.stdin.close()
    data = LOG.read_bytes()
    if process.returncode != 0:
        raise SystemExit(f"guest probe failed: {process.returncode}\n{data[-4000:]!r}")
    if b"E1000_MODULE_PATHS" not in data:
        raise SystemExit(f"guest diagnostic did not reach mounted root\n{data[-4000:]!r}")
    if EXPECTED_ELF_SHA256.encode() not in data:
        raise SystemExit(f"guest module bytes do not match inventory hash\n{data[-4000:]!r}")
    if b"E1000_MODPROBE_RC=0" in data:
        print("Original ChromeOS e1000 module loaded through guest modprobe")
    else:
        print("Original ChromeOS root mounted; module load result recorded")


if __name__ == "__main__":
    main()

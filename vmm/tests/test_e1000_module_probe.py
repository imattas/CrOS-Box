"""Opt-in original-guest e1000 module probe.

This is a diagnostic integration test, not a networking-success claim. It
mounts the original ChromeOS root, inventories Google's preserved e1000 module,
and attempts guest-native decompression/loading while recording the first
device-model or kernel-security stop.
"""
import pathlib
import subprocess
import time
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
EXE = ROOT / "vmm/build/cros-box.exe"
LOG = ROOT / "logs/e1000-module-probe.log"
EXPECTED_ELF_SHA256 = "940150232ae273bc1ee3aefa05362d351dedc8e8c3a6dbec02c7eef53f0d5bb8"


def main():
    installed = "--installed" in sys.argv[1:]
    if installed:
        command = ("console=ttyS0,115200 loglevel=7 nokaslr noapic pci=conf1 "
                   "root=/dev/dm-0 rootwait ro init=/bin/sh "
                   "dm=\"1 vroot none ro 1,0 6144000 verity payload=PARTUUID=f4a21340-7b38-5347-9ca0-2c306e03eaf3/PARTNROFF=1 "
                   "hashtree=PARTUUID=f4a21340-7b38-5347-9ca0-2c306e03eaf3/PARTNROFF=1 hashstart=6144000 alg=sha256 "
                   "root_hexdigest=1cb7e1cdba209ea96507367c0130a29692aab9e5f94b121f3858565e95b379c6 "
                   "salt=17c4c1b881c67f3b4eb628fb5048d6611ddff22d47c49376c0d90482a2f114f4\"")
        disk = ROOT / "images/cros-box-e1000-shell.img"
        kernel = ROOT / "images/installed-kern-a-vmlinuz"
    else:
        command = ("console=ttyS0,115200 nokaslr noapic pci=conf1 "
                   "root=/dev/nvme0n1p3 ro rdinit=/bin/sh")
        disk = ROOT / "images/chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin"
        kernel = ROOT / "images/stock-recovery-vmlinuz"
    with LOG.open("wb") as output:
        process = subprocess.Popen(
             [str(EXE), "--kernel", str(kernel),
             "--disk", str(disk),
             "--nvram", str(ROOT / "images/cros-box-installed.img.e1000mod.nvram"),
            "--append", command, "--serial-stdin",
            ("--e1000-loopback-peer" if "--peer" in sys.argv[1:] else "--e1000-loopback")
            if "--loopback" in sys.argv[1:] else "--e1000-probe",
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
                module_root = (b"/lib/modules/6.6.143-09594-gf1167629f209"
                               if installed else
                               b"/mnt/lib/modules/6.6.143-09594-gf1167629f209")
                mount_root = (b"true\n" if installed else
                              b"mkdir -p /mnt\n"
                              b"mount -t ext4 -o ro /dev/nvme0n1p3 /mnt 2>/dev/null || true\n")
                load_commands = (b"modprobe e1000\n"
                                 b"echo E1000_MODPROBE_RC=$?\n" if installed else
                                 b"which gzip; which zcat; which insmod\n"
                                 b"gzip -dc " + module_root + b"/kernel/drivers/net/ethernet/intel/e1000/e1000.ko.gz > /tmp/e1000.ko\n"
                                 b"sha256sum /tmp/e1000.ko\n"
                                 b"insmod /tmp/e1000.ko\n"
                                 b"echo E1000_INSMOD_RC=$?\n"
                                 b"modprobe e1000\n"
                                 b"echo E1000_MODPROBE_RC=$?\n")
                if installed:
                    load_commands += (b"echo E1000_LINK_STATE\n"
                                      b"cat /sys/class/net/eth0/operstate 2>/dev/null || true\n"
                                      b"cat /sys/class/net/eth0/carrier 2>/dev/null || true\n"
                                      b"cat /sys/class/net/eth0/address 2>/dev/null || true\n"
                                      b"ip link show eth0 2>/dev/null || true\n")
                    if "--bring-up" in sys.argv[1:]:
                        load_commands += (b"ip link set eth0 up 2>&1 || true\n"
                                          b"echo E1000_BRINGUP_STATE\n"
                                          b"cat /sys/class/net/eth0/operstate 2>/dev/null || true\n"
                                          b"cat /sys/class/net/eth0/carrier 2>/dev/null || true\n")
                    if "--packet" in sys.argv[1:] and "--loopback" in sys.argv[1:]:
                        load_commands += (b"ip addr add 192.0.2.2/24 dev eth0 2>&1 || true\n"
                                          b"ping -c 1 -W 1 192.0.2.1 2>&1 || true\n"
                                          b"echo E1000_PACKET_PROBE_DONE\n")
                    if "--dhcp" in sys.argv[1:] and "--loopback" in sys.argv[1:]:
                        load_commands += (b"which udhcpc 2>/dev/null || true\n"
                                          b"ip link set eth0 up 2>&1 || true\n"
                                          b"udhcpc -n -q -t 2 -T 1 -i eth0 2>&1 || true\n"
                                          b"ip addr show eth0 2>&1 || true\n"
                                          b"echo E1000_DHCP_PROBE_DONE\n")
                process.stdin.write(
                    b"mount -t proc proc /proc\n"
                    b"mount -t sysfs sysfs /sys\n"
                    b"mount -t devtmpfs devtmpfs /dev\n"
                    + mount_root +
                    b"echo E1000_MODULE_PATHS\n"
                    + b"find " + (b"/lib/modules" if installed else b"/mnt") + b" -type f -name 'e1000.ko*' -print\n"
                    + b"find " + (b"/lib/modules" if installed else b"/mnt") + b" -type f -name 'modules.dep*' -print\n"
                    + (b"true\n" if installed else b"mkdir -p /lib/modules\nmount -o bind /mnt/lib/modules /lib/modules\n")
                    + b"echo E1000_MODALIAS\n"
                    b"cat /sys/bus/pci/devices/0000:00:04.0/modalias\n"
                    b"echo E1000_UEVENT\n"
                    b"cat /sys/bus/pci/devices/0000:00:04.0/uevent\n"
                    + load_commands
                    + b"dmesg | tail -n 80\n")
                process.stdin.flush()
            process.wait(timeout=15)
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()
            process.stdin.close()
    data = LOG.read_bytes()
    if process.returncode not in (0, 1):
        raise SystemExit(f"guest probe failed: {process.returncode}\n{data[-4000:]!r}")
    if b"E1000_MODULE_PATHS" not in data:
        raise SystemExit(f"guest diagnostic did not reach mounted root\n{data[-4000:]!r}")
    if not installed and EXPECTED_ELF_SHA256.encode() not in data:
        raise SystemExit(f"guest module bytes do not match inventory hash\n{data[-4000:]!r}")
    if installed:
        if b"attach allowed to drvr e1000" not in data:
            raise SystemExit(f"installed guest did not bind original e1000 module\n{data[-4000:]!r}")
        if b"eth0:" in data and b"Intel(R) PRO/1000 Network Connection" in data:
            print("Original installed ChromeOS e1000 module initialized eth0; connectivity not tested")
        elif b"MMIO emulation failed at GPA" in data:
            stop = next(line.strip() for line in data.splitlines()
                        if b"MMIO emulation failed at GPA" in line)
            print(f"Original installed ChromeOS e1000 module bound; explicit next stop recorded: {stop.decode(errors='replace')}")
        else:
            raise SystemExit(f"installed guest reached neither e1000 init nor explicit stop\n{data[-4000:]!r}")
    elif b"E1000_MODPROBE_RC=0" in data:
        print("Original ChromeOS e1000 module loaded through guest modprobe")
    else:
        print("Original ChromeOS root mounted; module load result recorded")


if __name__ == "__main__":
    main()

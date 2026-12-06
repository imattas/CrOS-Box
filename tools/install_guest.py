"""Run Google's original installer inside CrOS-Box against a separate virtual disk.

The named target image WILL be repartitioned. The source stays read-only. This
tool only attaches regular image files through CrOS-Box; no host disks are used.
"""
import argparse
import json
from pathlib import Path
import re
import subprocess
import time
from output_paths import validate_outputs

ROOT = Path(__file__).resolve().parents[1]

DEFAULT_RECOVERY = ROOT/'images/chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin'
DEFAULT_KERNEL = ROOT/'images/stock-recovery-vmlinuz'
DEFAULT_FLASH = ROOT/'images/gumboz-stock-ap.bin'

def command(target: Path, seconds: int, recovery_image: Path = None, kernel: Path = None,
            flash_image: Path = None):
    target = target.resolve(strict=True)
    if not target.is_file(): raise ValueError('Target must be an existing image file')
    flash = Path(flash_image).resolve(strict=True) if flash_image is not None else DEFAULT_FLASH.resolve(strict=True)
    recovery = Path(recovery_image).resolve(strict=True) if recovery_image is not None else DEFAULT_RECOVERY
    boot_kernel = Path(kernel).resolve(strict=True) if kernel is not None else DEFAULT_KERNEL
    if target.samefile(flash) or target.samefile(recovery) or target.samefile(boot_kernel):
        raise ValueError('Target aliases a preserved source image')
    return [str(ROOT/'build/cros-box.exe'), '--kernel', str(boot_kernel),
            '--disk', str(recovery),
            '--flash-readonly', str(flash),
            '--target', str(target), '--nvram', str(target.with_suffix(target.suffix + '.nvram')), '--append',
            'console=ttyS0,115200 nokaslr noapic pci=conf1 root=/dev/nvme0n1p3 ro rdinit=/bin/sh cros_secure=1',
            '--serial-stdin', '--run-seconds', str(seconds)]
def install(target: Path, seconds: int, prefix: Path = ROOT/'logs/cros-box-install',
            recovery_image: Path = None, kernel: Path = None, flash_image: Path = None):
    target = target.resolve(strict=True)
    args = command(target, seconds, recovery_image, kernel, flash_image)
    log = Path(str(prefix)+'.log')
    outputs = [log, Path(str(prefix)+'-command.json'), Path(str(prefix)+'-commands.sh')]
    protected = [args[args.index(option)+1] for option in ('--kernel','--disk','--target','--nvram','--flash-readonly')]
    validate_outputs(outputs, protected)
    log.parent.mkdir(parents=True, exist_ok=True)
    script = b'''mount -t sysfs sysfs /sys
mount -t proc proc /proc
mount -t devtmpfs devtmpfs /dev
mkdir -p /mnt
mount -t ext4 -o ro /dev/nvme0n1p3 /mnt
mount --bind /sys /mnt/sys
mount --bind /proc /mnt/proc
mount --bind /dev /mnt/dev
mount -t tmpfs tmpfs /mnt/tmp
mount -t tmpfs tmpfs /mnt/run
mkdir -p /mnt/run/lock
mount -t tmpfs tmpfs /mnt/var
mount -t ext4 -o ro /dev/nvme0n1p1 /mnt/mnt/stateful_partition
chroot /mnt /usr/sbin/chromeos-install --dst /dev/nvme1n1 --yes --target_bios secure
status=$?; sync; echo CROSBOX_INSTALL_RESULT=$status
'''
    print(f'Installing to virtual image {target}; log: {log}', flush=True)
    Path(str(prefix)+'-command.json').write_text(json.dumps(args, indent=2)+'\n')
    Path(str(prefix)+'-commands.sh').write_bytes(script)
    with log.open('wb') as output:
        process = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=output, stderr=output)
        try:
            ready_by = time.monotonic()+20
            while process.poll() is None and time.monotonic()<ready_by:
                if b'job control' in log.read_bytes():
                    break
                time.sleep(.1)
            else:
                raise RuntimeError('Recovery shell did not become ready')
            process.stdin.write(script)
            process.stdin.flush()
            while process.poll() is None:
                data = log.read_bytes()
                result = re.search(rb'[\r\n]CROSBOX_INSTALL_RESULT=(\d+)[\r\n]', data)
                if result:
                    code = int(result[1])
                    print(f'Original installer exit status: {code}', flush=True)
                    return code
                time.sleep(1)
            raise RuntimeError('VM ended before installer result; inspect log')
        finally:
            # Only after the guest sync/result, a failure, or external interrupt.
            # NVMe write completions are persisted and OS teardown closes handles.
            if process.poll() is None:
                process.terminate()
            process.wait(timeout=10)
            process.stdin.close()

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--target', required=True, type=Path)
    parser.add_argument('--seconds', type=int, default=1800)
    parser.add_argument('--log-prefix', type=Path, default=ROOT/'logs/cros-box-install')
    parser.add_argument('--recovery-image', type=Path,
                        help='recovery disk image; default preserves the original installer input')
    parser.add_argument('--kernel', type=Path,
                        help='kernel extracted from the selected recovery image; default preserves the original input')
    parser.add_argument('--flash-image', type=Path,
                        help='matching board AP firmware attached read-only; default preserves the original Gumboz input')
    args = parser.parse_args()
    if not 30 <= args.seconds <= 86400:
        parser.error('--seconds must be between 30 and 86400')
    raise SystemExit(install(args.target, args.seconds, args.log_prefix,
                             args.recovery_image, args.kernel, args.flash_image))

"""Diagnostic direct boot of installed original kernel/root with persistent TPM."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from inspect_installed import extract_kernel, gpt, read_at
from output_paths import validate_outputs
from select_boot_kernel import select_kernel

ROOT = Path(__file__).resolve().parents[2]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--create-tpm', action='store_true', help='explicit first manufacture; refuses existing file')
    parser.add_argument('--seconds', type=int, default=30)
    parser.add_argument('--tpm-file', type=Path, help='defaults to DISK.tpm-v2')
    parser.add_argument('--disk', type=Path, default=ROOT/'images/cros-box-installed.img')
    parser.add_argument('--kernel-file', type=Path, default=ROOT/'images/installed-kern-a-vmlinuz')
    parser.add_argument('--log-prefix', type=Path, help='separate command/log paths for an independent installation')
    parser.add_argument('--verified-gpt', action='store_true', help='host-side GPT/signature gate; successful slots only, no rollback or firmware execution')
    args = parser.parse_args()
    if not 1 <= args.seconds <= 86400: parser.error('seconds must be 1..86400')
    disk = args.disk.resolve(strict=True)
    tpm_file = args.tpm_file or Path(str(disk)+'.tpm-v2')
    selection = select_kernel(disk) if args.verified_gpt else None
    if selection:
        kern,kernel,config=selection['partition'],selection['kernel'],selection['config']
    else:
        with disk.open('rb') as f:
            parts = gpt(f, disk.stat().st_size, 1)
            kern = next(p for p in parts if p['name'] == 'KERN-A')
            kernel, config = extract_kernel(read_at(f, kern['start'] * 512, kern['sectors'] * 512))
    image = args.kernel_file.resolve(strict=True)
    if hashlib.sha256(image.read_bytes()).digest() != hashlib.sha256(kernel).digest():
        raise RuntimeError('Extracted installed kernel differs from original partition')
    if 'rdinit=' in config or 'init=/sbin/init' not in config or 'root_hexdigest=' not in config:
        raise RuntimeError('Unexpected installed kernel configuration')
    cmd = [str(ROOT / 'vmm/build/cros-box.exe'), '--kernel', str(image), '--target', str(disk),
           '--nvram', str(disk) + '.nvram', '--tpm-create' if args.create_tpm else '--tpm-state',
           str(tpm_file.resolve()), '--tpm-os-handoff', '--append', config.replace('%U', kern['guid']) +
           ' console=ttyS0,115200 nokaslr noapic pci=conf1', '--run-seconds', str(args.seconds)]
    logs = ROOT / 'logs'
    logs.mkdir(exist_ok=True)
    command_path = Path(str(args.log_prefix)+'-command.json') if args.log_prefix else logs/'installed-tpm-command.json'
    log_path = Path(str(args.log_prefix)+'.log') if args.log_prefix else logs/'cros-box-installed-tpm.log'
    selection_path = Path(str(args.log_prefix)+'-selection.json') if args.log_prefix else logs/'installed-tpm-selection.json'
    outputs=[command_path,log_path]+([selection_path] if selection else [])
    validate_outputs(outputs, [disk, image, tpm_file, Path(str(disk)+'.nvram'), ROOT/'images/gumboz-stock-ap.bin'])
    if selection: selection_path.write_text(json.dumps(selection['evidence'],indent=2)+'\n')
    command_path.write_text(json.dumps(cmd, indent=2) + '\n')
    with log_path.open('wb') as log:
        result = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, timeout=args.seconds + 20)
    print(log_path)
    return result.returncode

if __name__ == '__main__': raise SystemExit(main())

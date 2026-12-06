"""Diagnostic direct boot of installed original kernel/root with persistent TPM."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
from contextlib import contextmanager, ExitStack
from inspect_installed import extract_kernel, gpt, read_at
from output_paths import validate_outputs
from select_boot_kernel import FIRMWARE_PROFILES, firmware_profile_path, select_kernel

ROOT = Path(__file__).resolve().parents[1]

@contextmanager
def selected_kernel_image(kernel, asserted_file=None):
    """Materialize the caller's already verified bytes for the native loader.

    An optional file is an equality assertion only; it is never the launch input.
    The private file remains alive until the synchronous VM run has finished.
    """
    if asserted_file is not None:
        path=Path(asserted_file)
        if path.stat().st_size!=len(kernel) or hashlib.sha256(path.read_bytes()).digest()!=hashlib.sha256(kernel).digest():
            raise RuntimeError('Extracted installed kernel differs from original partition')
    with tempfile.TemporaryDirectory(prefix='cros-box-selected-kernel-') as directory:
        image=Path(directory)/'vmlinuz'
        with image.open('xb') as stream: stream.write(kernel)
        yield image

def run(resources):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--create-tpm', action='store_true', help='explicit first manufacture; refuses existing file')
    parser.add_argument('--seconds', type=int, default=30)
    parser.add_argument('--gpu-probe', action='store_true', help='experimental partial GPU; stops at unsupported hardware access')
    parser.add_argument('--reserve-top-mib', type=int, help='diagnostic E820 reservation; does not attach a GPU')
    parser.add_argument('--tpm-file', type=Path, help='defaults to DISK.tpm-v2')
    parser.add_argument('--disk', type=Path, default=ROOT/'images/cros-box-installed.img')
    parser.add_argument('--kernel-file', type=Path, help='legacy loader input; with --verified-gpt, optional equality assertion only')
    parser.add_argument('--log-prefix', type=Path, help='separate command/log paths for an independent installation')
    parser.add_argument('--verified-gpt', action='store_true', help='host-side GPT/signature gate; not firmware execution or rollback protection')
    parser.add_argument('--verified-gpt-profile', choices=sorted(FIRMWARE_PROFILES), default='gumboz',
                        help='exact pinned AP trust bundle used with --verified-gpt (default: gumboz)')
    parser.add_argument('--verified-gpt-state-copy', type=Path, help='private writable disk copy for persistent GPT trial/bad-slot state; requires --verified-gpt')
    args = parser.parse_args()
    if not 1 <= args.seconds <= 86400: parser.error('seconds must be 1..86400')
    if args.reserve_top_mib is not None and not 1 <= args.reserve_top_mib <= 2047:
        parser.error('reserve-top-mib must be 1..2047')
    disk = args.disk.resolve(strict=True)
    if args.verified_gpt_state_copy and not args.verified_gpt:
        parser.error('--verified-gpt-state-copy requires --verified-gpt')
    tpm_file = args.tpm_file or Path(str(disk)+'.tpm-v2')
    logs = ROOT / 'logs'
    command_path = Path(str(args.log_prefix)+'-command.json') if args.log_prefix else logs/'installed-tpm-command.json'
    log_path = Path(str(args.log_prefix)+'.log') if args.log_prefix else logs/'cros-box-installed-tpm.log'
    selection_path = Path(str(args.log_prefix)+'-selection.json') if args.log_prefix else logs/'installed-tpm-selection.json'
    outputs=[command_path,log_path]+([selection_path] if args.verified_gpt else [])
    profile_ap=firmware_profile_path(args.verified_gpt_profile)
    protected=[disk,tpm_file,Path(str(disk)+'.nvram'),profile_ap]
    if args.kernel_file: protected.append(args.kernel_file)
    if args.verified_gpt_state_copy:
        state_copy=args.verified_gpt_state_copy.resolve()
        validate_outputs([state_copy],protected)
        protected.extend([state_copy,Path(str(state_copy)+'.cros-box-state.json')])
    # Reject aliases before initializing the private target copy or changing
    # its retry state.
    validate_outputs(outputs,protected)
    selection = select_kernel(disk,args.verified_gpt_state_copy,args.verified_gpt_profile) if args.verified_gpt else None
    if selection:
        kern,kernel,config=selection['partition'],selection['kernel'],selection['config']
    else:
        with disk.open('rb') as f:
            parts = gpt(f, disk.stat().st_size, 1)
            kern = next(p for p in parts if p['name'] == 'KERN-A')
            kernel, config = extract_kernel(read_at(f, kern['start'] * 512, kern['sectors'] * 512))
    if selection:
        image = resources.enter_context(selected_kernel_image(kernel,args.kernel_file))
        selection['evidence']['kernel_transport']='Private temporary file of the verified selected bytes; removed after VM exit'
    else:
        image = (args.kernel_file or ROOT/'images/installed-kern-a-vmlinuz').resolve(strict=True)
        if image.stat().st_size!=len(kernel) or hashlib.sha256(image.read_bytes()).digest() != hashlib.sha256(kernel).digest():
            raise RuntimeError('Extracted installed kernel differs from original partition')
    if 'rdinit=' in config or 'init=/sbin/init' not in config or 'root_hexdigest=' not in config:
        raise RuntimeError('Unexpected installed kernel configuration')
    target_disk=Path(selection['state_disk']) if selection and args.verified_gpt_state_copy else disk
    cmd = [str(ROOT / 'build/cros-box.exe'), '--kernel', str(image), '--target', str(target_disk),
           '--nvram', str(disk) + '.nvram', '--tpm-create' if args.create_tpm else '--tpm-state',
           str(tpm_file.resolve()), '--tpm-os-handoff', '--append', config.replace('%U', kern['guid']) +
           ' console=ttyS0,115200 nokaslr noapic pci=conf1', '--run-seconds', str(args.seconds)]
    if args.gpu_probe: cmd.append('--gpu-probe')
    if args.reserve_top_mib is not None: cmd.extend(['--reserve-top-mib',str(args.reserve_top_mib)])
    logs.mkdir(exist_ok=True)
    protected=[disk,image,tpm_file,Path(str(disk)+'.nvram'),profile_ap]
    if selection and args.verified_gpt_state_copy:
        protected.extend([target_disk,Path(str(target_disk)+'.cros-box-state.json')])
    if args.kernel_file: protected.append(args.kernel_file)
    validate_outputs(outputs, protected)
    if selection: selection_path.write_text(json.dumps(selection['evidence'],indent=2)+'\n')
    command_path.write_text(json.dumps(cmd, indent=2) + '\n')
    with log_path.open('wb') as log:
        result = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, timeout=args.seconds + 20)
    print(log_path)
    return result.returncode

def main():
    with ExitStack() as resources:
        return run(resources)

if __name__ == '__main__': raise SystemExit(main())

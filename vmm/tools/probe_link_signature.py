"""Hash-checked original instruction slice; no Intel callback/boot completion."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import zlib

ROOT = Path(__file__).resolve().parents[2]


def digest(data):
    return hashlib.sha256(data).hexdigest()


def main():
    report = ROOT / 'logs/link-signature-breakpoint.json'
    report.write_text(json.dumps({'status': 'incomplete'}) + '\n')
    kernel = (ROOT / 'images/link-kern-b-vmlinuz').read_bytes()
    if digest(kernel) != 'c774d88b666f65c9bb4e3076069eaddea70438cfaa1aee87c57cd5e67169e105':
        raise ValueError('Kernel hash mismatch')
    elf = zlib.decompress(kernel[13945:], 31)
    if digest(elf) != 'e9720b9eeec1e7776f5563ab174fafa3c94b39836b5a2cd50f13b7370ae318f6':
        raise ValueError('ELF hash mismatch')
    phoff = struct.unpack_from('<Q', elf, 32)[0]
    width, count = struct.unpack_from('<HH', elf, 54)
    page_address = 0xffffffff8154d000
    matches = []
    for i in range(count):
        typ, _, off, va, _, size, _, _ = struct.unpack_from('<IIQQQQQQ', elf, phoff + width*i)
        if typ == 1 and va <= page_address and page_address + 4096 <= va + size:
            at = off + page_address - va
            matches.append(elf[at:at+4096])
    if len(matches) != 1:
        raise ValueError('Ambiguous original page')
    page = matches[0]
    if page[0x23b:0x248].hex() != 'bf8b00000031c089f989c20f30':
        raise ValueError('Unexpected original instructions')
    if page[0x1b0:0x1ce].hex() != '554889e5415453803f064989fc77087542807f020c763cb9a00100000f32':
        raise ValueError('Unexpected callback prefix')
    target = ROOT / 'logs/link-signature-original-page.bin'
    target.write_bytes(page)
    source = ROOT / 'vmm/tools/whp_link_signature_probe.c'
    exe = ROOT / 'vmm/build/whp-link-signature-probe.exe'
    source_hash = digest(source.read_bytes())
    compile_command = ['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                       str(source), '-lwinhvplatform', '-o', str(exe)]
    subprocess.run(compile_command, check=True, timeout=60)
    exe_hash = digest(exe.read_bytes())
    result = subprocess.run([str(exe), str(target)], capture_output=True, text=True, timeout=10)
    (ROOT / 'logs/link-signature-breakpoint.log').write_text(result.stdout + result.stderr)
    print(result.stdout + result.stderr, end='')
    result.check_returncode()
    callback = subprocess.run([str(exe), str(target), '--callback-entry'],
                              capture_output=True, text=True, timeout=10)
    (ROOT / 'logs/link-intel-callback-entry.log').write_text(callback.stdout + callback.stderr)
    print(callback.stdout + callback.stderr, end='')
    callback.check_returncode()
    if digest(source.read_bytes()) != source_hash or digest(exe.read_bytes()) != exe_hash:
        raise ValueError('Probe changed during execution')
    if target.read_bytes() != page or (ROOT / 'images/link-kern-b-vmlinuz').read_bytes() != kernel:
        raise ValueError('Input changed during execution')
    report.write_text(json.dumps({
        'status': 'passed', 'scope': 'Isolated original instruction slice with synthetic entry state',
        'kernel_sha256': digest(kernel), 'elf_sha256': digest(elf), 'page_sha256': digest(page),
        'source_sha256': source_hash, 'executable_sha256': exe_hash,
        'entry': '0xffffffff8154d23b', 'stop_before_wrmsr': '0xffffffff8154d246',
        'compile_command': compile_command, 'exit': result.returncode,
        'output': result.stdout, 'limits': ['No Intel CPU profile', 'No full callback execution',
                                          'No MSR completion', 'No kernel boot'],
        'callback_entry': {'entry': '0xffffffff8154d1b0', 'stop': '0xffffffff8154d1cc',
                           'synthetic_cpuinfo': {'family': 6, 'model': 58},
                           'expected': 'Native #GP(0) at IA32_MISC_ENABLE read',
                           'exit': callback.returncode, 'output': callback.stdout},
    }, indent=2) + '\n')


if __name__ == '__main__':
    main()

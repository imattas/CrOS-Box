"""Join original-kernel provenance with the same-VP CPUID/MSR diagnostic."""
import hashlib
import json
from pathlib import Path
import struct
import zlib
from inspect_installed import gpt, read_at, extract_kernel

ROOT = Path(__file__).resolve().parents[2]


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main():
    output = ROOT/'logs/link-cpu-identity-audit.json'
    output.unlink(missing_ok=True)
    image = ROOT/'images/chromeos_10895.78.0_link_recovery_stable-channel_mp-v5.bin'
    image_hash = digest(image)
    if image_hash != '577740062673923b63e03558171863ef8c17ea4194dd69f835a54126c8f48571':
        raise ValueError('Unexpected recovery image')
    with image.open('rb') as stream:
        parts = gpt(stream, image.stat().st_size, 1)
        part = next(p for p in parts if p['name'] == 'KERN-B')
        kernel, args = extract_kernel(read_at(stream, part['start']*512, part['sectors']*512))
    if kernel != (ROOT/'images/link-kern-b-vmlinuz').read_bytes():
        raise ValueError('Boot kernel differs from original KERN-B extraction')
    elf = zlib.decompress(kernel[13945:], 31)
    if hashlib.sha256(elf).hexdigest() != 'e9720b9eeec1e7776f5563ab174fafa3c94b39836b5a2cd50f13b7370ae318f6':
        raise ValueError('Unexpected original ELF')
    ip = 0xffffffff8154d8ab
    phoff = struct.unpack_from('<Q', elf, 32)[0]
    width, count = struct.unpack_from('<HH', elf, 54)
    matches = []
    for i in range(count):
        typ, _, offset, address, _, size, _, _ = struct.unpack_from('<IIQQQQQQ', elf, phoff+i*width)
        if typ == 1 and address <= ip-5 and ip+2 <= address+size:
            at = offset+ip-address
            matches.append(elf[at-5:at+2].hex())
    if matches != ['b9150001c00f32']:
        raise ValueError('Stopped RIP does not map to original HWCR RDMSR')
    report = json.loads((ROOT/'logs/link-msr-stop.json').read_text())
    if (report['log_sha256'] != digest(ROOT/'logs/link-msr-stop.log') or
            report['executable_sha256'] != digest(ROOT/'vmm/build/cros-box.exe') or
            report['kernel_sha256'] != hashlib.sha256(kernel).hexdigest() or
            report['exit_code'] != 1):
        raise ValueError('MSR diagnostic evidence is stale or inconsistent')
    identity = report['same_vp_cpuid_at_msr_stop']
    if identity['vendor'] != 'AuthenticAMD' or identity['signature'] != '0xa60f12':
        raise ValueError('Current diagnostic CPU differs from recorded investigation')
    pins = {
        'downloads/link-cpu-common.c': '2a323028c0213704c6eb767cfa9bd0c5bdd3f770d9a01f35ecbb7237bf2ca18c',
        'downloads/link-cpu-amd.c': 'db213ca1629d0152c3ed1065a64a24f94b0d8754d0a7d1ad1536ca5e1a4cd8ab',
    }
    for path, sha in pins.items():
        if digest(ROOT/path) != sha:
            raise ValueError('Kernel CPU source changed: '+path)
    result = {
        'scope': 'Current native WHP diagnostic identity; no Intel profile or MSR emulation',
        'recovery_sha256': image_hash, 'kernel_sha256': hashlib.sha256(kernel).hexdigest(),
        'partition': part, 'original_boot_arguments': args,
        'fault_rip': hex(ip), 'original_instruction_bytes': matches[0],
        'identity': identity, 'diagnostic_sha256': digest(ROOT/'logs/link-msr-stop.json'),
        'source_pins': pins,
        'source_correlation': 'common.c selects vendor callbacks; amd.c bsp_init_amd reads HWCR when constant TSC and family/model checks hold',
        'conclusion': 'The original Link kernel is running on the default AMD-backed diagnostic machine, not an Intel Link CPU profile',
        'not_proven': ['Complete CPUID feature consistency', 'Intel execution compatibility', 'AHCI discovery or root mount'],
    }
    output.write_text(json.dumps(result, indent=2)+'\n')
    print('Original Link KERN-B, fault instruction and same-VP AMD identity verified')
    print(output)


if __name__ == '__main__':
    main()

"""Extract pinned original Link U-Boot segments and audit pre-kernel finalization.

No loading, guest execution, signature verification, or firmware handoff claim.
"""
import hashlib
import json
import lzma
import struct
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from inspect_link_static_pci import ROOT, AP_SHA256

COMMIT = '3110373eb3d2482e0d96f7a359cdd1cfc319364e'
SOURCE_PINS = {
    'link-original-uboot-coreboot.c': '522ea02b7cd3bcc7b9ec2dff162f05fd1378ee523ce06dbeb68ef01681da1ac3',
    'link-uboot-arch-x86-lib-zimage.c': 'c46d1f2c348b45e028f728e1eb1f87d7ffaf64492fe4282037adca9d1c09ce4c',
    'link-uboot-cros-lib-boot_kernel.c': 'bcf719261e032ac7355dabba095b5cb76fedf96dce781f2e997b5290b9139858',
    'link-uboot-cros-coreboot-legacy.c': 'ff98184e6974f05ccbd78e9b28e574b9f85b2ef7ae933e4a41b242997a0c48ed',
    'link-uboot-commit.json': 'ce9f583939c58b53b2ae6978ee074528f8911103969ebff48d9909de4ec92f80',
}
SEGMENTS = [
    (0x434f4445, 1, 84, 0x1110000, 115976, 351312),
    (0x44415441, 1, 116060, 0x1165c50, 4410, 35424),
    (0x454e5452, 0, 0, 0x1110008, 0, 0),
]
HASHES = ['1808552f71958e155c7cc9c03827aca327b7a0dca1926ad45a70f6afa93bf4ab',
          'dbfc903fc0421c3429bf0974685703b963ced63e2595f5c1f229b7b2ac8955df']


def main():
    image = (ROOT / 'images/link-stock-ap.bin').read_bytes()
    if hashlib.sha256(image).hexdigest() != AP_SHA256:
        raise ValueError('Unexpected AP image')
    for name, digest in SOURCE_PINS.items():
        if hashlib.sha256((ROOT / 'downloads' / name).read_bytes()).hexdigest() != digest:
            raise ValueError('Source changed: ' + name)
    commit = json.loads((ROOT / 'downloads/link-uboot-commit.json').read_text())
    if commit['commit'] != COMMIT:
        raise ValueError('Unexpected source commit')
    at = 0x73c880
    size, kind, attrs, offset = struct.unpack_from('>4I', image, at + 8)
    if (image[at:at+8] != b'LARCHIVE' or (size, kind, attrs) != (120470, 0x20, 0) or
            not 24 < offset < 512 or image[at+24:at+offset].split(b'\0')[0] != b'fallback/payload' or
            at+offset+size > len(image)):
        raise ValueError('Unexpected CBFS payload header')
    payload = image[at+offset:at+offset+size]
    if [struct.unpack_from('>IIIQII', payload, n*28) for n in range(3)] != SEGMENTS:
        raise ValueError('Unexpected payload segment table')
    expanded = []
    for segment, digest in zip(SEGMENTS, HASHES):
        _, _, start, _, stored, memory = segment
        decoder = lzma.LZMADecompressor(format=lzma.FORMAT_ALONE)
        raw = decoder.decompress(payload[start:start+stored], max_length=memory+1)
        if (not decoder.eof or decoder.unused_data or len(raw)>memory or
                hashlib.sha256(raw).hexdigest() != digest):
            raise ValueError('Unexpected expanded payload segment')
        expanded.append(raw)
    code = expanded[0]
    banner = b'U-Boot 2011.12-g3110373 (Nov 18 2015 - 13:04:37)'
    if banner not in code or code[0x35b06:0x35b06+19] != b'Finalizing Coreboot':
        raise ValueError('Unexpected payload identity or cleanup string')
    cs = Cs(CS_ARCH_X86, CS_MODE_32)
    cleanup = list(cs.disasm(code[0x310:0x35f], 0x1110310))
    handoff = list(cs.disasm(code[0x25e7:0x261c], 0x11125e7))
    required = {
        0x1110310: ('mov', 'eax, 0xfe'),
        0x1110317: ('rdmsr', ''),
        0x111031d: ('lea', 'ecx, [eax + eax + 0x200]'),
        0x1110324: ('rdmsr', ''),
        0x1110326: ('cmp', 'al, 5'),
        0x1110328: ('jne', '0x111034d'),
        0x111033d: ('wrmsr', ''),
        0x1110340: ('wrmsr', ''),
        0x111034d: ('push', '0x1145b06'),
        0x1110357: ('mov', 'al, 0xcb'),
        0x1110359: ('out', '0xb2, al'),
        0x11125f1: ('call', '0x1110310'),
        0x111260a: ('xor', 'edi, edi'),
        0x111260c: ('xor', 'ebx, ebx'),
        0x1112614: ('mov', 'ebp, 0'),
        0x1112619: ('cli', ''),
        0x111261a: ('jmp', 'eax'),
    }
    decoded = {i.address: (i.mnemonic, i.op_str) for i in cleanup + handoff}
    if (sum(i.size for i in cleanup) != 0x4f or sum(i.size for i in handoff) != 0x35 or
            any(decoded.get(a) != v for a, v in required.items())):
        raise ValueError('Unexpected original cleanup/handoff instructions')
    if code[0x10a31:0x10a36] != bytes.fromhex('e8b11bffff'):
        raise ValueError('Unexpected ChromeOS boot_zimage call site')
    paths = ['logs/link-original-payload-code.bin', 'logs/link-original-payload-data.bin']
    for path, raw in zip(paths, expanded):
        (ROOT / path).write_bytes(raw)
    result = {
        'scope': 'Original payload extraction and static finalization path; no guest execution',
        'ap_sha256': AP_SHA256, 'cbfs_header_offset': hex(at), 'cbfs_name': 'fallback/payload',
        'payload_sha256': hashlib.sha256(payload).hexdigest(), 'entry': '0x1110008',
        'banner': banner.decode(), 'source_commit': COMMIT,
        'source_match_limit': 'Banner commit resolves to pinned sources; not a reproducible build attestation',
        'segments': [{'type': 'CODE' if i==0 else 'DATA', 'load': hex(s[3]),
                      'stored_bytes': s[4], 'declared_memory_bytes': s[5],
                      'expanded_bytes': len(expanded[i]), 'sha256': HASHES[i], 'path': paths[i]}
                     for i, s in enumerate(SEGMENTS[:2])],
        'instructions': [{'address': hex(i.address), 'bytes': i.bytes.hex(),
                          'instruction': (i.mnemonic+' '+i.op_str).strip()} for i in cleanup+handoff],
        'static_path': ['ChromeOS boot_kernel prepares boot parameters and calls boot_zimage',
                        'boot_zimage calls board_final_cleanup before kernel jump',
                        'cleanup examines last variable MTRR and removes it if write-protected',
                        'cleanup sends 0xcb to APM port 0xb2',
                        'boot_zimage clears EDI/EBX/EBP, disables interrupts and jumps through EAX'],
        'chromeos_call_site': '0x1120a31',
        'source_urls': ['https://chromium.googlesource.com/chromiumos/third_party/u-boot/+/'+COMMIT+'/'+p
                        for p in ['arch/x86/cpu/coreboot/coreboot.c', 'arch/x86/lib/zimage.c',
                                  'cros/lib/boot_kernel.c', 'cros/coreboot/legacy.c']],
        'source_artifacts': SOURCE_PINS,
        'limits': ['No original SMI/SMM execution or RSM demonstrated',
                   'No actual kernel jump, kernel selection or signature enforcement demonstrated',
                   'CODE expansion is shorter than declared memory; loader treatment of the tail is not emulated',
                   'Alternate legacy payload is separate from this fallback/payload and can also use cleanup'],
    }
    output = ROOT / 'docs/link-payload-finalization.json'
    output.write_text(json.dumps(result, indent=2)+'\n')
    print('Original U-Boot payload pinned; pre-kernel cleanup and APMC finalization verified statically')
    print(output)


if __name__ == '__main__':
    main()

"""Locate Intel/AMD callbacks in the original stripped Link kernel, without execution."""
import ctypes
import hashlib
import json
from pathlib import Path
import struct
import zlib
from capstone import Cs, CS_ARCH_X86, CS_MODE_64

ROOT = Path(__file__).resolve().parents[1]
PINS = {
    'images/link-kern-b-vmlinuz': 'c774d88b666f65c9bb4e3076069eaddea70438cfaa1aee87c57cd5e67169e105',
    'downloads/link-cpu-descriptor.h': '2c1dcab4234676f1cd210e61766a492affad60c99a30f54a70c2edf26eb1dd7f',
    'downloads/link-cpu-intel.c': 'f049b62bbfe94196493fbdd18af13e8fd40f5616e066efb4bb4b982648db49c7',
    'downloads/link-cpu-amd.c': 'db213ca1629d0152c3ed1065a64a24f94b0d8754d0a7d1ad1536ca5e1a4cd8ab',
}


class Model(ctypes.LittleEndianStructure):
    _fields_ = [('vendor', ctypes.c_int32), ('family', ctypes.c_int32),
                ('names', ctypes.c_uint64*16)]


class Device(ctypes.LittleEndianStructure):
    _fields_ = [('vendor', ctypes.c_uint64), ('ident', ctypes.c_uint64*2),
                ('models', Model*4), ('early', ctypes.c_uint64), ('bsp', ctypes.c_uint64),
                ('init', ctypes.c_uint64), ('identify', ctypes.c_uint64),
                ('tlb', ctypes.c_uint64), ('cache', ctypes.c_uint64), ('vendor_id', ctypes.c_int32)]


def main():
    for path, expected in PINS.items():
        if hashlib.sha256((ROOT/path).read_bytes()).hexdigest() != expected:
            raise ValueError('Changed evidence: '+path)
    assert ctypes.sizeof(Model) == 136 and ctypes.sizeof(Device) == 624
    assert Device.early.offset == 568 and Device.bsp.offset == 576
    elf = zlib.decompress((ROOT/'images/link-kern-b-vmlinuz').read_bytes()[13945:], 31)
    assert hashlib.sha256(elf).hexdigest() == 'e9720b9eeec1e7776f5563ab174fafa3c94b39836b5a2cd50f13b7370ae318f6'
    phoff = struct.unpack_from('<Q', elf, 32)[0]
    width, count = struct.unpack_from('<HH', elf, 54)
    segments = [struct.unpack_from('<IIQQQQQQ', elf, phoff+i*width) for i in range(count)]

    def offset(address):
        return next(o+address-v for t, _, o, v, _, n, _, _ in segments if t == 1 and v <= address < v+n)

    def address(at):
        return next(v+at-o for t, _, o, v, _, n, _, _ in segments if t == 1 and o <= at < o+n)

    descriptors = {}
    for vendor, base, early, bsp, vendor_id in [
        ('GenuineIntel', 0xffffffff817eefc0, 0xffffffff8154d1b0, 0, 0),
        ('AuthenticAMD', 0xffffffff817f00c0, 0xffffffff8154d902, 0xffffffff8154d885, 2),
    ]:
        at = offset(base)
        device = Device.from_buffer_copy(elf[at:at+ctypes.sizeof(Device)])
        assert elf[offset(device.ident[0]):].split(b'\0', 1)[0].decode() == vendor
        assert (device.early, device.bsp, device.vendor_id) == (early, bsp, vendor_id)
        # Registration pointer is present in the original linked image too.
        registration = elf.find(struct.pack('<Q', base))
        assert registration >= 0
        descriptors[vendor] = {'descriptor': hex(base), 'early': hex(early), 'bsp': hex(bsp),
                               'registration_pointer_at': hex(address(registration)), 'vendor_id': vendor_id}
    start, end = 0xffffffff8154d1b0, 0xffffffff8154d358
    insns = list(Cs(CS_ARCH_X86, CS_MODE_64).disasm(elf[offset(start):offset(end)], start))
    assert sum(i.size for i in insns) == end-start and insns[-1].mnemonic == 'ret'
    required = {
        0xffffffff8154d1c7: ('mov', 'ecx, 0x1a0'), 0xffffffff8154d1cc: ('rdmsr', ''),
        0xffffffff8154d1da: ('test', 'eax, 0x400000'), 0xffffffff8154d1ee: ('wrmsr', ''),
        0xffffffff8154d1f4: ('cpuid', ''), 0xffffffff8154d23b: ('mov', 'edi, 0x8b'),
        0xffffffff8154d240: ('xor', 'eax, eax'), 0xffffffff8154d242: ('mov', 'ecx, edi'),
        0xffffffff8154d244: ('mov', 'edx, eax'), 0xffffffff8154d246: ('wrmsr', ''),
        0xffffffff8154d248: ('mov', 'al, 1'), 0xffffffff8154d24a: ('cpuid', ''),
        0xffffffff8154d24c: ('mov', 'ecx, edi'), 0xffffffff8154d24e: ('rdmsr', ''),
        0xffffffff8154d250: ('mov', 'dword ptr [r12 + 0xb4], edx'),
        0xffffffff8154d31a: ('mov', 'ecx, 0x1a0'), 0xffffffff8154d31f: ('rdmsr', ''),
        0xffffffff8154d321: ('test', 'al, 1'),
    }
    decoded = {i.address: (i.mnemonic, i.op_str) for i in insns}
    assert all(decoded.get(a) == operation for a, operation in required.items())
    amd_start = 0xffffffff8154d885
    amd = list(Cs(CS_ARCH_X86, CS_MODE_64).disasm(elf[offset(amd_start):offset(0xffffffff8154d8b2)], amd_start))
    assert sum(i.size for i in amd) == 0x2d
    assert any(i.address == 0xffffffff8154d8ab and i.mnemonic == 'rdmsr' for i in amd)
    output = {
        'scope': 'Original binary callback/requirement audit; no Intel-profile execution',
        'cpu_descriptor_header_revision': '4e8877d9fb53d62ccb8f1be73f3d11452f6fb495',
        'abi': {'pointer_bits': 64, 'model_bytes': 136, 'descriptor_bytes': 624,
                'early_offset': Device.early.offset, 'bsp_offset': Device.bsp.offset},
        'descriptors': descriptors,
        'intel_required_instructions': [{'address': hex(i.address), 'bytes': i.bytes.hex(),
                                         'instruction': (i.mnemonic+' '+i.op_str).strip()}
                                        for i in insns if i.address in required],
        'amd_bsp_prefix': [{'address': hex(i.address), 'bytes': i.bytes.hex(),
                            'instruction': (i.mnemonic+' '+i.op_str).strip()} for i in amd],
        'intel_contract': ['MISC_ENABLE read and conditional CPUID-limit clear',
                           'BIOS_SIGN_ID zero write, CPUID leaf 1, revision readback',
                           'MISC_ENABLE fast-string bit read controls kernel feature policy'],
        'limits': ['No complete Intel CPUID/MSR profile', 'No target reset or microcode revision selected',
                   'No original Intel callback execution or guest boot demonstrated'],
        'artifacts': PINS,
    }
    target = ROOT/'docs/link-cpu-dispatch-evidence.json'
    target.write_text(json.dumps(output, indent=2)+'\n')
    print('Original Intel/AMD descriptor pointers and compiled MSR/CPUID requirements verified')
    print(target)


if __name__ == '__main__':
    main()

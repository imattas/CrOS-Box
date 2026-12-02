"""Reproduce static original-Link subsystem write-path disassembly.

Requires capstone. This is static evidence, not original firmware execution.
Addresses are pinned to the AP/stage hashes verified by inspect_link_static_pci.
"""
import hashlib
import json
import lzma
import struct
from pathlib import Path
import capstone
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from inspect_link_static_pci import ROOT, inspect, RAM_SHA256


def main():
    image = (ROOT / 'images/link-stock-ap.bin').read_bytes()
    identity = inspect(image)
    pos = identity['cbfs_header_offset']
    size, _, _, offset = struct.unpack_from('>4I', image, pos + 8)
    ram = lzma.decompress(image[pos + offset + 28:pos + offset + size], format=lzma.FORMAT_ALONE)
    if hashlib.sha256(ram).hexdigest() != RAM_SHA256:
        raise ValueError('Unexpected stage')
    load = identity['load']

    def words(address, count):
        at = address - load
        if at < 0 or count * 4 > len(ram) - at:
            raise ValueError('Pointer outside stage')
        return struct.unpack_from('<' + 'I' * count, ram, at)

    # Driver descriptor: operations pointer, vendor, device-ID-list pointer.
    descriptor = 0x117c6c
    ops, vendor, ids = words(descriptor, 3)
    if vendor != 0x8086 or struct.unpack_from('<9H', ram, ids - load) != (
            0x1c00, 0x1c01, 0x1c02, 0x1c03, 0x1e00, 0x1e01, 0x1e02, 0x1e03, 0):
        raise ValueError('Unexpected SATA driver descriptor')
    enable_resources = words(ops + 8, 1)[0]
    pci_ops = words(ops + 0x24, 1)[0]
    callback = words(pci_ops, 1)[0]
    if (enable_resources, callback) != (0x10d7c0, 0x105239):
        raise ValueError('Unexpected driver targets')
    spans = [('resource_enable', enable_resources, 0x10d85e),
             ('sata_subsystem_callback', callback, 0x105286),
             ('pci_config_write32', 0x10ed08, 0x10ed3d)]
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    blocks = []
    decoded = {}
    for name, first, end in spans:
        raw = ram[first-load:end-load]
        instructions = list(md.disasm(raw, first))
        if sum(i.size for i in instructions) != len(raw):
            raise ValueError('Incomplete disassembly')
        rows = [{'address': i.address, 'bytes': i.bytes.hex(),
                 'mnemonic': i.mnemonic, 'operands': i.op_str} for i in instructions]
        blocks.append({'name': name, 'first': first, 'end_exclusive': end,
                       'sha256': hashlib.sha256(raw).hexdigest(), 'instructions': rows})
        decoded.update({i.address: (i.mnemonic, i.op_str) for i in instructions})
    expected = {
        0x10d810: ('movzx', 'eax, word ptr [ebx + 0x26]'),
        0x10d815: ('movzx', 'eax, word ptr [ebx + 0x24]'),
        0x10d81b: ('call', 'dword ptr [esi]'),
        0x105261: ('shl', 'eax, 0x10'),
        0x105264: ('and', 'edx, 0xffff'),
        0x10526a: ('or', 'eax, edx'),
        0x105274: ('mov', 'dword ptr [esp + 0x14], 0x2c'),
        0x105281: ('jmp', '0x10ed08'),
        0x10ed33: ('call', 'dword ptr [eax + 0x14]'),
    }
    for address, instruction in expected.items():
        if decoded.get(address) != instruction:
            raise ValueError(f'Unexpected instruction at {address:x}')
    report = {'scope': 'Static original firmware write-path evidence, not execution or physical PCI readback',
              'ap_sha256': identity['ap_sha256'], 'stage_sha256': RAM_SHA256,
              'decoder': f'capstone {capstone.__version__}, x86 32-bit',
              'sata_static_record': identity['sata'],
              'driver_descriptor': descriptor, 'driver_operations': ops,
              'pci_operations': pci_ops, 'subsystem_callback': callback,
              'inference': 'The enabled SATA static fields supply 1ae0:c000; the selected callback packs them into c0001ae0 for config offset2c, conditional on normal enumeration/resource enabling.',
              'blocks': blocks}
    out = ROOT / 'logs/link-subsystem-write-path.json'
    out.write_text(json.dumps(report, indent=2) + '\n')
    print(out)


if __name__ == '__main__':
    main()

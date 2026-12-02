"""Pin published memory-map evidence and original read sites; no guest execution."""
import hashlib
import json
import re
from pathlib import Path

from capstone import Cs, CS_ARCH_X86, CS_MODE_32

ROOT = Path(__file__).resolve().parents[1]
PINS = {
    'downloads/intel-326769-004-me.txt': 'bd4c4c0c3de4ba14af44635a11042445886f51b0829291a4fe8baf76a0005492',
    'downloads/intel-326769-004-memory-routing.txt': 'd92762ea0961937e7f0066ec2436079a887f48c4017d2228072fbcf64e0e468d',
    'downloads/intel-326769-004.pdf': 'd44d50387302718a8b01ad6b2a2b6913b6351e9c8eebb093c644a247d023a00a',
    'downloads/intel-326769-004-memory.txt': '4e2c42e27d95de73b9dc44d50f7d33d1d961fffe07a3992e5a691c945712c445',
    'downloads/link-published-sandybridge-northbridge.c': 'a9e579833d22b583278cb1e55aed967c23c581502a55a8e3e16d10e37a5a6a2d',
    'downloads/link-board-status-2014-kernel_log.txt': '1c5d6b6cd93141b45c700b7f1afb92b8494a50f7169066f9255b5deba766f302',
    'logs/link-original-coreboot_ram.bin': 'eb0e40351220b2b42f9ea7c8958714dc916f55d0f14e1914f05f0a4b36553a88',
}


def main():
    for name, expected in PINS.items():
        if hashlib.sha256((ROOT / name).read_bytes()).hexdigest() != expected:
            raise ValueError('Evidence changed: ' + name)
    stage = (ROOT / 'logs/link-original-coreboot_ram.bin').read_bytes()
    instructions = list(Cs(CS_ARCH_X86, CS_MODE_32).disasm(stage[0x1635:0x1776], 0x101635))
    decoded = {i.address: (i.mnemonic, i.op_str) for i in instructions}
    sites = [(0x101641, 0x101647, 0xac, 'TOUUD high'),
             (0x101650, 0x101656, 0xa8, 'TOUUD low'),
             (0x101665, 0x10166b, 0xbc, 'TOLUD'),
             (0x101674, 0x10167a, 0xa4, 'TOM high'),
             (0x101685, 0x10168b, 0xa0, 'TOM low'),
             (0x1016b3, 0x1016b6, 0x74, 'MEBASE high'),
             (0x1016c1, 0x1016c4, 0x70, 'MEBASE low'),
             (0x10176e, 0x101771, 0x50, 'GGC')]
    for push, call, offset, name in sites:
        target = '0x10ec39' if name == 'GGC' else '0x10ec67'
        if decoded.get(push) != ('push', hex(offset)) or decoded.get(call) != ('call', target):
            raise ValueError('Original config read site changed: ' + name)
    log = (ROOT / 'downloads/link-board-status-2014-kernel_log.txt').read_text()
    ranges = [{'start': hex(int(a, 16)), 'end_inclusive': hex(int(b, 16)), 'type': kind}
              for a, b, kind in re.findall(r'BIOS-e820: \[mem (0x[0-9a-f]+)-(0x[0-9a-f]+)\] (usable|reserved)', log)]
    if len(ranges) != 11:
        raise ValueError('Unexpected physical e820 record count')
    # These are datasheet fields, not observed Link register values.
    registers = [
        ('REMAPBASE', 0x90, 64, 35, 0xffff00000, 74),
        ('REMAPLIMIT', 0x98, 64, 35, 0, 75),
        ('TOM', 0xa0, 64, 38, 0x7ffff00000, 75),
        ('TOUUD', 0xa8, 64, 38, 0, 76),
        ('BDSM', 0xb0, 32, 31, 0, 77),
        ('BGSM', 0xb4, 32, 31, 0x100000, 77),
        ('TSEGMB', 0xb8, 32, 31, 0, 78),
        ('TOLUD', 0xbc, 32, 31, 0x100000, 79),
    ]
    result = {
        'scope': 'Published contract and static original-code audit; no hardware model or new guest execution',
        'datasheet': {'number': '326769-004', 'date': 'November 2013',
                      'url': 'https://www.intel.com.tw/content/dam/www/public/us/en/documents/datasheets/3rd-gen-core-family-mobile-vol-2-datasheet.pdf',
                      'note': 'Publisher URL serves revision 004, not search-indexed revision 002'},
        'registers': [{'name': n, 'offset': hex(o), 'width_bits': w,
                       'address_field': f'{hi}:20', 'address_mask': hex(((1 << (hi + 1)) - 1) & ~0xfffff),
                       'reset_value': hex(r), 'lock_bit': 0, 'reset_domain': 'Uncore',
                       'datasheet_page': p} for n, o, w, hi, r, p in registers],
        'original_read_sites': [{'name': n, 'offset': hex(o), 'push_address': hex(p),
                                 'call_address': hex(c), 'width_bits': 16 if n == 'GGC' else 32}
                                for p, c, o, n in sites],
        'physical_e820': {'firmware': '4.0-6588-g4acd8ea-dirty', 'os': 'Fedora Linux 3.17.7',
                          'original_google_handoff': False, 'ranges': ranges,
                          'register_readback': False},
        'requirements': [
            'Address fields have 1 MiB granularity; bit 0 locks all writable settings including itself',
            'TOM describes populated memory, not highest mapped address',
            'TOUUD and TOLUD are exclusive upper boundaries; reclaim window uses its documented limit semantics',
            'Decode and backing memory must agree with programmed boundaries and reservations',
            'TXT locking and Uncore reset must be mapped to actual lifecycle events before claiming complete behavior',
            'MEBASE, GGC, PCIEXBAR, legacy holes and firmware reservations also constrain allocation',
        ],
        'limits': [
            'Published coreboot revision differs from original binary; read sites independently checked',
            'Physical e820 does not establish complete register values, lock state, or cold reset values',
            'Datasheet reset values are not a usable initialized memory map',
            'No Link kernel AHCI binding, disk discovery, root mount, or firmware handoff demonstrated',
        ],
        'artifacts': PINS,
    }
    output = ROOT / 'docs/link-memory-map-evidence.json'
    output.write_text(json.dumps(result, indent=2) + '\n')
    print('Verified eight original read sites and pinned memory-map sources; no guest boot claim')
    print(output)


if __name__ == '__main__':
    main()

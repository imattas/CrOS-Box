"""Audit the original Link resource-programming precondition; no guest mutation."""
import datetime
import hashlib
import json
import lzma
import re
import struct
from pathlib import Path
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from inspect_link_static_pci import ROOT, inspect, RAM_SHA256


def main():
    image = (ROOT / 'images/link-stock-ap.bin').read_bytes()
    identity = inspect(image)
    pos = identity['cbfs_header_offset']
    size, _, _, offset = struct.unpack_from('>4I', image, pos + 8)
    stage = lzma.decompress(image[pos+offset+28:pos+offset+size], format=lzma.FORMAT_ALONE)
    if hashlib.sha256(stage).hexdigest() != RAM_SHA256:
        raise ValueError('Unexpected original stage')
    operations = struct.unpack_from('<3I', stage, 0x1f5b0)
    if operations != (0x10e3a6, 0x10d932, 0x10d7c0):
        raise ValueError('Unexpected original SATA operations')
    code = stage[0xd932:0xd992]
    instructions = list(Cs(CS_ARCH_X86, CS_MODE_32).disasm(code, 0x10d932))
    decoded = {i.address: (i.mnemonic, i.op_str) for i in instructions}
    required = {0x10d94a: ('mov', 'eax, dword ptr [ebx + 0x1c]'),
                0x10d94d: ('test', 'eax, 0x40000000'),
                0x10d952: ('jne', '0x10d992'),
                0x10d985: ('call', '0x108c64'),
                0x10d98d: ('jmp', '0x10dbef')}
    if sum(i.size for i in instructions) != len(code) or any(decoded.get(a) != v for a,v in required.items()):
        raise ValueError('Unexpected original assignment guard')
    log_path = ROOT / 'logs/whp-link-resources-probe.log'
    report_path = ROOT / 'logs/whp-link-resources-probe.json'
    log = log_path.read_bytes(); witness = json.loads(report_path.read_text())
    if witness.get('status') != 'passed' or witness['stage_sha256'] != RAM_SHA256 or witness['log_sha256'] != hashlib.sha256(log).hexdigest():
        raise ValueError('Missing or inconsistent discovery witness')
    rows = re.findall(rb'resource index=([0-9a-f]+) size=(\d+) limit=([0-9a-f]+) flags=([0-9a-f]+)', log)
    if len(rows) != 6 or [int(r[0],16) for r in rows] != list(range(0x10,0x28,4)):
        raise ValueError('Unexpected discovered list')
    flags = [int(r[3],16) for r in rows]
    if flags != [0x100]*5+[0x200] or any(f & 0x40000000 for f in flags):
        raise ValueError('Witness no longer has unassigned discovery resources; reassess next step')
    sources = ['downloads/link-published-src-devices-device.c',
               'downloads/link-published-src-devices-pci_device.c',
               'downloads/link-published-sandybridge-northbridge.c',
               'downloads/link-published-resource.h',
               'logs/whp-link-resources-probe.log', 'logs/whp-link-resources-probe.json']
    result = {'scope':'Original binary assignment guard plus published allocator prerequisites; no new guest execution',
              'timestamp_utc':datetime.datetime.now(datetime.timezone.utc).isoformat(),
              'source_urls': ['https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/4bef46f6aa2be4e5ede97541673685ff6e1c3795/'+p for p in ['src/devices/device.c','src/devices/pci_device.c','src/northbridge/intel/sandybridge/northbridge.c','src/include/device/resource.h']],
              'ap_sha256':identity['ap_sha256'], 'stage_sha256':RAM_SHA256,
              'published_revision':'4bef46f6aa2be4e5ede97541673685ff6e1c3795',
              'source_revision_limit':'Published revision differs from embedded firmware; binary guard independently corroborated',
              'operations':{'read_resources':hex(operations[0]),'set_resources':hex(operations[1]),'enable_resources':hex(operations[2])},
              'guard_instructions':[{'address':hex(i.address),'bytes':i.bytes.hex(),'instruction':i.mnemonic+' '+i.op_str} for i in instructions],
              'observed_resource_flags':[hex(f) for f in flags],
              'source_sequence':['read domain and child resources','compute resource requirements','avoid fixed resources','select memory window bases','allocate child resources and set ASSIGNED','program device resources'],
              'next_requirement':'Execute original allocator with coherent domain windows and fixed reservations before claiming resource assignment; do not set ASSIGNED or bases in host memory',
              'limits':['No original allocator execution demonstrated','Northbridge set-resources also reads chipset memory-map registers','No firmware boot, kernel driver binding, disk discovery or root mount'],
              'artifacts':{s:hashlib.sha256((ROOT/s).read_bytes()).hexdigest() for s in sources}}
    output=ROOT/'docs/link-resource-assignment-audit.json'
    output.write_text(json.dumps(result,indent=2)+'\n')
    print('Original assignment guard confirmed; all six discovered resources remain unassigned')
    print(output)

if __name__ == '__main__':
    main()

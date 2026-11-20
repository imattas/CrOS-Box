"""Inspect pinned original Link static device data; does not execute firmware.

The layout hypothesis comes from published coreboot 4bef46f6 headers, not the
unavailable embedded source revision. Validate pointer topology and path fields
before associating subsystem data with a PCI function. No emulator defaults.
"""
import hashlib
import json
import lzma
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
AP_SHA256 = '3867f2efe74abf5b252885955cc8f62e877085bc07d65f7545e4872cf3c05c90'
RAM_SHA256 = 'eb0e40351220b2b42f9ea7c8958714dc916f55d0f14e1914f05f0a4b36553a88'


def inspect(data):
    if hashlib.sha256(data).hexdigest() != AP_SHA256:
        raise ValueError('This inspection is pinned to the original Link AP image')
    pos = 0x727680
    if data[pos:pos + 8] != b'LARCHIVE':
        raise ValueError('Missing pinned CBFS header')
    size, kind, attrs, offset = struct.unpack_from('>4I', data, pos + 8)
    if (kind != 0x10 or attrs or offset < 25 or size < 28 or
            pos + offset + size > len(data) or
            data[pos + 24:pos + offset].split(b'\0')[0] != b'fallback/coreboot_ram'):
        raise ValueError('Unexpected pinned stage entry')
    comp, entry, load, stored, memory = struct.unpack_from('<IQQII', data, pos + offset)
    if comp != 1 or stored != size - 28 or load != 0x100000:
        raise ValueError('Unexpected stage metadata')
    raw = data[pos + offset + 28:pos + offset + size]
    decoder = lzma.LZMADecompressor(format=lzma.FORMAT_ALONE)
    ram = decoder.decompress(raw, max_length=memory + 1)
    if (not decoder.eof or decoder.unused_data or len(ram) > memory or
            hashlib.sha256(ram).hexdigest() != RAM_SHA256):
        raise ValueError('Unexpected expanded stage')

    def words(address, count):
        at = address - load
        if address % 4 or at < 0 or count * 4 > len(ram) - at:
            raise ValueError('Pointer outside initialized stage data')
        return struct.unpack_from('<' + 'I' * count, ram, at)

    # Published 32-bit struct device: bus/sibling/next at 0/4/8,
    # device_path at 12 (16 bytes), subsystem u16 pair at 36,
    # flags at 48, link_list at 56. Record size 72 bytes.
    domain_address = 0x13ef14
    domain = words(domain_address, 18)
    if domain[3:7] != (6, 0, 0, 0) or domain[12] != 5:
        raise ValueError('Domain path/flags do not match layout hypothesis')
    bus_address = domain[14]
    parent, child, next_bus = words(bus_address, 3)
    if parent != domain_address or next_bus:
        raise ValueError('Domain/bus backlink mismatch')
    devices, visited, devfns = [], set(), set()
    while child:
        if child in visited:
            raise ValueError('Device sibling cycle')
        visited.add(child)
        record = words(child, 18)
        bus, sibling, next_device, path, devfn = record[:5]
        if (bus != bus_address or path != 2 or devfn > 255 or devfn in devfns or
                record[5:9] != (0, 0, 0, 0) or record[10:12] != (0, 0) or
                record[12] not in (4, 5)):
            raise ValueError('PCI device does not match static layout hypothesis')
        devfns.add(devfn)
        if next_device:
            words(next_device, 18)  # Validate pointer even where non-PCI nodes intervene.
        devices.append({'record_address': child, 'record_offset': child - load,
                        'device_function': f'{devfn >> 3:02x}.{devfn & 7}',
                        'enabled': bool(record[12] & 1),
                        'subsystem_vendor': f'{record[9] & 65535:04x}',
                        'subsystem_device': f'{record[9] >> 16:04x}'})
        child = sibling
    sata = [d for d in devices if d['device_function'] == '1f.2']
    if len(sata) != 1 or not sata[0]['enabled']:
        raise ValueError('No unique enabled SATA static device')
    return {'scope': 'Original static data interpreted using corroborated published layout; not PCI readback',
            'ap_sha256': AP_SHA256, 'cbfs_header_offset': pos,
            'stage': 'fallback/coreboot_ram', 'entry': entry, 'load': load,
            'expanded_bytes': len(ram), 'expanded_sha256': RAM_SHA256,
            'layout_source_revision': '4bef46f6aa2be4e5ede97541673685ff6e1c3795',
            'embedded_source_revision': '277622db171f0cec82dc7beec437111896730d41',
            'domain_address': domain_address, 'bus_address': bus_address,
            'devices': devices, 'sata': sata[0],
            'limits': ['No firmware execution or proof of PCI configuration writes.',
                       'Published layout is a different revision; topology checks corroborate the interpretation.',
                       'Does not establish PCI revision, full identity or complete controller behavior.']}


if __name__ == '__main__':
    result = inspect((ROOT / 'images/link-stock-ap.bin').read_bytes())
    out = ROOT / 'logs/link-static-pci-identity.json'
    out.write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps(result['sata']))

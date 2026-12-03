"""Read-only inventory of the pinned Gumboz FMAP/CBFS stages; not a boot loader."""
import hashlib
import json
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
AP_HASH = '84af3e24d8220155ff398c5227f5fea9f934060f314df8c8210b5574fa5186ec'
LINK_AP_HASH = '3867f2efe74abf5b252885955cc8f62e877085bc07d65f7545e4872cf3c05c90'


def name(raw):
    if b'\0' not in raw:
        raise ValueError('Unterminated name')
    return raw.split(b'\0', 1)[0].decode('ascii')


def fmap_at(data, offset):
    if offset < 0 or offset + 56 > len(data):
        raise ValueError('Truncated FMAP header')
    magic, major, minor, base, size, raw, count = struct.unpack_from('<8sBBQI32sH', data, offset)
    if magic != b'__FMAP__' or major != 1 or minor not in (0, 1) or size != len(data):
        raise ValueError('Unsupported FMAP profile')
    if not count or offset + 56 + count * 42 > len(data):
        raise ValueError('Truncated FMAP areas')
    areas = {}
    for i in range(count):
        start, length, raw_name, flags = struct.unpack_from('<II32sH', data, offset + 56 + i * 42)
        key = name(raw_name)
        if not key or key in areas or start > size or length > size - start:
            raise ValueError('Invalid or duplicate FMAP area')
        areas[key] = {'offset': start, 'size': length, 'flags': flags}
    return {'offset': offset, 'version': [major, minor], 'base': base,
            'size': size, 'name': name(raw), 'areas': areas}


def find_fmap(data):
    candidates = []
    offset = data.find(b'__FMAP__')
    while offset >= 0:
        try:
            candidates.append(fmap_at(data, offset))
        except (ValueError, UnicodeError):
            pass  # Firmware also contains literal signature strings.
        offset = data.find(b'__FMAP__', offset + 8)
    if len(candidates) != 1:
        raise ValueError('Expected one structurally valid FMAP')
    return candidates[0]


def cbfs_stages(data, start, size):
    if start < 0 or size < 0 or start > len(data) or size > len(data) - start or start % 64:
        raise ValueError('Invalid CBFS region')
    end, pos, stages = start + size, start, []
    names = set()
    while pos + 24 <= end:
        if data[pos:pos + 8] != b'LARCHIVE':
            pos += 64
            continue
        length, kind, attrs, payload = struct.unpack_from('>4I', data, pos + 8)
        if payload < 25 or payload > end - pos or length > end - pos - payload:
            raise ValueError('CBFS file exceeds region')
        if attrs and not 25 <= attrs <= payload:
            raise ValueError('Invalid attribute offset')
        filename = name(data[pos + 24:pos + (attrs or payload)])
        if filename and filename in names:
            raise ValueError('Duplicate CBFS filename')
        names.add(filename)
        if kind == 0x10:
            if attrs or length < 28:
                raise ValueError('Unsupported stage metadata')
            header = pos + payload
            compression, entry, load, stored, memory = struct.unpack_from('<IQQII', data, header)
            if stored != length - 28 or not memory or compression not in (0, 1, 2):
                raise ValueError('Invalid stage header')
            if compression == 0 and stored > memory:
                raise ValueError('Stage exceeds declared memory')
            stages.append({'name': filename, 'header_offset': pos, 'data_offset': header + 28,
                           'stored_bytes': stored, 'compression': compression, 'entry': entry,
                           'load': load, 'memory_bytes': memory,
                           'stored_sha256': hashlib.sha256(data[header + 28:header + length]).hexdigest()})
        pos = (pos + payload + length + 63) & ~63
    return stages


def cbfs_files(data, start, size):
    """Inventory bounded CBFS entries and stage headers without executing data."""
    if start < 0 or size < 0 or start > len(data) or size > len(data) - start or start % 64:
        raise ValueError('Invalid CBFS region')
    end, pos, entries = start + size, start, []
    while pos + 24 <= end:
        if data[pos:pos + 8] != b'LARCHIVE':
            pos += 64
            continue
        length, kind, attrs, payload = struct.unpack_from('>4I', data, pos + 8)
        if payload < 25 or payload > end - pos or length > end - pos - payload:
            raise ValueError('CBFS file exceeds region')
        if attrs and not 25 <= attrs <= payload:
            raise ValueError('Invalid CBFS attribute offset')
        next_pos = (pos + payload + length + 63) & ~63
        if next_pos > end:
            raise ValueError('CBFS alignment exceeds region')
        if kind not in (0, 0xFFFFFFFF):
            raw_name = data[pos + 24:pos + (attrs or payload)]
            if b'\0' not in raw_name:
                raise ValueError('Unterminated CBFS file name')
            filename = name(raw_name)
            data_offset = pos + payload
            stored = data[data_offset:data_offset + length]
            entry = {
                'name': filename,
                'type': kind,
                'header_offset': pos,
                'data_offset': data_offset,
                'stored_bytes': length,
                'stored_sha256': hashlib.sha256(stored).hexdigest(),
            }
            if kind == 0x10:
                if attrs or length < 28:
                    raise ValueError('Unsupported stage metadata')
                compression, entry_point, load, code_bytes, memory_bytes = struct.unpack_from('<IQQII', stored)
                if code_bytes != length - 28 or not memory_bytes or compression not in (0, 1, 2):
                    raise ValueError('Invalid stage header')
                if compression == 0 and code_bytes > memory_bytes:
                    raise ValueError('Stage exceeds declared memory')
                entry['stage'] = {
                    'compression': compression,
                    'entry': entry_point,
                    'load': load,
                    'stored_code_bytes': code_bytes,
                    'memory_bytes': memory_bytes,
                    'code_sha256': hashlib.sha256(stored[28:]).hexdigest(),
                }
            entries.append(entry)
        pos = next_pos
    return entries


def inventory(data):
    digest = hashlib.sha256(data).hexdigest()
    if digest != AP_HASH:
        raise ValueError('Unexpected AP image; this inventory targets the pinned Gumboz build')
    layout = find_fmap(data)
    regions = {}
    for key in ('COREBOOT', 'FW_MAIN_A', 'FW_MAIN_B'):
        area = layout['areas'][key]
        stages = cbfs_stages(data, area['offset'], area['size'])
        if {stage['name'] for stage in stages} != {'fallback/romstage', 'fallback/ramstage'}:
            raise ValueError('Unexpected stage set')
        regions[key] = stages
    return {'ap_sha256': digest, 'fmap': layout, 'regions': regions,
            'limitations': 'Structural inventory only. No decompression, relocation, stage selection, signature verification or execution.'}


def inventory_link(data):
    """Read-only structural inventory for the pinned Link 2695 AP firmware."""
    digest = hashlib.sha256(data).hexdigest()
    if digest != LINK_AP_HASH:
        raise ValueError('Unexpected AP image; this inventory targets the pinned Link 2695 firmware')
    layout = find_fmap(data)
    if layout['version'] != [1, 0]:
        raise ValueError('Expected Link FMAP version 1.0')
    if layout['size'] != 8 * 1024 * 1024:
        raise ValueError('Unexpected Link AP image size')
    boot_stub = layout['areas'].get('BOOT_STUB')
    if boot_stub is None:
        raise ValueError('Link FMAP has no BOOT_STUB area')
    entries = cbfs_files(data, boot_stub['offset'], boot_stub['size'])
    stages = [entry for entry in entries if 'stage' in entry]
    names = {entry['name'] for entry in entries}
    if not {'fallback/romstage', 'fallback/coreboot_ram', 'fallback/payload'} <= names:
        raise ValueError('Unexpected Link BOOT_STUB CBFS contents')
    return {
        'ap_sha256': digest,
        'fmap': layout,
        'boot_stub': {'offset': boot_stub['offset'], 'size': boot_stub['size'],
                      'entries': entries, 'stages': stages},
        'limitations': 'Structural inventory only. No stage decompression, relocation, selection, signature verification, firmware execution or guest boot.',
    }


if __name__ == '__main__':
    report = inventory((ROOT / 'images/gumboz-stock-ap.bin').read_bytes())
    output = ROOT / 'logs/firmware-stage-inventory.json'
    output.parent.mkdir(exist_ok=True)
    output.write_text(json.dumps(report, indent=2) + '\n')
    print(output)

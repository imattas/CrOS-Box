"""Read-only audit of Santa's VBT in its original Coral recovery AP image."""
import hashlib
import json
import lzma
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from inventory_firmware_stages import find_fmap

ROOT = Path(__file__).resolve().parents[1]
AP_PATH = ROOT / 'images/recovery-firmware/coral-stable/santa/ap.bin'
AP_SHA256 = 'be7a21f9ad0e788726662abffb79436024f4bb9f0c5c0d1409eb0ce3ed3c6af5'
VBT_SHA256 = '3262341e658bdda3a84fcab05616444e7cae23e99d5d1c75b0e919c57689b211'
CBFS_PAYLOAD_SHA256 = '85025738814734467cbfbe3736f1ddc2181b7bff33d878b041da0581ded68872'
SOURCE_REVISION = 'f16c23f03eb6'
SOURCE_PINS = {
    'coral-intel_bios.c': '302f93be7151bbb184319768400a62eec83be23f75a1cb2dc4dc85afca7a1d40',
    'coral-intel_vbt_defs.h': '890ed84b50e245d25edcefc706c53350e309b47999754e6411215bb4764b7f81',
    'pinned-cbfs_serialized.h': 'b2976caee4ea6ede61362c181c6f8382a6d2797f3964cfdfc9e44419980bcabf',
}


def checked(path, expected):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != expected:
        raise ValueError('Unexpected pinned artifact: ' + str(path))
    return data


def extract_vbt(data, area):
    """Decode one named LZMA CBFS VBT entry within the FMAP area."""
    start, length = area['offset'], area['size']
    if start < 0 or length < 0 or start > len(data) or length > len(data) - start or start % 64:
        raise ValueError('Invalid CBFS region')
    end, pos, found = start + length, start, []
    while pos + 24 <= end:
        if data[pos:pos + 8] != b'LARCHIVE':
            pos += 64
            continue
        stored, kind, attrs, payload = struct.unpack_from('>4I', data, pos + 8)
        if payload < 25 or payload > end - pos or stored > end - pos - payload:
            raise ValueError('CBFS entry exceeds region')
        if attrs and not 25 <= attrs <= payload:
            raise ValueError('Invalid CBFS attribute offset')
        next_pos = (pos + payload + stored + 63) & ~63
        if next_pos > end:
            raise ValueError('CBFS alignment exceeds region')
        raw_name = data[pos + 24:pos + (attrs or payload)]
        if b'\0' not in raw_name:
            raise ValueError('Unterminated CBFS filename')
        filename = raw_name.split(b'\0', 1)[0]
        if filename == b'vbt-santa.bin':
            if kind != 0x50 or not attrs or payload - attrs != 16:
                raise ValueError('Unsupported Santa VBT storage format')
            compression = struct.unpack_from('>4I', data, pos + attrs)
            if compression != (0x42435a4c, 16, 1, 6656):
                raise ValueError('Santa VBT has unexpected compression metadata')
            raw = data[pos + payload:pos + payload + stored]
            if hashlib.sha256(raw).hexdigest() != CBFS_PAYLOAD_SHA256:
                raise ValueError('Unexpected compressed Santa VBT bytes')
            try:
                decoded = lzma.decompress(raw, format=lzma.FORMAT_ALONE)
            except lzma.LZMAError as error:
                raise ValueError('Invalid LZMA Santa VBT payload') from error
            if len(decoded) != compression[3] or hashlib.sha256(decoded).hexdigest() != VBT_SHA256:
                raise ValueError('Unexpected decoded Santa VBT bytes')
            found.append((pos, decoded))
        pos = next_pos
    if len(found) != 1:
        raise ValueError('Expected exactly one vbt-santa.bin in region')
    return found[0]


def validate_with_original_driver(raw, source, defs):
    """Compile the unchanged pinned i915 VBT validator with host-only shims."""
    structures = '\n'.join(
        re.search(r'struct ' + name + r' \{.*?\} __packed;', defs, re.S)[0]
        for name in ('vbt_header', 'bdb_header')
    )
    function = re.search(r'bool intel_bios_is_valid_vbt\(.*?\n\}', source, re.S)[0]
    harness = r'''
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
#define __packed __attribute__((packed))
#define DRM_DEBUG_DRIVER(...) ((void)0)
#define range_overflows_t(t,start,len,size) ((t)(start)>(t)(size) || (t)(len)>(t)(size)-(t)(start))
'''
    harness += structures
    harness += '\nstatic const struct bdb_header *get_bdb_header(const struct vbt_header *v) { return (const void *)((const u8 *)v+v->bdb_offset); }\n'
    harness += function
    harness += '\nstatic unsigned char original[]={' + ','.join(map(str, raw)) + '};\n'
    harness += r'''
int main(void) {
 unsigned char copy[sizeof original];
 if(!intel_bios_is_valid_vbt(original,sizeof original))return 1;
 if(intel_bios_is_valid_vbt(NULL,0))return 2;
 if(intel_bios_is_valid_vbt(original,47))return 3;
 if(intel_bios_is_valid_vbt(original,1312))return 4;
 memcpy(copy,original,sizeof copy);copy[0]=0;
 if(intel_bios_is_valid_vbt(copy,sizeof copy))return 5;
 memcpy(copy,original,sizeof copy);((struct vbt_header *)copy)->bdb_offset=UINT32_MAX;
 if(intel_bios_is_valid_vbt(copy,sizeof copy))return 6;
 memcpy(copy,original,sizeof copy);
 ((struct bdb_header *)(copy+48))->bdb_size=UINT16_MAX;
 if(intel_bios_is_valid_vbt(copy,sizeof copy))return 7;
 return 0;
}
'''
    with tempfile.TemporaryDirectory(prefix='santa-vbt-') as tmp:
        src, exe = Path(tmp) / 'probe.c', Path(tmp) / 'probe.exe'
        src.write_text(harness)
        subprocess.run(['clang', '-std=c17', '-Wall', '-Wextra', '-Werror', str(src), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


def run():
    sources = {name: checked(ROOT / 'downloads' / name, digest).decode()
               for name, digest in SOURCE_PINS.items()}
    cbfs_defs = sources['pinned-cbfs_serialized.h']
    if not re.search(r'#define\s+CBFS_COMPRESS_LZMA\s+1\b', cbfs_defs):
        raise ValueError('Pinned CBFS definitions do not identify LZMA as algorithm 1')
    ap = checked(AP_PATH, AP_SHA256)
    fmap = find_fmap(ap)
    regions = {}
    payloads = []
    for name in ('COREBOOT', 'FW_MAIN_A', 'FW_MAIN_B'):
        offset, raw = extract_vbt(ap, fmap['areas'][name])
        payloads.append(raw)
        regions[name] = {'cbfs_entry_offset': offset, 'decoded_bytes': len(raw), 'sha256': VBT_SHA256}
    if not all(payload == payloads[0] for payload in payloads[1:]):
        raise ValueError('Santa VBT copies differ across firmware regions')
    raw = payloads[0]
    if len(raw) < 48:
        raise ValueError('Truncated VBT header')
    version, header_size, declared_size = struct.unpack_from('<3H', raw, 20)
    bdb_offset = struct.unpack_from('<I', raw, 28)[0]
    if header_size < 32 or declared_size > len(raw) or declared_size < header_size:
        raise ValueError('Invalid VBT header bounds')
    if bdb_offset > declared_size or declared_size - bdb_offset < 22:
        raise ValueError('Invalid BDB header bounds')
    bdb_version, bdb_header_size, bdb_size = struct.unpack_from('<3H', raw, bdb_offset + 16)
    if bdb_header_size < 22 or bdb_size < bdb_header_size or bdb_size > declared_size - bdb_offset:
        raise ValueError('Invalid BDB bounds')
    if sum(raw[:declared_size]) % 256:
        raise ValueError('VBT checksum is nonzero')
    validate_with_original_driver(raw, sources['coral-intel_bios.c'], sources['coral-intel_vbt_defs.h'])
    return {
        'ap_sha256': AP_SHA256,
        'source_revision': SOURCE_REVISION,
        'source_sha256': SOURCE_PINS,
        'regions': regions,
        'vbt': {'sha256': VBT_SHA256, 'decoded_bytes': len(raw),
                'cbfs_payload_sha256': CBFS_PAYLOAD_SHA256, 'cbfs_payload_bytes': 1313,
                'compression': 'CBFS LZMA', 'version': version,
                'header_bytes': header_size, 'declared_bytes': declared_size,
                'checksum_mod256': 0, 'bdb_offset': bdb_offset, 'bdb_version': bdb_version,
                'bdb_header_bytes': bdb_header_size, 'bdb_bytes': bdb_size},
        'original_i915_validator_cases_passed': 7,
        'scope': 'Profile-named VBT extraction and original-source validation only; no GPU execution or guest integration',
    }


if __name__ == '__main__':
    print(json.dumps(run(), indent=2))

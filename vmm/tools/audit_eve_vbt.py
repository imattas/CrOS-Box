"""Read-only original Eve VBT provenance and pinned i915 validator experiment.

Does not attach a GPU, select physical identity, or emulate a firmware OpRegion.
"""
import hashlib
import json
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from inventory_firmware_stages import find_fmap

ROOT = Path(__file__).resolve().parents[2]
AP = 'c0b59a24a80ea6c2b7eb387632fd80f959ffe9bbbbc8a50e48375d648fda2e32'
VBT = 'd9f69789a57ce23c29696732cc99d58d18ff10de43d0a123a4f357754b9616dd'
PINS = {
    'eve-intel_bios.c': '8fa5edf8a900688a8ba8414c2c82a1d68223aeb90dc13403a0f810e865cd0029',
    'eve-intel_vbt_defs.h': 'da86c46000517b2fe07078d920d742199285c7791054745613d4de33b4cff969',
    # Serialized-format reference, not a claim of Eve build source.
    'pinned-cbfs_serialized.h': 'b2976caee4ea6ede61362c181c6f8382a6d2797f3964cfdfc9e44419980bcabf',
}


def checked(path, expected):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != expected:
        raise ValueError('Unexpected artifact: ' + str(path))
    return data


def extract(data, area):
    pos = area['offset']
    end = pos + area['size']
    found = []
    while pos + 24 <= end:
        if data[pos:pos + 8] != b'LARCHIVE':
            pos += 64
            continue
        length, kind, attrs, offset = struct.unpack_from('>4I', data, pos + 8)
        if offset < 25 or offset > end - pos or length > end - pos - offset:
            raise ValueError('CBFS bounds')
        if attrs and not 25 <= attrs <= offset:
            raise ValueError('CBFS attribute bounds')
        name = data[pos + 24:pos + (attrs or offset)]
        if b'\0' not in name:
            raise ValueError('Unterminated filename')
        if name.split(b'\0', 1)[0] == b'vbt.bin':
            if kind != 0x50 or not attrs or offset - attrs != 16:
                raise ValueError('Unsupported VBT storage')
            if struct.unpack_from('>4I', data, pos + attrs) != (0x42435a4c, 16, 0, length):
                raise ValueError('Unsupported VBT compression attributes')
            raw = data[pos + offset:pos + offset + length]
            if hashlib.sha256(raw).hexdigest() != VBT:
                raise ValueError('Unexpected VBT payload')
            found.append((pos, raw))
        pos = (pos + offset + length + 63) & ~63
    if len(found) != 1:
        raise ValueError('Expected exactly one VBT per region')
    return found[0]


def probe(raw, source, defs):
    # Compile the unchanged original validator and header layouts, with host-only
    # type/logging/range-check shims. This is source execution, not guest testing.
    structures = '\n'.join(re.search(r'struct ' + n + r' \{.*?\} __packed;', defs, re.S)[0]
                           for n in ('vbt_header', 'bdb_header'))
    function = re.search(r'bool intel_bios_is_valid_vbt\(.*?\n\}', source, re.S)[0]
    harness = '''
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
    harness += '''
int main(void) {
 unsigned char copy[sizeof original];
 if(!intel_bios_is_valid_vbt(original,sizeof original))return 1;
 if(intel_bios_is_valid_vbt(NULL,0))return 2;
 if(intel_bios_is_valid_vbt(original,47))return 3;
 if(intel_bios_is_valid_vbt(original,4440))return 4;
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
    with tempfile.TemporaryDirectory(prefix='eve-vbt-') as tmp:
        src, exe = Path(tmp) / 'probe.c', Path(tmp) / 'probe.exe'
        src.write_text(harness)
        subprocess.run(['clang', '-std=c17', '-Wall', '-Wextra', '-Werror', str(src), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


def run():
    sources = {name: checked(ROOT / 'downloads' / name, pin).decode() for name, pin in PINS.items()}
    data = checked(ROOT / 'images/eve-stock-ap.bin', AP)
    layout = find_fmap(data)
    regions = {}
    for key in ('COREBOOT', 'FW_MAIN_A', 'FW_MAIN_B'):
        pos, raw = extract(data, layout['areas'][key])
        regions[key] = {'cbfs_header_offset': pos, 'stored_bytes': len(raw), 'sha256': VBT}
    version, header, size = struct.unpack_from('<3H', raw, 20)
    bdb = struct.unpack_from('<I', raw, 28)[0]
    bversion, bheader, bsize = struct.unpack_from('<3H', raw, bdb + 16)
    if sum(raw[:size]) % 256:
        raise ValueError('VBT checksum')
    probe(raw, sources['eve-intel_bios.c'], sources['eve-intel_vbt_defs.h'])
    return dict(ap_sha256=AP, regions=regions, source_revision='ca5ac6161115', source_sha256=PINS,
                vbt=dict(version=version, header_bytes=header, declared_bytes=size, checksum_mod256=0,
                         bdb_offset=bdb, bdb_version=bversion, bdb_header_bytes=bheader, bdb_bytes=bsize),
                original_validator_cases_passed=7,
                scope='Original data provenance and host-executed source validation; no guest GPU integration')


if __name__ == '__main__':
    print(json.dumps(run(), indent=2))

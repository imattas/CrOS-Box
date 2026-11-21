"""Read-only inventory of the original Eve EC package; not EC emulation."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import zipfile

PACKAGE_SHA = 'fec94200e1e7378ed560538f2f32049cb66b84b55aeb11dca88e7c3d096baf0e'
EC_SHA = '253fadd84c48be3e20cc2c8f2fddc9b70c1cbec4dcd596777f3ae0a3fd35a4eb'
MEMBER = 'images/ec-eve.ro-1-1-6585.rw-1-1-6659.bin'


def parse_fmap(data, offset):
    if offset < 0 or offset + 56 > len(data):
        raise ValueError('Truncated EC FMAP header')
    magic, major, minor, base, size, raw_name, count = struct.unpack_from('<8sBBQI32sH', data, offset)
    if magic != b'__FMAP__' or (major, minor) != (1, 0) or size != len(data):
        raise ValueError('Unsupported EC FMAP profile')
    if not count or offset + 56 + count * 42 > len(data):
        raise ValueError('Truncated EC FMAP entries')

    def name(raw):
        if b'\0' not in raw:
            raise ValueError('Unterminated EC FMAP name')
        return raw.split(b'\0', 1)[0].decode('ascii')

    areas = {}
    for index in range(count):
        start, length, raw, flags = struct.unpack_from('<II32sH', data, offset + 56 + index * 42)
        label = name(raw)
        if not label or label in areas or start > size or length > size - start:
            raise ValueError('Invalid EC FMAP area')
        areas[label] = dict(offset=start, size=length, flags=flags,
                            sha256=hashlib.sha256(data[start:start + length]).hexdigest())
    return dict(offset=offset, version=[major, minor], base=base, size=size,
                name=name(raw_name), areas=areas)


def inspect(package):
    if hashlib.sha256(package.read_bytes()).hexdigest() != PACKAGE_SHA:
        raise ValueError('Not the pinned original Eve firmware-update package')
    with zipfile.ZipFile(package) as archive:
        data = archive.read(MEMBER)
    if hashlib.sha256(data).hexdigest() != EC_SHA:
        raise ValueError('Original EC image hash mismatch')
    candidates = []
    offset = data.find(b'__FMAP__')
    while offset >= 0:
        try:
            candidates.append(parse_fmap(data, offset))
        except (ValueError, UnicodeError):
            pass
        offset = data.find(b'__FMAP__', offset + 8)
    if len(candidates) != 1:
        raise ValueError('Expected exactly one valid EC FMAP')
    fmap = candidates[0]
    versions = {}
    for label in ('RO_FRID', 'RW_FWID'):
        area = fmap['areas'][label]
        raw = data[area['offset']:area['offset'] + area['size']]
        if b'\0' not in raw:
            raise ValueError('Unterminated EC version')
        versions[label] = raw.split(b'\0', 1)[0].decode('ascii')
    return dict(scope=__doc__, package_sha256=PACKAGE_SHA, member=MEMBER,
                ec_sha256=EC_SHA, fmap=fmap, versions=versions)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('package', type=Path)
    print(json.dumps(inspect(parser.parse_args().package), indent=2))

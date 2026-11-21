"""Read-only inventory of the original, hash-pinned Eve recovery initramfs.

Decompresses copies in host memory; never rebuilds a kernel or guest archive.
"""
import argparse
import hashlib
import json
import lzma
from pathlib import Path
import struct

EXPECTED = 'fe891b3686ddfdafdf883a67a6337ac979a239f3682681f5a8abca2c16f54b0d'
LIMIT = 256 * 1024 * 1024


def sha(data):
    return hashlib.sha256(data).hexdigest()


def unpack_xz(data):
    decoder = lzma.LZMADecompressor()
    raw = decoder.decompress(data, max_length=LIMIT + 1)
    if not decoder.eof or len(raw) > LIMIT:
        raise ValueError('Incomplete or oversized XZ payload')
    return raw, len(data) - len(decoder.unused_data)


def archive(data):
    entries = {}
    offset = 0
    while True:
        if len(data) - offset < 110 or data[offset:offset+6] != b'070701':
            raise ValueError('Invalid newc header')
        fields = [int(data[offset+6+i*8:offset+14+i*8], 16) for i in range(13)]
        size, namesize = fields[6], fields[11]
        end = offset + 110 + namesize
        if not namesize or end > len(data) or data[end-1] != 0:
            raise ValueError('Invalid newc name')
        name = data[offset+110:end-1].decode()
        start = (end+3) & ~3
        if start+size > len(data):
            raise ValueError('Truncated newc payload')
        payload = data[start:start+size]
        offset = (start+size+3) & ~3
        if name == 'TRAILER!!!':
            if any(data[offset:]):
                raise ValueError('Unexpected trailing archive data')
            return entries
        if name in entries:
            raise ValueError('Duplicate archive path')
        entries[name] = (fields[1], payload)


def inspect(path):
    image = path.read_bytes()
    if sha(image) != EXPECTED:
        raise ValueError('Original Eve recovery kernel SHA-256 mismatch')
    setup = ((image[0x1f1] or 4)+1)*512
    relative, length = struct.unpack_from('<II', image, 0x248)
    elf, consumed = unpack_xz(image[setup+relative:setup+relative+length])
    if elf[:6] != b'\x7fELF\x02\x01':
        raise ValueError('Expected little-endian ELF64')
    table = struct.unpack_from('<Q', elf, 40)[0]
    stride, count, strings_index = struct.unpack_from('<HHH', elf, 58)
    if stride != 64 or table+stride*count > len(elf) or strings_index >= count:
        raise ValueError('Invalid ELF section table')
    sections = [struct.unpack_from('<IIQQQQIIQQ', elf, table+i*stride) for i in range(count)]
    strings = sections[strings_index]
    names = elf[strings[4]:strings[4]+strings[5]]
    init = [s for s in sections if names[s[0]:].split(b'\0', 1)[0] == b'.init.data']
    if len(init) != 1:
        raise ValueError('Expected one .init.data section')
    section = init[0]
    data = elf[section[4]:section[4]+section[5]]
    candidates = []
    offset = 0
    while True:
        offset = data.find(b'\xfd7zXZ\0', offset)
        if offset < 0:
            break
        try:
            decoded, size = unpack_xz(data[offset:])
            if decoded.startswith(b'070701'):
                candidates.append((offset, size, decoded, archive(decoded)))
        except lzma.LZMAError:
            pass
        offset += 1
    if len(candidates) != 1:
        raise ValueError('Expected exactly one XZ newc archive in .init.data')
    offset, size, decoded, entries = candidates[0]
    scripts = {}
    for name in ('init', 'lib/init.sh', 'lib/recovery_init.sh'):
        mode, body = entries[name]
        scripts[name] = dict(bytes=len(body), sha256=sha(body), mode=oct(mode))
    return dict(scope=__doc__.splitlines()[0], kernel_sha256=sha(image),
                elf_sha256=sha(elf), kernel_xz_bytes=consumed,
                init_data_offset=section[4], archive_elf_offset=section[4]+offset,
                archive_compressed_bytes=size, archive_bytes=len(decoded),
                archive_sha256=sha(decoded), entry_count=len(entries), scripts=scripts,
                module_paths=[p for p in entries if p.startswith(('lib/modules/', 'usr/lib/modules/'))
                              or p.endswith(('.ko', '.ko.xz', '.ko.gz', '.ko.zst'))],
                module_loader_paths=[p for p in entries if p.rsplit('/', 1)[-1] in ('insmod', 'modprobe')],
                conclusion='No module execution is inferred from packaging; this is host-side inspection.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('kernel', type=Path)
    args = parser.parse_args()
    print(json.dumps(inspect(args.kernel), indent=2))

"""Extract the original Gumboz PSP-loaded x86 image; no PSP execution or verification."""
import hashlib
import json
from pathlib import Path
import struct
import zlib

ROOT = Path(__file__).resolve().parents[2]
AP_HASH = '84af3e24d8220155ff398c5227f5fea9f934060f314df8c8210b5574fa5186ec'


def fletcher32(data):
    a = b = 0xffff
    words = struct.unpack('<' + 'H' * (len(data) // 2), data)
    for start in range(0, len(words), 359):
        for word in words[start:start + 359]:
            a += word; b += a
        a = (a & 0xffff) + (a >> 16)
        b = (b & 0xffff) + (b >> 16)
    a = (a & 0xffff) + (a >> 16)
    b = (b & 0xffff) + (b >> 16)
    return (b << 16) | a


def main():
    ap = (ROOT / 'images/gumboz-stock-ap.bin').read_bytes()
    if hashlib.sha256(ap).hexdigest() != AP_HASH: raise ValueError('Unexpected AP image')
    records, images = [], []
    # Derived from this exact AP image; not a universal BIOS directory layout.
    for directory in (0x105000, 0x405000, 0xf26000):
        magic, checksum, count, _ = struct.unpack_from('<4sIII', ap, directory)
        if magic != b'$BHD' or not 1 <= count <= 128: raise ValueError('Invalid BIOS directory')
        entries_end = directory + 16 + 24 * count
        if entries_end > len(ap) or fletcher32(ap[directory + 8:entries_end]) != checksum:
            raise ValueError('BIOS directory checksum mismatch')
        entries = [struct.unpack_from('<IIQQ', ap, directory + 16 + i * 24) for i in range(count)]
        resets = [e for e in entries if e[0] & 255 == 0x62]
        if len(resets) != 1: raise ValueError('Expected one BIOS reset image')
        flags, size, source, destination = resets[0]
        if flags != 0xb0062 or size != 65536 or destination != 0x2030000:
            raise ValueError('Unexpected Gumboz reset-image layout')
        offset = source - 0xff000000
        if offset < 0 or offset + 256 > len(ap): raise ValueError('Compressed header outside AP')
        compressed = struct.unpack_from('<I', ap, offset + 20)[0]
        if offset + 256 + compressed > len(ap): raise ValueError('Compressed body outside AP')
        packed = ap[offset + 256:offset + 256 + compressed]
        inflater = zlib.decompressobj()
        image = inflater.decompress(packed, size + 1)
        if len(image) != size or not inflater.eof or inflater.unused_data or inflater.unconsumed_tail:
            raise ValueError('Invalid compressed bootblock size/stream')
        images.append(image)
        records.append({'directory_offset': directory, 'directory_checksum': checksum,
                        'source_physical': source, 'compressed_bytes': compressed,
                        'compressed_sha256': hashlib.sha256(packed).hexdigest(),
                        'destination': destination, 'destination_size': size,
                        'cs_base': destination + size - 65536, 'cs_selector': 0xf000,
                        'ip': 0xfff0, 'reset_physical': destination + size - 16})
    if any(image != images[0] for image in images): raise ValueError('Bootblock copies differ')
    output = ROOT / 'images/gumboz-stock-bootblock.bin'
    if output.exists():
        if output.read_bytes() != images[0]: raise ValueError('Refusing to overwrite different bootblock')
    else:
        with output.open('xb') as f: f.write(images[0])
    report = {'ap_sha256': AP_HASH, 'bootblock_sha256': hashlib.sha256(images[0]).hexdigest(),
              'bytes': len(images[0]), 'entries': records,
              'warning': 'Decompression only; no PSP firmware execution or trust enforcement.'}
    (ROOT / 'logs').mkdir(exist_ok=True)
    (ROOT / 'logs/picasso-bootblock-inputs.json').write_text(json.dumps(report, indent=2) + '\n')
    print(output)


if __name__ == '__main__': main()

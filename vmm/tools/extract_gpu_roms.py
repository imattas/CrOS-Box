"""Extract unchanged AMD option ROMs from the pinned original Gumboz AP image."""
import hashlib
import json
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[2]
SOURCE_SHA256 = '84af3e24d8220155ff398c5227f5fea9f934060f314df8c8210b5574fa5186ec'
EXPECTED = {'pci1002,15d8,c1.rom': (0x1002, 0x15d8),
            'pci1002,15dd,c4.rom': (0x1002, 0x15dd)}

def main():
    source = ROOT / 'images/gumboz-stock-ap.bin'
    data = source.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    if digest != SOURCE_SHA256: raise RuntimeError('Unexpected AP firmware; refuse unpinned extraction')
    found = {name: [] for name in EXPECTED}
    pos = 0
    while True:
        pos = data.find(b'LARCHIVE', pos)
        if pos < 0: break
        start = pos
        pos += 8
        if start + 24 > len(data): continue
        length, kind, attributes, offset = struct.unpack_from('>IIII', data, start + 8)
        if offset < 24 or start + offset + length > len(data): continue
        end = data.find(b'\0', start + 24, start + min(offset, 1024))
        if end < 0: continue
        name = data[start + 24:end].decode('ascii', errors='replace')
        if name not in EXPECTED: continue
        if kind != 0x30 or attributes != 0: raise RuntimeError('Unexpected option-ROM CBFS encoding')
        rom = data[start + offset:start + offset + length]
        if len(rom) < 0x1a or rom[:2] != b'\x55\xaa' or rom[2] * 512 != len(rom):
            raise RuntimeError('Invalid PCI option ROM header/length')
        pcir = struct.unpack_from('<H', rom, 0x18)[0]
        if pcir + 24 > len(rom) or rom[pcir:pcir + 4] != b'PCIR':
            raise RuntimeError('Missing PCI data structure')
        vendor, device = struct.unpack_from('<HH', rom, pcir + 4)
        blocks = struct.unpack_from('<H', rom, pcir + 16)[0]
        if (vendor, device) != EXPECTED[name] or blocks * 512 != len(rom) or sum(rom) % 256:
            raise RuntimeError('PCI identity, image length, or checksum mismatch')
        found[name].append((start, start + offset, rom))
    manifest = {'source': str(source), 'sha256': digest, 'selected_board_gpu': None, 'roms': []}
    for name, copies in found.items():
        if len(copies) != 3: raise RuntimeError(f'Expected three preserved firmware copies: {name}')
        rom = copies[0][2]
        if any(copy != rom for _, _, copy in copies): raise RuntimeError(f'Firmware copies disagree: {name}')
        target = ROOT / 'images' / ('gumboz-' + name.replace(',', '-') )
        if target.exists():
            if target.read_bytes() != rom: raise RuntimeError(f'Refusing to overwrite different ROM: {target}')
        else:
            with target.open('xb') as out: out.write(rom)
        manifest['roms'].append({'cbfs_name': name, 'output': str(target),
            'bytes': len(rom), 'sha256': hashlib.sha256(rom).hexdigest(),
            'vendor_id': f'{EXPECTED[name][0]:04x}', 'device_id': f'{EXPECTED[name][1]:04x}',
            'cbfs_offsets': [start for start, _, _ in copies],
            'payload_offsets': [offset for _, offset, _ in copies],
            'pci_rom_checksum_valid': True})
    path = ROOT / 'logs/gpu-roms.json'
    path.parent.mkdir(exist_ok=True)
    path.write_text(json.dumps(manifest, indent=2) + '\n')
    print(path)
    for item in manifest['roms']: print(item['cbfs_name'], item['bytes'], item['sha256'])

if __name__ == '__main__': main()

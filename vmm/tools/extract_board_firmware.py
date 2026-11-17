"""Read Gumboz firmware from the untouched recovery image; never execute updater.

Run with .venv-tools/Scripts/python.exe (dissect.extfs and dissect.util required).
"""
import io
from pathlib import Path
import struct
import zipfile
from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream

ROOT = Path(__file__).resolve().parents[2]

def main():
    (ROOT / 'logs').mkdir(exist_ok=True)
    image = ROOT / 'images/chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin'
    with image.open('rb') as f:
        fs = ExtFS(RangeStream(f, 658505728, 4294967296))
        shellball = fs.get('/usr/sbin/chromeos-firmwareupdate').open().read()
    with zipfile.ZipFile(io.BytesIO(shellball)) as archive:
        for kind in ('ap', 'ec'):
            data = archive.read(f'images/{kind}-gumboz.ro-13434-771-0.rw-13434-771-0.bin')
            (ROOT / f'images/gumboz-stock-{kind}.bin').write_bytes(data)
            if kind != 'ap': continue
            offset = 0
            configs = []
            while (offset := data.find(b'LARCHIVE', offset)) >= 0:
                if offset + 24 > len(data): break
                size, kind_id, attrs, start = struct.unpack_from('>4I', data, offset + 8)
                if start >= 25 and offset + start + size <= len(data):
                    name = data[offset+24:offset+start].split(b'\0', 1)[0]
                    if name == b'config' and kind_id == 0x50 and attrs == 0:
                        configs.append(data[offset+start:offset+start+size])
                offset += 8
            if not configs or any(c != configs[0] for c in configs):
                raise RuntimeError('Missing or inconsistent uncompressed coreboot configs')
            (ROOT / 'logs/gumboz-config.raw').write_bytes(configs[0])
    print('Extracted AP/EC firmware and matching CBFS configs; no firmware executed.')

if __name__ == '__main__': main()

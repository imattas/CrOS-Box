"""Read graphics-driver inventory from the preserved Google recovery filesystem.

Run with .venv-tools/Scripts/python.exe (dissect.extfs dependency).
"""
import hashlib
import json
from pathlib import Path
from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'images/chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin'
EXPECTED = '08fd74a0f6a096f1aea8d488efd023b51335afd59b22bf3931aeaeef17878968'

def main():
    with SOURCE.open('rb') as stream:
        digest = hashlib.file_digest(stream, 'sha256').hexdigest()
        if digest != EXPECTED: raise RuntimeError('Unexpected recovery image')
        fs = ExtFS(RangeStream(stream, 658505728, 4294967296))
        versions = [n.filename for n in fs.get('/lib/modules').iterdir() if n.filename not in ('.', '..')]
        if len(versions) != 1: raise RuntimeError('Expected one original kernel module tree')
        result = {'image': str(SOURCE), 'sha256': digest, 'kernel_release': versions[0],
                  'module_inventories': {}, 'directories': {}, 'libraries': {}}
        for name in ('modules.builtin', 'modules.dep', 'modules.alias'):
            data = fs.get(f'/lib/modules/{versions[0]}/{name}').open().read()
            result['module_inventories'][name] = {
                'sha256': hashlib.sha256(data).hexdigest(),
                'graphics_lines': [line for line in data.decode().splitlines()
                                   if '/drivers/gpu/' in line or '/drivers/video/' in line]}
            (ROOT / 'logs' / ('stock-' + name)).write_bytes(data)
        for directory in ('/usr/lib64/dri', '/opt/google/chrome'):
            result['directories'][directory] = sorted(n.filename for n in fs.get(directory).iterdir()
                                                      if n.filename not in ('.', '..'))
        for name in ('/usr/lib64/dri/radeonsi_dri.so', '/usr/lib64/libminigbm.so.1.0.0',
                     '/usr/lib64/libEGL_mesa.so.0.0.0', '/usr/lib64/libvulkan_radeon.so'):
            data = fs.get(name).open().read()
            result['libraries'][name] = {'bytes': len(data), 'sha256': hashlib.sha256(data).hexdigest()}
    output = ROOT / 'logs/stock-graphics-inventory.json'
    output.write_text(json.dumps(result, indent=2) + '\n')
    print(output)

if __name__ == '__main__':
    (ROOT / 'logs').mkdir(exist_ok=True)
    main()

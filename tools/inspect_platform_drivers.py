"""Inventory original networking/input drivers without mounting or changing the image.

Run with .venv-tools/Scripts/python.exe. Output is evidence of packaged drivers,
not successful probing, device functionality or module signature enforcement.
"""
import gzip
import hashlib
import json
from inspect_graphics import ROOT, SOURCE, EXPECTED
from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream


def main():
    with SOURCE.open('rb') as stream:
        digest = hashlib.file_digest(stream, 'sha256').hexdigest()
        if digest != EXPECTED:
            raise RuntimeError('Unexpected recovery image')
        fs = ExtFS(RangeStream(stream, 658505728, 4294967296))
        releases = [n.filename for n in fs.get('/lib/modules').iterdir()
                    if n.filename not in ('.', '..')]
        if len(releases) != 1:
            raise RuntimeError('Expected one kernel module tree')
        release = releases[0]
        prefix = f'/lib/modules/{release}/'
        inventories = {name: fs.get(prefix + name).open().read()
                       for name in ('modules.builtin', 'modules.dep', 'modules.alias')}
        result = {'image_sha256': digest, 'kernel_release': release,
                  'inventory_sha256': {k: hashlib.sha256(v).hexdigest()
                                       for k, v in inventories.items()},
                  'network_modules': {}, 'builtin_input': []}
        deps = inventories['modules.dep'].decode().splitlines()
        aliases = inventories['modules.alias'].decode().splitlines()
        for driver in ('e1000', 'e1000e', 'r8169'):
            matches = [line for line in deps if line.split(':')[0].endswith('/' + driver + '.ko.gz')]
            if len(matches) != 1:
                raise RuntimeError(f'Missing or ambiguous original module: {driver}')
            path, dependencies = matches[0].split(':', 1)
            compressed = fs.get(prefix + path).open().read()
            module = gzip.decompress(compressed)
            if module[:6] != b'\x7fELF\x02\x01' or module[18:20] != b'\x3e\x00':
                raise RuntimeError(f'Not an x86-64 little-endian ELF: {driver}')
            # Record embedded strings, without treating them as signature proof.
            versions = [s.decode() for s in module.split(b'\0') if s.startswith(b'vermagic=')]
            if len(versions) != 1 or not versions[0].startswith('vermagic=' + release + ' '):
                raise RuntimeError(f'Module release mismatch: {driver}')
            result['network_modules'][driver] = {
                'path': path, 'compressed_sha256': hashlib.sha256(compressed).hexdigest(),
                'elf_sha256': hashlib.sha256(module).hexdigest(), 'elf_bytes': len(module),
                'vermagic': versions[0], 'dependencies': dependencies.split(),
                'pci_aliases': [s for s in aliases if s.startswith('alias pci:') and s.endswith(' ' + driver)]}
        result['builtin_input'] = [s for s in inventories['modules.builtin'].decode().splitlines()
                                   if '/drivers/input/' in s]
    target = ROOT / 'logs/stock-platform-driver-inventory.json'
    target.parent.mkdir(exist_ok=True)
    target.write_text(json.dumps(result, indent=2) + '\n')
    print(target)


if __name__ == '__main__':
    main()

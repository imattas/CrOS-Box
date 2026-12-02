"""Read-only, hash-pinned comparison of original ChromeOS graphics payloads.

Run using .venv-tools/Scripts/python.exe. No module loading or guest changes.
Inventory is packaging evidence, not successful probing or rendering.
"""
import gzip
import hashlib
import json
from pathlib import Path

from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream
from inspect_installed import gpt

ROOT = Path(__file__).resolve().parents[1]
TARGETS = (
    ('gumboz', 'chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin',
     '08fd74a0f6a096f1aea8d488efd023b51335afd59b22bf3931aeaeef17878968'),
    ('link', 'chromeos_10895.78.0_link_recovery_stable-channel_mp-v5.bin',
     '577740062673923b63e03558171863ef8c17ea4194dd69f835a54126c8f48571'),
)


def inspect(board, filename, expected):
    image = ROOT / 'images' / filename
    with image.open('rb') as stream:
        digest = hashlib.file_digest(stream, 'sha256').hexdigest()
        if digest != expected:
            raise ValueError(f'{board}: unexpected image hash')
        size = image.stat().st_size
        primary = gpt(stream, size, 1)
        if primary != gpt(stream, size, size // 512 - 1):
            raise ValueError(f'{board}: GPT copies disagree')
        roots = [p for p in primary if p['name'] == 'ROOT-A']
        if len(roots) != 1:
            raise ValueError(f'{board}: ambiguous ROOT-A')
        root = roots[0]
        fs = ExtFS(RangeStream(stream, root['start'] * 512, root['sectors'] * 512))
        releases = [n.filename for n in fs.get('/lib/modules').iterdir()
                    if n.filename not in ('.', '..')]
        if len(releases) != 1:
            raise ValueError(f'{board}: ambiguous module release')
        prefix = '/lib/modules/' + releases[0] + '/'
        result = dict(board=board, image=filename, image_sha256=digest,
                      root_partition=root, kernel_release=releases[0], inventories={})
        for name in ('modules.builtin', 'modules.dep', 'modules.alias'):
            raw = fs.get(prefix + name).open().read()
            result['inventories'][name] = {
                'sha256': hashlib.sha256(raw).hexdigest(),
                'i915_lines': [s for s in raw.decode().splitlines()
                              if '/i915.ko' in s or s.endswith(' i915')]}
        result['mesa_drivers'] = sorted(n.filename for n in fs.get('/usr/lib64/dri').iterdir()
                                        if n.filename not in ('.', '..'))
        if board == 'link':
            raw = fs.get(prefix + 'kernel/kernel/configs.ko').open().read()
            start = raw.index(b'IKCFG_ST') + 8
            end = raw.index(b'IKCFG_ED', start)
            config = gzip.decompress(raw[start:end])
            result['original_config'] = {
                'module_sha256': hashlib.sha256(raw).hexdigest(),
                'config_sha256': hashlib.sha256(config).hexdigest(),
                'i915_settings': [s for s in config.decode().splitlines() if 'CONFIG_DRM_I915' in s]}
            if 'CONFIG_DRM_I915=y' not in result['original_config']['i915_settings']:
                raise ValueError('Link original configuration does not enable i915')
        result['scope'] = 'Original image packaging only; no guest driver execution'
        return result


if __name__ == '__main__':
    reports = [inspect(*target) for target in TARGETS]
    output = ROOT / 'logs/i915-target-inventory.json'
    output.parent.mkdir(exist_ok=True)
    output.write_text(json.dumps(reports, indent=2) + '\n')
    for report in reports:
        print(report['board'], report['kernel_release'],
              'i915_listed=' + str(any(i['i915_lines'] for i in report['inventories'].values())),
              'mesa=' + ','.join(report['mesa_drivers']))
    print(output)

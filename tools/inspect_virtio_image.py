"""Hash-pinned original-image VirtIO packaging inventory; no guest execution.

Run with .venv-tools/Scripts/python.exe. Reads the image without modifying it.
Module filenames use virtio-gpu while aliases use virtio_gpu; inspect both.
"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream
from inspect_installed import gpt


def inspect(image, expected):
    with image.open('rb') as stream:
        digest = hashlib.file_digest(stream, 'sha256').hexdigest()
        if digest != expected:
            raise ValueError('Unexpected original image SHA-256')
        size = image.stat().st_size
        parts = gpt(stream, size, 1)
        if parts != gpt(stream, size, size // 512 - 1):
            raise ValueError('GPT copies disagree')
        roots = [p for p in parts if p['name'] == 'ROOT-A']
        if len(roots) != 1:
            raise ValueError('Ambiguous ROOT-A')
        root = roots[0]
        fs = ExtFS(RangeStream(stream, root['start'] * 512, root['sectors'] * 512))
        versions = [x.filename for x in fs.get('/lib/modules').iterdir()
                    if x.filename not in ('.', '..')]
        if len(versions) != 1:
            raise ValueError('Ambiguous kernel module tree')
        prefix = '/lib/modules/' + versions[0] + '/'
        result = dict(image=image.name, image_sha256=digest, kernel_release=versions[0],
                      scope=__doc__.splitlines()[0], root_partition=root, inventories={})
        dependency_lines = []
        for name in ('modules.builtin', 'modules.dep', 'modules.alias'):
            raw = fs.get(prefix + name).open().read()
            lines = [s for s in raw.decode().splitlines()
                     if any(x in s.lower() for x in
                            ('virtio', 'i915', 'udl.ko', 'evdi', 'simpledrm',
                             'simplefb', 'efifb', 'vesafb'))]
            result['inventories'][name] = dict(sha256=hashlib.sha256(raw).hexdigest(), graphics_lines=lines)
            if name == 'modules.dep':
                dependency_lines = [s for s in lines if '/virtio-gpu.ko' in s.split(':')[0]
                                    or '/virtio_gpu.ko' in s.split(':')[0]]
        config_names = [x.filename for x in fs.get(prefix + 'kernel/kernel').iterdir()
                        if x.filename in ('configs.ko', 'configs.ko.gz')]
        if len(config_names) != 1:
            raise ValueError('Expected one packaged config module')
        name = config_names[0]
        raw = fs.get(prefix + 'kernel/kernel/' + name).open().read()
        module = gzip.decompress(raw) if name.endswith('.gz') else raw
        start = module.index(b'IKCFG_ST') + 8
        config = gzip.decompress(module[start:module.index(b'IKCFG_ED', start)])
        result['config'] = dict(module_file=name, module_sha256=hashlib.sha256(raw).hexdigest(),
                               config_sha256=hashlib.sha256(config).hexdigest(),
                               graphics_lines=[s for s in config.decode().splitlines()
                                               if any(x in s for x in ('CONFIG_DRM_VIRTIO_GPU',
                                                   'CONFIG_DRM_I915=', 'CONFIG_DRM_SIMPLEDRM',
                                                   'CONFIG_DRM_FBDEV_EMULATION', 'CONFIG_FB_EFI',
                                                   'CONFIG_FB_VESA', 'CONFIG_VGA_CONSOLE',
                                                   'CONFIG_DRM_UDL=', 'CONFIG_DRM_EVDI='))])
        # Verify actual driver/dependency payloads, not just potentially stale indexes.
        result['driver_and_dependencies'] = []
        for path in sorted({p for line in dependency_lines for p in line.replace(':', ' ').split()}):
            raw = fs.get(prefix + path).open().read()
            result['driver_and_dependencies'].append(dict(path=prefix + path, bytes=len(raw),
                                                          sha256=hashlib.sha256(raw).hexdigest()))
        return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', type=Path)
    parser.add_argument('--sha256', required=True)
    args = parser.parse_args()
    print(json.dumps(inspect(args.image, args.sha256), indent=2))

"""Extract AP/EC firmware images from preserved ChromeOS recovery images.

Read-only with respect to recovery images. Extracted artifacts and manifests
are host-side research inputs; this script never executes firmware or updater
code. Existing outputs are accepted only when their bytes match exactly.
"""
import argparse
import hashlib
import io
import json
import zipfile
from pathlib import Path

from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream

ROOT = Path(__file__).resolve().parents[1]


def image_stream(path):
    """Return an in-memory recovery image, unwrapping a recovery .zip if needed."""
    raw = path.read_bytes()
    if raw.startswith(b'PK\x03\x04'):
        with zipfile.ZipFile(io.BytesIO(raw)) as z:
            candidates = [n for n in z.namelist() if n.endswith('.bin')]
            if len(candidates) != 1:
                raise ValueError(f'{path.name}: expected one recovery .bin in zip')
            raw = z.read(candidates[0])
    return raw


def gpt_parts(data):
    import sys
    sys.path.insert(0, str(ROOT / 'tools'))
    from inspect_installed import gpt
    from io import BytesIO
    return gpt(BytesIO(data), len(data), 1)


def extract(image_path, output_root):
    image = image_stream(image_path)
    parts = gpt_parts(image)
    roots = [p for p in parts if p['name'] == 'ROOT-A']
    if len(roots) != 1:
        raise ValueError(f'{image_path.name}: missing/ambiguous ROOT-A')
    root = roots[0]
    fs = ExtFS(RangeStream(io.BytesIO(image), root['start'] * 512,
                           root['sectors'] * 512))
    updater = fs.get('/usr/sbin/chromeos-firmwareupdate').open().read()
    updater_hash = hashlib.sha256(updater).hexdigest()
    with zipfile.ZipFile(io.BytesIO(updater)) as z:
        manifest = json.loads(z.read('manifest.json'))
        boards = manifest.get('chromeos', manifest)
        # Firmware updater manifests have board entries directly at the root;
        # retain only entries whose host package names firmware image members.
        records = []
        for board, entry in boards.items():
            if not isinstance(entry, dict):
                continue
            host = entry.get('host', {})
            if not isinstance(host, dict):
                continue
            for kind in ('image', 'ec_image'):
                member = host.get(kind)
                if not isinstance(member, str) or member not in z.namelist():
                    continue
                payload = z.read(member)
                suffix = 'ap' if kind == 'image' else 'ec'
                dest = output_root / board / f'{suffix}.bin'
                dest.parent.mkdir(parents=True, exist_ok=True)
                if dest.exists():
                    if dest.read_bytes() != payload:
                        raise ValueError(f'refusing to overwrite differing output: {dest}')
                else:
                    with dest.open('xb') as f:
                        f.write(payload)
                records.append({'board': board, 'kind': suffix, 'member': member,
                                'path': str(dest.relative_to(ROOT)),
                                'bytes': len(payload),
                                'sha256': hashlib.sha256(payload).hexdigest()})
    return {'recovery_image': str(image_path.relative_to(ROOT)),
            'recovery_sha256': hashlib.sha256(image).hexdigest(),
            'updater_sha256': updater_hash, 'extracted': records}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--output', type=Path, default=ROOT / 'images/recovery-firmware')
    ap.add_argument('images', nargs='*', type=Path,
                    help='recovery image paths; defaults to images/chromeos_*_recovery*')
    args = ap.parse_args()
    paths = args.images or sorted((ROOT / 'images').glob('chromeos_*_recovery*'))
    reports = []
    for path in paths:
        try:
            report = extract(path, args.output)
            reports.append(report)
            print(path.name, 'extracted', len(report['extracted']), 'firmware records')
        except Exception as exc:
            print(path.name, 'SKIPPED:', str(exc))
    args.output.mkdir(parents=True, exist_ok=True)
    manifest = args.output / 'manifest.json'
    manifest.write_text(json.dumps(reports, indent=2) + '\n')
    print('manifest:', manifest.relative_to(ROOT))


if __name__ == '__main__':
    main()

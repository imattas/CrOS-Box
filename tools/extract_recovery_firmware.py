"""Extract AP/EC firmware images from preserved ChromeOS recovery images.

Read-only with respect to recovery images. Extracted artifacts and manifests
are host-side research inputs; this script never executes firmware or updater
code. Existing outputs are accepted only when their bytes match exactly.
"""
import argparse
import hashlib
import io
import json
import re
import zlib
import zipfile
from pathlib import Path

from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream

ROOT = Path(__file__).resolve().parents[1]
MAX_SHAR_MEMBER_BYTES = 32 * 1024 * 1024


def decode_uu_lines(lines):
    """Decode GNU uuencode lines, including its permissive partial-byte padding."""
    decoded = bytearray()
    for line in lines:
        if not line:
            continue
        # GNU shar escapes here-document lines beginning with X, then its
        # extraction command removes that leading marker before uudecode.
        if line.startswith(b"X"):
            line = line[1:]
        length_char = line[0]
        length = 0 if length_char == ord('`') else length_char - 32
        if not 0 <= length <= 45:
            raise ValueError("invalid uuencoded line length")
        encoded = line[1:]
        needed = ((length + 2) // 3) * 4
        if len(encoded) < needed:
            raise ValueError("truncated uuencoded line")
        values = []
        for char in encoded[:needed]:
            if char == ord('`'):
                values.append(0)
            elif 32 <= char <= 95:
                values.append(char - 32)
            else:
                raise ValueError("invalid uuencoded data character")
        for offset in range(0, needed, 4):
            a, b, c, d = values[offset:offset + 4]
            decoded.extend(((a << 2) | (b >> 4),
                            ((b & 0x0f) << 4) | (c >> 2),
                            ((c & 0x03) << 6) | d))
        padding = 3 * (needed // 4) - length
        if padding:
            del decoded[-padding:]
    return bytes(decoded)


def extract_shar_members(updater, wanted=None):
    """Statically decode GNU shar uuencoded gzip members from old updaters."""
    lines = updater.splitlines()
    members = {}
    heredoc = b"<< 'SHAR_EOF' | uudecode"
    output_re = re.compile(rb"gzip\s+-dc\s+[^\s]+\s*>\s*'([A-Za-z0-9._-]+)'")
    wanted = set(wanted) if wanted is not None else None

    index = 0
    while index < len(lines):
        if heredoc not in lines[index]:
            index += 1
            continue
        index += 1
        if index >= len(lines) or not lines[index].startswith(b"begin "):
            raise ValueError("malformed uuencoded shar member header")
        index += 1
        encoded = []
        while index < len(lines) and lines[index] != b"end":
            encoded.append(lines[index])
            index += 1
        if index >= len(lines):
            raise ValueError("unterminated uuencoded shar member")
        index += 1
        if index >= len(lines) or lines[index] != b"SHAR_EOF":
            raise ValueError("malformed shar member terminator")
        index += 1

        output_name = None
        scan = index
        while scan < len(lines) and heredoc not in lines[scan]:
            match = output_re.search(lines[scan])
            if match:
                output_name = match.group(1).decode("ascii")
                break
            scan += 1
        index = scan
        if output_name is None or (wanted is not None and output_name not in wanted):
            continue

        try:
            compressed = decode_uu_lines(encoded)
            decoder = zlib.decompressobj(16 + zlib.MAX_WBITS)
            payload = decoder.decompress(compressed, MAX_SHAR_MEMBER_BYTES + 1)
            if (len(payload) > MAX_SHAR_MEMBER_BYTES or decoder.unconsumed_tail or
                    not decoder.eof or decoder.unused_data):
                raise ValueError("shar member exceeds size limit or has trailing data")
        except (ValueError, zlib.error) as exc:
            raise ValueError(f"invalid uuencoded gzip shar member: {exc}") from exc
        members[output_name] = payload

    return members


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
    records = []
    if zipfile.is_zipfile(io.BytesIO(updater)):
        with zipfile.ZipFile(io.BytesIO(updater)) as z:
            manifest = json.loads(z.read('manifest.json'))
            boards = manifest.get('chromeos', manifest)
            # Firmware updater manifests have board entries directly at the root;
            # retain only entries whose host package names firmware image members.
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
    else:
        match = re.search(r'^chromeos_.+?_(?P<board>[A-Za-z0-9_-]+)_recovery_',
                          image_path.name)
        if not match:
            raise ValueError('cannot identify board for legacy shell-archive updater')
        board = match.group('board')
        members = extract_shar_members(updater, {'bios.bin', 'ec.bin'})
        for member, payload in members.items():
            suffix = 'ap' if member == 'bios.bin' else 'ec'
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
        if not records:
            raise ValueError('legacy shell archive has no BIOS or EC firmware payload')
    return {'recovery_image': str(image_path.relative_to(ROOT)),
            'recovery_sha256': hashlib.sha256(image).hexdigest(),
            'updater_sha256': updater_hash, 'extracted': records}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--output', type=Path, default=ROOT / 'images/recovery-firmware')
    ap.add_argument('images', nargs='*', type=Path,
                    help='recovery image paths; defaults to images/chromeos_*_recovery*')
    args = ap.parse_args()
    output_root = args.output.resolve()
    paths = ([path.resolve() for path in args.images] if args.images else
             sorted((ROOT / 'images').glob('chromeos_*_recovery*')))
    reports = []
    for path in paths:
        try:
            report = extract(path, output_root)
            reports.append(report)
            print(path.name, 'extracted', len(report['extracted']), 'firmware records')
        except Exception as exc:
            print(path.name, 'SKIPPED:', str(exc))
    output_root.mkdir(parents=True, exist_ok=True)
    manifest = output_root / 'manifest.json'
    manifest.write_text(json.dumps(reports, indent=2) + '\n')
    print('manifest:', manifest.relative_to(ROOT))


if __name__ == '__main__':
    main()

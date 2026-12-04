"""Discover or acquire the latest available Google recovery per catalog board.

The catalog supplies official Google download URLs. Recovery images and the
download manifest stay under ignored images/ and logs/ paths; nothing is run.
"""
from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import datetime as dt
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import tempfile
import urllib.error
import urllib.parse
import urllib.request
import zipfile

if __package__:
    from .inspect_installed import extract_kernel, gpt, partition_hash, read_at
else:
    from inspect_installed import extract_kernel, gpt, partition_hash, read_at

ROOT = Path(__file__).resolve().parents[1]
CATALOG_URL = 'https://cdn.jsdelivr.net/gh/MercuryWorkshop/chromeos-releases-data/data.json'
GOOGLE_PREFIX = 'https://dl.google.com/dl/edgedl/chromeos/recovery/'
GOOGLE_CATALOG_URL = GOOGLE_PREFIX + 'recovery2.json'
DEFAULT_MANIFEST = ROOT / 'logs/all-board-latest-recovery-downloads.json'
USER_AGENT = 'CrOS-Box all-board recovery inventory'
RECOVERY_NAME = re.compile(
    r'chromeos_([0-9]+(?:\.[0-9]+)*)_([a-z0-9_-]+)_recovery_'
    r'([a-z]+-channel)_[a-zA-Z0-9_.-]+\.bin(?:\.zip)?'
)
KERNEL_GUID = 'fe3a2a5d-4f32-41a7-b725-accc3285a309'
KERNEL_READ_LIMIT = 64 * 1024 * 1024


def recovery_builds(board: dict) -> list[dict]:
    return [image for image in board.get('images', [])
            if isinstance(image.get('url'), str) and image['url'].startswith(GOOGLE_PREFIX)]


def version_key(image: dict) -> tuple[tuple[int, ...], int, str]:
    version = tuple(int(part) for part in re.findall(r'\d+', str(image.get('platform_version', ''))))
    return version, int(image.get('last_modified') or 0), image.get('url', '')


def merge_catalogs(historical: dict, google: list[dict]) -> dict:
    """Merge historical Linux metadata with Google's current model-level list."""
    products = {}
    images = {}

    def add(image: dict, source: str) -> str | None:
        url = image.get('url')
        if not isinstance(url, str) or not url.startswith(GOOGLE_PREFIX):
            return None
        name = RECOVERY_NAME.fullmatch(url.removeprefix(GOOGLE_PREFIX))
        if name is None:
            return None
        version, board, channel = name.groups()
        records = images.setdefault(board, {})
        record = records.setdefault(url, {
            'url': url, 'platform_version': version, 'channel': channel, 'sources': [],
        })
        if source not in record['sources']:
            record['sources'].append(source)
        for field in ('linux_version', 'chrome_version', 'last_modified'):
            if image.get(field):
                record[field] = image[field]
        if source == 'google':
            for field, catalog_field in (('zipfilesize', 'catalog_archive_bytes'),
                                         ('filesize', 'catalog_raw_image_bytes')):
                if image.get(field):
                    record[catalog_field] = int(image[field])
        return board

    for board, metadata in historical.items():
        products.setdefault(board, set()).update(metadata.get('brand_names', []))
        for image in recovery_builds(metadata):
            add(image, 'historical')
    for image in google:
        board = add(image, 'google')
        if board is not None:
            name = image.get('name') or image.get('model')
            if name:
                products.setdefault(board, set()).add(name)
    return {
        board: {'brand_names': sorted(products.get(board, ())), 'images': list(records.values())}
        for board, records in images.items()
    }


def rank_recovery_images(catalog: dict) -> dict[str, list[dict]]:
    ranked = {}
    for board, metadata in sorted(catalog.items()):
        images = recovery_builds(metadata)
        if not images:
            continue
        ranked[board] = [
            {**record, 'board': board, 'products': metadata.get('brand_names', [])}
            for record in sorted(images, key=version_key, reverse=True)
        ]
    return ranked


def select_recovery_images(catalog: dict) -> list[dict]:
    """Return the highest catalog candidate per board without probing its URL."""
    return [candidates[0] for candidates in rank_recovery_images(catalog).values()]


def _request(url: str, method: str, headers: dict | None = None, *, timeout: int = 90):
    request = urllib.request.Request(url, method=method,
                                     headers={'User-Agent': USER_AGENT, **(headers or {})})
    return urllib.request.urlopen(request, timeout=timeout)


def probe_archive(candidate: dict) -> dict:
    """Read the archive prefix and length, without transferring the full payload."""
    url = candidate['url']
    result = {'url': url, 'status': 'unknown'}
    try:
        with _request(url, 'GET', {'Range': 'bytes=0-3'}, timeout=20) as response:
            result['http_status'] = response.status
            if not response.geturl().startswith(GOOGLE_PREFIX):
                raise ValueError('Recovery request redirected outside Google recovery downloads')
            if response.status == 206:
                content_range = re.fullmatch(r'bytes 0-3/(\d+)', response.headers.get('Content-Range', ''))
                if content_range is None:
                    raise ValueError('Google returned an invalid recovery Content-Range')
                length = int(content_range[1])
            elif response.status == 200:
                length = int(response.headers.get('Content-Length', '0'))
            else:
                raise ValueError(f'Unexpected recovery response status {response.status}')
            if length < 4:
                raise ValueError('Google did not declare a recovery artifact length')
            expected = candidate.get('catalog_archive_bytes')
            if expected is not None and length != expected:
                raise ValueError(f'Google catalog archive length {expected} differs from HTTP length {length}')
            prefix = response.read(4)
            if len(prefix) != 4 or (url.endswith('.zip') and prefix != b'PK\x03\x04'):
                raise ValueError('Google recovery response is missing the expected ZIP prefix')
            result.update(status='available', archive_bytes=length)
    except urllib.error.HTTPError as exc:
        if exc.code in (404, 410) and exc.geturl().startswith(GOOGLE_PREFIX):
            result['status'] = 'missing'
        result.update(http_status=exc.code, error=str(exc))
        exc.close()
    except (OSError, ValueError) as exc:
        result['error'] = str(exc)
    return result


def resolve_recovery(candidates: list[dict]) -> dict:
    """Find the first served candidate, falling back only for confirmed missing files."""
    selection = None
    checked = []
    for candidate in candidates:
        check = probe_archive(candidate)
        checked.append(check)
        if check['status'] != 'missing':
            if check['status'] == 'available':
                selection = {**candidate, 'remote_archive_bytes': check['archive_bytes']}
            break
    return {
        'status': checked[-1]['status'],
        'selection': selection,
        'checked_candidates': checked,
    }


def _sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(8 * 1024 * 1024), b''):
            digest.update(block)
    return digest.hexdigest()


def download(url: str, destination: Path, expected: int) -> tuple[int, str]:
    """Resumably download one file, requiring the server's declared length."""
    destination.parent.mkdir(parents=True, exist_ok=True)
    partial = destination.with_name(destination.name + '.part')
    if destination.exists():
        if destination.stat().st_size != expected:
            raise ValueError(f'Existing download has wrong size: {destination}')
        return expected, _sha256_file(destination)

    offset = partial.stat().st_size if partial.exists() else 0
    if offset > expected:
        partial.unlink()
        offset = 0
    if offset == expected:
        digest = _sha256_file(partial)
        partial.replace(destination)
        return expected, digest
    digest = hashlib.sha256()
    if offset:
        with partial.open('rb') as existing:
            for block in iter(lambda: existing.read(8 * 1024 * 1024), b''):
                digest.update(block)
    headers = {'Range': f'bytes={offset}-'} if offset else {}
    with _request(url, 'GET', headers) as response:
        if not response.geturl().startswith(GOOGLE_PREFIX):
            raise ValueError('Recovery request redirected outside Google recovery downloads')
        status = response.status
        if offset and status == 206:
            content_range = response.headers.get('Content-Range', '')
            if content_range != f'bytes {offset}-{expected - 1}/{expected}':
                raise ValueError('Server returned an invalid resume range')
            mode = 'ab'
        elif status == 200:
            offset = 0
            digest = hashlib.sha256()
            mode = 'wb'
        else:
            raise ValueError(f'Unexpected download response status {status}')
        with partial.open(mode) as output:
            for block in iter(lambda: response.read(8 * 1024 * 1024), b''):
                output.write(block)
                digest.update(block)
            output.flush()
            os.fsync(output.fileno())
    actual = partial.stat().st_size
    if actual != expected:
        raise ValueError(f'Download size mismatch for {url}: expected {expected}, got {actual}')
    partial.replace(destination)
    return actual, digest.hexdigest()


def _local_raw_image(raw_name: str) -> Path | None:
    for path in (ROOT / 'images').rglob(raw_name):
        if path.is_file() and path.name == raw_name:
            return path
    return None


def unpack_image(archive: Path, board_dir: Path, raw_name: str) -> tuple[Path, str]:
    """Unpack the single recovery .bin member, validating ZIP CRC on read."""
    board_dir.mkdir(parents=True, exist_ok=True)
    destination = board_dir / raw_name
    if destination.exists():
        return destination, _sha256_file(destination)
    with zipfile.ZipFile(archive) as bundle:
        members = [member for member in bundle.infolist()
                   if not member.is_dir() and member.filename.endswith('.bin')]
        if len(members) != 1:
            raise ValueError(f'{archive.name}: expected one recovery .bin member')
        member = members[0]
        partial = destination.with_name(destination.name + '.part')
        digest = hashlib.sha256()
        written = 0
        with bundle.open(member) as source, partial.open('wb') as output:
            while True:
                block = source.read(8 * 1024 * 1024)
                if not block:
                    break
                output.write(block)
                digest.update(block)
                written += len(block)
            output.flush()
            os.fsync(output.fileno())
        if written != member.file_size:
            partial.unlink(missing_ok=True)
            raise ValueError(f'{archive.name}: recovery image size mismatch')
        partial.replace(destination)
        return destination, digest.hexdigest()


def _safe_relative(path: Path) -> str:
    resolved = path.resolve()
    return str(resolved.relative_to(ROOT)) if resolved.is_relative_to(ROOT) else str(resolved)


def kernel_evidence(image: Path) -> dict:
    """Hash GPT kernel partitions for any architecture and extracted x86 kernels."""
    kernels = {}
    with image.open('rb') as stream:
        try:
            partitions = gpt(stream, image.stat().st_size, 1)
        except ValueError as exc:
            return {'kernels': kernels, 'kernel_inventory_error': str(exc)}
        for partition in partitions:
            if partition['type_guid'] != KERNEL_GUID or partition['name'] not in ('KERN-A', 'KERN-B'):
                continue
            kernel = {'partition_sha256': partition_hash(stream, partition)}
            # Some recovery images reserve 512 MiB for KERN-A. The signed
            # image occupies the beginning of that partition.
            length = min(partition['sectors'] * 512, KERNEL_READ_LIMIT)
            try:
                payload = read_at(stream, partition['start'] * 512, length)
                extracted, _ = extract_kernel(payload)
                kernel['x86_bzimage_sha256'] = hashlib.sha256(extracted).hexdigest()
            except ValueError as exc:
                kernel['x86_bzimage_error'] = str(exc)
            kernels[partition['name']] = kernel
    return {
        'kernels': kernels,
        'kernel_inventory_error': None if kernels else 'GPT contains no ChromeOS KERN-A/B partitions',
    }


def process_one(record: dict, output_root: Path, *, local_only: bool = False) -> dict | None:
    url = record['url']
    name = Path(urllib.parse.urlparse(url).path).name
    if not name:
        raise ValueError('Catalog URL has no filename')
    raw_name = name[:-4] if name.endswith('.zip') else name
    board_dir = output_root / record['board']
    raw_candidate = board_dir / raw_name
    existing_raw = raw_candidate if raw_candidate.is_file() else _local_raw_image(raw_name)
    archive_path = None
    archive_bytes = None
    archive_sha256 = None
    if existing_raw is not None:
        raw_path = existing_raw
        raw_sha256 = _sha256_file(raw_path)
        origin = 'existing local image'
    elif local_only:
        return None
    elif name.endswith('.zip'):
        archive_path = output_root / record['board'] / name
        archive_bytes, archive_sha256 = download(url, archive_path, record['remote_archive_bytes'])
        raw_path, raw_sha256 = unpack_image(archive_path, board_dir, raw_name)
        origin = 'downloaded from Google'
    else:
        raw_path = board_dir / raw_name
        archive_bytes, raw_sha256 = download(url, raw_path, record['remote_archive_bytes'])
        archive_sha256 = raw_sha256
        origin = 'downloaded raw image from Google'
    raw_bytes = raw_path.stat().st_size
    expected_raw = record.get('catalog_raw_image_bytes')
    if expected_raw is not None and raw_bytes != expected_raw:
        raise ValueError(f'Google catalog raw image length {expected_raw} differs from {raw_bytes}: {raw_path}')
    result = dict(record)
    result.update({
        'origin': origin,
        'archive_path': _safe_relative(archive_path) if archive_path else None,
        'archive_bytes': archive_bytes,
        'archive_sha256': archive_sha256,
        'raw_image_path': _safe_relative(raw_path),
        'raw_image_bytes': raw_bytes,
        'raw_image_sha256': raw_sha256,
        **kernel_evidence(raw_path),
    })
    return result


def fetch_catalog(url: str) -> tuple[dict | list, str]:
    with _request(url, 'GET') as response:
        data = response.read()
    return json.loads(data), hashlib.sha256(data).hexdigest()


def write_manifest(path: Path, report: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile('w', encoding='utf-8', dir=path.parent,
                                     prefix=path.name + '.', suffix='.tmp',
                                     delete=False) as stream:
        json.dump(report, stream, indent=2)
        stream.write('\n')
        temp_path = Path(stream.name)
    temp_path.replace(path)


def check_board(candidates: list[dict], output_root: Path, *, probe_only: bool,
                hash_local: bool) -> dict:
    result = resolve_recovery(candidates)
    result.update({
        'board': candidates[0]['board'],
        'products': candidates[0]['products'],
        'catalog_count': len(candidates),
        'highest_catalogued': candidates[0],
        'artifact': None,
    })
    if result['selection'] is not None and (hash_local or not probe_only):
        try:
            result['artifact'] = process_one(result['selection'], output_root, local_only=probe_only)
        except (OSError, ValueError, zipfile.BadZipFile) as exc:
            result['artifact_error'] = str(exc)
    return result


def run(output_root: Path, report_path: Path, workers: int, catalog_url: str = CATALOG_URL,
        google_catalog_url: str = GOOGLE_CATALOG_URL, *, probe_only: bool = False,
        hash_local: bool = False) -> int:
    historical, historical_hash = fetch_catalog(catalog_url)
    google, google_hash = fetch_catalog(google_catalog_url)
    if not isinstance(historical, dict) or not isinstance(google, list):
        raise ValueError('Unexpected recovery catalog structure')
    ranked = rank_recovery_images(merge_catalogs(historical, google))
    if not ranked:
        raise ValueError('Recovery catalogs returned no Google image candidates')
    report = {
        'scope': 'highest available Google recovery platform build per board across catalogued channels',
        'checked_at_utc': dt.datetime.now(dt.timezone.utc).isoformat(),
        'catalog_url': catalog_url,
        'catalog_sha256': historical_hash,
        'google_catalog_url': google_catalog_url,
        'google_catalog_sha256': google_hash,
        'board_count': len(ranked),
        'boards': [],
        'completed': [],
        'errors': [],
    }
    write_manifest(report_path, report)
    with ThreadPoolExecutor(max_workers=workers) as pool:
        futures = {
            pool.submit(check_board, candidates, output_root, probe_only=probe_only, hash_local=hash_local): board
            for board, candidates in ranked.items()
        }
        for future in as_completed(futures):
            board = futures[future]
            result = future.result()
            report['boards'].append(result)
            report['boards'].sort(key=lambda row: row['board'])
            if result['artifact'] is not None:
                report['completed'].append(result['artifact'])
                report['completed'].sort(key=lambda x: x['board'])
            error = result.get('artifact_error')
            if error is None and result['selection'] is None:
                error = result['checked_candidates'][-1].get('error', result['status'])
            if error is not None:
                report['errors'].append({'board': board, 'error': error})
            status = result['selection']['platform_version'] if result['selection'] else result['status']
            print(f"{len(report['boards'])}/{len(ranked)} {board} {status}", flush=True)
            write_manifest(report_path, report)
    available = sum(row['status'] == 'available' for row in report['boards'])
    print(f"available={available} hashed={len(report['completed'])} "
          f"errors={len(report['errors'])} report={report_path}")
    return 1 if report['errors'] else 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=ROOT / 'images/all-board-recoveries')
    parser.add_argument('--report', type=Path, default=DEFAULT_MANIFEST)
    parser.add_argument('--workers', type=int, default=4)
    parser.add_argument('--probe-only', action='store_true', help='check Google URLs without downloading images')
    parser.add_argument('--hash-local', action='store_true', help='hash exact local images during a probe-only run')
    parser.add_argument('--catalog-url', default=CATALOG_URL, help=argparse.SUPPRESS)
    parser.add_argument('--google-catalog-url', default=GOOGLE_CATALOG_URL, help=argparse.SUPPRESS)
    args = parser.parse_args()
    if not 1 <= args.workers <= 16:
        parser.error('--workers must be 1..16')
    try:
        return run(args.output.resolve(), args.report.resolve(), args.workers, args.catalog_url,
                   args.google_catalog_url, probe_only=args.probe_only, hash_local=args.hash_local)
    except (OSError, ValueError) as exc:
        print(f'Could not build recovery inventory: {exc}', file=sys.stderr)
        return 1


if __name__ == '__main__':
    raise SystemExit(main())

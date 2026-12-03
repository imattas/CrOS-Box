"""Fetch and unpack the latest Google recovery image for every catalog board.

The catalog supplies official Google download URLs. Recovery images and the
download manifest stay under ignored images/ and logs/ paths; nothing is run.
"""
from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile
import urllib.error
import urllib.parse
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
CATALOG_URL = 'https://cdn.jsdelivr.net/gh/MercuryWorkshop/chromeos-releases-data/data.json'
GOOGLE_PREFIX = 'https://dl.google.com/dl/edgedl/chromeos/recovery/'
USER_AGENT = 'CrOS-Box all-board recovery inventory'


def select_recovery_images(catalog: dict) -> list[dict]:
    """Select the newest stable Google recovery image per catalog board."""
    selected = []
    for board, metadata in sorted(catalog.items()):
        images = [item for item in metadata.get('images', [])
                  if isinstance(item.get('url'), str)
                  and item['url'].startswith(GOOGLE_PREFIX)]
        if not images:
            continue
        stable = [item for item in images if item.get('channel') == 'stable-channel']
        candidates = stable or images
        record = max(candidates, key=lambda item: int(item.get('last_modified', 0)))
        selected.append({
            'board': board,
            'products': metadata.get('brand_names', []),
            'channel': record.get('channel', ''),
            'platform_version': record.get('platform_version', ''),
            'linux_version': record.get('linux_version', ''),
            'url': record['url'],
        })
    return selected


def _request(url: str, method: str, headers: dict | None = None):
    request = urllib.request.Request(url, method=method,
                                     headers={'User-Agent': USER_AGENT, **(headers or {})})
    return urllib.request.urlopen(request, timeout=90)


def _sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(8 * 1024 * 1024), b''):
            digest.update(block)
    return digest.hexdigest()


def download(url: str, destination: Path) -> tuple[int, str]:
    """Resumably download one file, requiring the server's declared length."""
    destination.parent.mkdir(parents=True, exist_ok=True)
    partial = destination.with_name(destination.name + '.part')
    with _request(url, 'HEAD') as response:
        expected = int(response.headers.get('Content-Length', '0'))
    if expected <= 0:
        raise ValueError('Google download did not provide Content-Length')
    if destination.exists():
        if destination.stat().st_size != expected:
            raise ValueError(f'Existing download has wrong size: {destination}')
        return expected, _sha256_file(destination)

    offset = partial.stat().st_size if partial.exists() else 0
    if offset > expected:
        partial.unlink()
        offset = 0
    digest = hashlib.sha256()
    if offset:
        with partial.open('rb') as existing:
            for block in iter(lambda: existing.read(8 * 1024 * 1024), b''):
                digest.update(block)
    headers = {'Range': f'bytes={offset}-'} if offset else {}
    with _request(url, 'GET', headers) as response:
        status = getattr(response, 'status', response.getcode())
        if offset and status == 206:
            content_range = response.headers.get('Content-Range', '')
            if not content_range.startswith(f'bytes {offset}-'):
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
    return str(path.resolve().relative_to(ROOT.resolve()))


def process_one(record: dict, output_root: Path) -> dict:
    url = record['url']
    name = Path(urllib.parse.urlparse(url).path).name
    if not name:
        raise ValueError('Catalog URL has no filename')
    raw_name = name[:-4] if name.endswith('.zip') else name
    board_dir = output_root / record['board']
    existing_raw = _local_raw_image(raw_name)
    archive_path = None
    archive_bytes = None
    archive_sha256 = None
    if existing_raw is not None:
        raw_path = existing_raw
        raw_sha256 = _sha256_file(raw_path)
        origin = 'existing local image'
    elif name.endswith('.zip'):
        archive_path = output_root / record['board'] / name
        archive_bytes, archive_sha256 = download(url, archive_path)
        raw_path, raw_sha256 = unpack_image(archive_path, board_dir, raw_name)
        origin = 'downloaded from Google'
    else:
        raw_path = board_dir / raw_name
        archive_bytes, raw_sha256 = download(url, raw_path)
        archive_sha256 = raw_sha256
        origin = 'downloaded raw image from Google'
    result = dict(record)
    result.update({
        'origin': origin,
        'archive_path': _safe_relative(archive_path) if archive_path else None,
        'archive_bytes': archive_bytes,
        'archive_sha256': archive_sha256,
        'raw_image_path': _safe_relative(raw_path),
        'raw_image_bytes': raw_path.stat().st_size,
        'raw_image_sha256': raw_sha256,
    })
    return result


def fetch_catalog(url: str) -> dict:
    with _request(url, 'GET') as response:
        return json.load(response)


def write_manifest(path: Path, report: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile('w', encoding='utf-8', dir=path.parent,
                                     prefix=path.name + '.', suffix='.tmp',
                                     delete=False) as stream:
        json.dump(report, stream, indent=2)
        stream.write('\n')
        temp_path = Path(stream.name)
    temp_path.replace(path)


def run(output_root: Path, report_path: Path, workers: int,
        catalog_url: str = CATALOG_URL) -> int:
    catalog = fetch_catalog(catalog_url)
    selected = select_recovery_images(catalog)
    report = {
        'scope': 'latest stable official Google recovery image per catalog board; download and unpack only',
        'catalog_url': catalog_url,
        'board_count': len(selected),
        'completed': [],
        'errors': [],
    }
    write_manifest(report_path, report)
    with ThreadPoolExecutor(max_workers=workers) as pool:
        futures = {pool.submit(process_one, item, output_root): item for item in selected}
        for future in as_completed(futures):
            item = futures[future]
            try:
                result = future.result()
                report['completed'] = [x for x in report['completed'] if x['board'] != item['board']]
                report['completed'].append(result)
                report['completed'].sort(key=lambda x: x['board'])
                print(f"{len(report['completed'])}/{len(selected)} {item['board']} "
                      f"{result['raw_image_bytes']} bytes {result['raw_image_sha256'][:12]}", flush=True)
            except Exception as exc:
                report['errors'].append({'board': item['board'], 'url': item['url'], 'error': str(exc)})
                print(f"ERROR {item['board']}: {exc}", file=sys.stderr, flush=True)
            write_manifest(report_path, report)
    print(f"completed={len(report['completed'])} errors={len(report['errors'])} report={report_path}")
    return 1 if report['errors'] else 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=ROOT / 'images/all-board-recoveries')
    parser.add_argument('--report', type=Path, default=ROOT / 'logs/all-board-recovery-downloads.json')
    parser.add_argument('--workers', type=int, default=4)
    parser.add_argument('--catalog-url', default=CATALOG_URL, help=argparse.SUPPRESS)
    args = parser.parse_args()
    if not 1 <= args.workers <= 16:
        parser.error('--workers must be 1..16')
    return run(args.output.resolve(), args.report.resolve(), args.workers, args.catalog_url)


if __name__ == '__main__':
    raise SystemExit(main())

"""Verify archived references, without collecting hardware data or admitting a profile.

Print JSON to stdout; exit 1 for missing/mismatched artifacts, 2 for invalid input.
A successful exit certifies only file integrity against the supplied manifest.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[2]


def inventory(root, profile):
    root = Path(root).resolve()
    if (not isinstance(profile, dict) or not isinstance(profile.get('sources'), dict)
            or not profile['sources']
            or not isinstance(profile.get('unresolved_exact_profile'), dict)):
        raise ValueError('Expected sources and unresolved_exact_profile mappings')
    artifacts = []
    for source_id, source in sorted(profile['sources'].items()):
        if not isinstance(source, dict) or not isinstance(source.get('url'), str):
            raise ValueError(f'{source_id}: missing source URL')
        for path_key, hash_key in [('local_file', 'sha256'), ('archive_file', 'archive_sha256')]:
            if path_key == 'archive_file' and path_key not in source and hash_key not in source:
                continue
            relative, expected = source.get(path_key), source.get(hash_key)
            if (not isinstance(relative, str) or not relative or
                    not isinstance(expected, str) or not re.fullmatch('[0-9a-f]{64}', expected)):
                raise ValueError(f'{source_id}: invalid {path_key}/{hash_key}')
            path = Path(relative)
            resolved = (root / path).resolve()
            if path.is_absolute() or not resolved.is_relative_to(root):
                raise ValueError(f'{source_id}: artifact must be inside repository')
            item = dict(source=source_id, kind=path_key, path=relative,
                        url=source['url'], expected_sha256=expected)
            try:
                with resolved.open('rb') as stream:
                    actual = hashlib.file_digest(stream, 'sha256').hexdigest()
                item.update(actual_sha256=actual,
                            status='verified' if actual == expected else 'hash_mismatch')
            except FileNotFoundError:
                item['status'] = 'missing'
            artifacts.append(item)
    return {
        'scope': 'Archived reference integrity only; not matching-board evidence',
        'artifact_integrity_ok': all(x['status'] == 'verified' for x in artifacts),
        'executable_profile_authorized': False,
        'unknown_profile_fields': sorted(k for k, v in profile['unresolved_exact_profile'].items()
                                         if v is None),
        'profile': profile,
        'artifacts': artifacts,
        'next_dependency': 'Matching-board observation and provenance review per docs/gumboz-evidence-intake.md',
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=ROOT)
    parser.add_argument('--profile', type=Path, default=ROOT / 'docs/gumboz-hardware-profile.json')
    args = parser.parse_args()
    try:
        raw = args.profile.read_bytes()
        report = inventory(args.root, json.loads(raw))
        report['profile_sha256'] = hashlib.sha256(raw).hexdigest()
        print(json.dumps(report, indent=2, sort_keys=True))
        return 0 if report['artifact_integrity_ok'] else 1
    except (OSError, ValueError) as error:
        print(f'Evidence inventory failed: {error}', file=sys.stderr)
        return 2


if __name__ == '__main__':
    sys.exit(main())

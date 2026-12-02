"""Read-only Link KERN-B root binding preflight; not signature/verity validation.

Prints evidence to stdout. Opens the input only for reading. A completed audit
may report an unusable root binding; process success is not boot success.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shlex

from inspect_installed import extract_kernel, read_at
from select_boot_kernel import validated_partitions, KERNEL_TYPE

ROOT_TYPE = '3cb8e202-3b7e-47dd-8a3c-7ff2a13cfcec'


def inspect(disk):
    disk = Path(disk).resolve(strict=True)
    with disk.open('rb') as stream:
        parts = validated_partitions(stream, disk.stat().st_size)
        selected = [p for p in parts if p['name'] == 'KERN-B']
        if len(selected) != 1 or selected[0]['type_guid'] != KERNEL_TYPE:
            raise ValueError('Expected one KERN-B kernel partition')
        kernel = selected[0]
        size = kernel['sectors'] * 512
        if size > 64 * 1024 * 1024:
            raise ValueError('Kernel partition exceeds extraction bound')
        data = read_at(stream, kernel['start'] * 512, size)
        bzimage, config = extract_kernel(data)

    # This parser deliberately accepts only the observed legacy Link table.
    # Do not infer a root target from partition names or substitute ROOT-A.
    tokens = shlex.split(config)
    dm = [token[3:] for token in tokens if token.startswith('dm=')]
    roots = [token for token in tokens if token.startswith('root=')]
    if len(dm) != 1 or roots != ['root=/dev/dm-0']:
        raise ValueError('Expected one original dm-verity root table')
    fields = dm[0].split()
    if len(fields) < 6 or fields[:4] != ['1', 'vroot', 'none', 'ro'] or fields[4] != '1,0':
        raise ValueError('Unsupported device-mapper table prefix')
    if len(fields) < 8 or fields[6] != 'verity':
        raise ValueError('Expected legacy verity target')
    payload = int(fields[5])
    options = {}
    for field in fields[7:]:
        key, separator, value = field.partition('=')
        if not separator or key in options:
            raise ValueError('Malformed or duplicate verity option')
        options[key] = value
    reference = 'PARTUUID=%U/PARTNROFF=1'
    if options.get('payload') != reference or options.get('hashtree') != reference:
        raise ValueError('Unsupported original root reference')
    hashstart = int(options['hashstart'])
    if payload <= 0 or hashstart < payload:
        raise ValueError('Invalid payload/hash-tree bounds')
    adjacent = [p for p in parts if p['index'] == kernel['index'] + 1]
    if len(adjacent) != 1 or adjacent[0]['type_guid'] != ROOT_TYPE:
        raise ValueError('Kernel-relative root partition missing or wrong type')
    root = adjacent[0]
    return {
        'scope': 'Partition-reference and minimum bounds only; no signature or verity verification',
        'disk': str(disk), 'gpt_copies_validated': True,
        'kernel': kernel, 'referenced_root': root,
        'kernel_partition_sha256': hashlib.sha256(data).hexdigest(),
        'kernel_sha256': hashlib.sha256(bzimage).hexdigest(),
        'original_config': config,
        'resolved_config': config.replace('%U', kernel['guid']),
        'payload_sectors': payload, 'hashstart_sector': hashstart,
        'payload_fits': payload <= root['sectors'],
        'hashstart_inside_root': hashstart < root['sectors'],
        'normal_root_mount_demonstrated': False,
    }


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('disk', type=Path)
    args = parser.parse_args()
    print(json.dumps(inspect(args.disk), indent=2))

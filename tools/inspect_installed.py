"""Read-only inspection and extraction of the installed ChromeOS kernel.

Checks GPT CRCs and compares copied partitions against the recovery image.
This does NOT verify kernel signatures, select a bootable slot, or run firmware.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import uuid
import zlib
if __package__:
    from .output_paths import validate_outputs
else:
    from output_paths import validate_outputs

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'images/chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin'

def read_at(f, offset, count):
    f.seek(offset)
    data = f.read(count)
    if len(data) != count: raise ValueError('Truncated disk structure')
    return data

def gpt(f, disk_size, sector):
    header = read_at(f, sector * 512, 512)
    if header[:8] != b'EFI PART': raise ValueError('Missing GPT signature')
    size, crc = struct.unpack_from('<II', header, 12)
    if not 92 <= size <= 512: raise ValueError('Invalid GPT header size')
    checked = bytearray(header[:size]); checked[16:20] = bytes(4)
    if zlib.crc32(checked) != crc: raise ValueError('GPT header CRC mismatch')
    current, backup = struct.unpack_from('<QQ', header, 24)
    if current != sector or backup >= disk_size // 512: raise ValueError('GPT header location mismatch')
    lba, count, width, crc = struct.unpack_from('<QIII', header, 72)
    if width < 128 or width % 128 or count * width > 16 * 1024 * 1024:
        raise ValueError('Unsupported GPT entry dimensions')
    if lba * 512 + count * width > disk_size: raise ValueError('GPT entries outside disk')
    entries = read_at(f, lba * 512, count * width)
    if zlib.crc32(entries) != crc: raise ValueError('GPT entries CRC mismatch')
    parts = []
    for i in range(count):
        e = entries[i * width:(i + 1) * width]
        if e[:16] == bytes(16): continue
        start, end, attrs = struct.unpack_from('<QQQ', e, 32)
        if start > end or end >= disk_size // 512: raise ValueError('Partition outside disk')
        parts.append({'index': i + 1, 'name': e[56:128].decode('utf-16le').rstrip('\0'),
                      'type_guid': str(uuid.UUID(bytes_le=e[:16])),
                      'start': start, 'sectors': end - start + 1, 'attributes': attrs,
                      'guid': str(uuid.UUID(bytes_le=e[16:32]))})
    return parts

def extract_kernel(data):
    if len(data) < 112 or data[:8] != b'CHROMEOS': raise ValueError('Missing kernel keyblock')
    key_size = struct.unpack_from('<I', data, 16)[0]
    if not 112 <= key_size <= len(data) - 112: raise ValueError('Invalid keyblock size')
    preamble = data[key_size:]
    pre_size = struct.unpack_from('<I', preamble)[0]
    major, minor = struct.unpack_from('<II', preamble, 32)
    if major != 2 or minor < 1 or pre_size < 112: raise ValueError('Unsupported kernel preamble')
    load, boot = struct.unpack_from('<QQ', preamble, 48)
    header_addr, header_size = struct.unpack_from('<QI', preamble, 96)
    body_size = struct.unpack_from('<I', preamble, 88)[0]
    start = key_size + pre_size
    if not 0 < body_size <= len(data) - start: raise ValueError('Kernel body outside partition')
    body = data[start:start + body_size]
    offset = header_addr - load
    if offset < 0 or header_size < 0x290 or offset + header_size > body_size:
        raise ValueError('Kernel setup header outside body')
    config_offset = boot - load - 8192
    if config_offset < 0 or config_offset + 4096 > body_size:
        raise ValueError('Kernel configuration outside body')
    config_bytes = body[config_offset:config_offset + 4096]
    if b'\0' not in config_bytes: raise ValueError('Unterminated kernel configuration')
    config = config_bytes.split(b'\0')[0].decode('ascii')
    kernel = body[offset:offset + header_size] + body
    if kernel[0x202:0x206] != b'HdrS': raise ValueError('Missing original bzImage header')
    return kernel, config

def partition_hash(f, part):
    f.seek(part['start'] * 512)
    remaining = part['sectors'] * 512
    h = hashlib.sha256()
    while remaining:
        data = f.read(min(remaining, 1024 * 1024))
        if not data: raise ValueError('Truncated partition')
        h.update(data); remaining -= len(data)
    return h.hexdigest()

def inspect(disk, output=ROOT/'images/installed-kern-a-vmlinuz', report_path=ROOT/'logs/installed-boot-inputs.json', source=SOURCE):
    source = Path(source).resolve(strict=True)
    validate_outputs([output, report_path], [disk, source])
    with disk.open('rb') as f, source.open('rb') as source_stream:
        size = disk.stat().st_size
        parts = gpt(f, size, 1)
        if parts != gpt(f, size, size // 512 - 1): raise ValueError('GPT copies disagree')
        original = gpt(source_stream, source.stat().st_size, 1)
        by_name = {p['name']: p for p in parts}
        originals = {p['name']: p for p in original}
        for name in ('KERN-A', 'KERN-B', 'ROOT-A', 'ROOT-B', 'STATE'):
            if name not in by_name: raise ValueError('Missing ' + name)
        comparisons = {}
        for name, src in [('KERN-A', 'KERN-B'), ('KERN-B', 'KERN-B'),
                          ('ROOT-A', 'ROOT-A'), ('ROOT-B', 'ROOT-A')]:
            actual = partition_hash(f, by_name[name])
            expected = partition_hash(source_stream, originals[src])
            comparisons[name] = {'sha256': actual, 'source_partition': src,
                                 'source_sha256': expected, 'matches': actual == expected}
        part = by_name['KERN-A']
        data = read_at(f, part['start'] * 512, part['sectors'] * 512)
        kernel, config = extract_kernel(data)
        if 'root=/dev/dm-0' not in config or 'verity' not in config or 'init=/sbin/init' not in config:
            raise ValueError('Expected stock dm-verity boot configuration missing')
        command = config.replace('%U', part['guid']) + ' console=ttyS0,115200 nokaslr noapic pci=conf1'
        output.write_bytes(kernel)
        source_stream.seek(0)
        report = {'disk': str(disk.resolve()), 'recovery_source': str(source),
                  'recovery_source_sha256': hashlib.file_digest(source_stream, 'sha256').hexdigest(),
                  'gpt_crc_valid_both_copies': True,
                  'partitions': parts, 'comparisons': comparisons,
                  'extracted_kernel': str(output),
                  'extracted_kernel_sha256': hashlib.sha256(kernel).hexdigest(),
                  'original_kernel_config': config, 'boot_arguments': command,
                  'warning': 'Diagnostic direct boot only. No signature enforcement or GPT slot selection.'}
        (ROOT / 'logs').mkdir(exist_ok=True)
        report_path.write_text(json.dumps(report, indent=2) + '\n')
        print(json.dumps(comparisons, indent=2))
        if not all(item['matches'] for item in comparisons.values()):
            raise ValueError('Installed kernel/root partitions differ from original Google sources')

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--disk', type=Path, default=ROOT / 'images/cros-box-installed.img')
    parser.add_argument('--kernel-output', type=Path, default=ROOT/'images/installed-kern-a-vmlinuz')
    parser.add_argument('--report', type=Path, default=ROOT/'logs/installed-boot-inputs.json')
    parser.add_argument('--source', type=Path, default=SOURCE,
                        help='recovery image whose original ROOT-A/KERN-A partitions should match')
    args = parser.parse_args()
    inspect(args.disk, args.kernel_output, args.report, args.source)

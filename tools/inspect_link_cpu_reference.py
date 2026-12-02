"""Extract only CPU evidence from the pinned public Dell i5-3427U report.

This is a same-CPU observation, not a Link profile generator. In particular,
report row order never becomes an invented CPUID input-ECX/subleaf value.
"""
import collections
import hashlib
import html
import json
import pathlib
import re

SOURCE = pathlib.Path('downloads/link-cpu-reference-dell-xps-report.html')
SHA256 = '11601d27206c088235a1b3424cc8132a3b29726759ec06fe010d0446f9ca760c'


def inspect():
    raw = SOURCE.read_bytes()
    if hashlib.sha256(raw).hexdigest() != SHA256:
        raise ValueError('CPU reference source hash changed; review before importing')
    # Lossless byte decoding. Only ASCII labels and hex fields are interpreted.
    text = html.unescape(re.sub('<[^>]*>', ' ', raw.decode('latin-1')))
    text = re.sub(r'\s+', ' ', text)
    for token in ('AIDA64 v2.70.2200/hu', '2012-11-12', '10:54', 'Dell XPS 9Q23', 'X24'):
        if token not in text:
            raise ValueError(f'Missing reference metadata: {token}')
    blocks = list(re.finditer(r'CPUID Registers \(CPU #(\d+)( Virtual)?\):', text))
    if len(blocks) != 4:
        raise ValueError('Expected four reported logical CPUs')
    cpus = []
    for i, block in enumerate(blocks):
        end = blocks[i + 1].start() if i + 1 < len(blocks) else text.index('MSR Registers:', block.end())
        rows, counts = [], collections.Counter()
        for match in re.finditer(r'CPUID ([0-9A-F]{8}) ([0-9A-F]{8})-([0-9A-F]{8})-([0-9A-F]{8})-([0-9A-F]{8})', text[block.end():end]):
            leaf, *regs = match.groups()
            rows.append(dict(leaf=leaf, occurrence=counts[leaf], input_ecx=None,
                             **dict(zip(('eax', 'ebx', 'ecx', 'edx'), regs))))
            counts[leaf] += 1
        if len(rows) != 28:
            raise ValueError(f'Unexpected row count for CPU {block[1]}')
        brand = b''.join(int(row[reg], 16).to_bytes(4, 'little')
                         for row in rows if row['leaf'] in ('80000002', '80000003', '80000004')
                         for reg in ('eax', 'ebx', 'ecx', 'edx')).decode('ascii').strip(' \0')
        if brand != 'Intel(R) Core(TM) i5-3427U CPU @ 1.80GHz':
            raise ValueError(f'Unexpected CPU brand: {brand}')
        signature = next(row['eax'] for row in rows if row['leaf'] == '00000001')
        if signature != '000306A9':
            raise ValueError('CPU signature does not match the reference')
        cpus.append(dict(report_cpu=int(block[1]), report_virtual_label=bool(block[2]), rows=rows))
    start = text.index('MSR Registers:')
    msrs = {m[1]: ''.join(m.groups()[1:]) for m in re.finditer(
        r'MSR ([0-9A-F]{8}) ([0-9A-F]{4})-([0-9A-F]{4})-([0-9A-F]{4})-([0-9A-F]{4})', text[start:])}
    if msrs['000001A0'] != '0000000000850089' or msrs['0000008B'] != '0000001300000000':
        raise ValueError('Selected MSR observations differ')
    return {
        'source': dict(url='https://www.hwsw.hu/kepek/hirek/2012/12/xps/report.htm',
                       local_path=SOURCE.as_posix(), sha256=SHA256, bytes=len(raw),
                       report_date='2012-11-12', report_time='10:54', tool='AIDA64 v2.70.2200/hu',
                       machine='Dell XPS 9Q23', bios='X24 (2012-08-20)',
                       cpu='Intel Core i5-3427U', signature='000306A9'),
        'scope': 'Published same-CPU Dell observation, not Link firmware or a runtime profile. '
                 'Input ECX is not printed; occurrence is NOT a subleaf index. '
                 'Virtual labels are preserved verbatim, not proof of a hypervisor.',
        'cpus': cpus,
        'selected_msrs': {k: msrs[k] for k in ('00000017', '0000001B', '00000035', '0000008B', '000001A0')},
    }


if __name__ == '__main__':
    result = inspect()
    destination = pathlib.Path('docs/link-cpu-reference.json')
    destination.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(f'{destination}: {len(result["cpus"])} CPUs, 28 rows each; source hash and CPU identity verified')

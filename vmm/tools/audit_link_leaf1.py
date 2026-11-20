"""Audit the published same-CPU leaf 1 against the current interpreter.

This produces evidence, never runtime CPUID values or a Link hardware profile.
Run from the repository root. Source drift is an error requiring review.
"""
import hashlib
import json
from pathlib import Path

from inspect_link_cpu_reference import inspect


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def audit():
    reference = inspect()  # verifies the original report, not just derived JSON
    manual = Path('downloads/intel-325383-cpuid.pdf')
    if digest(manual) != '9e7e8214b2ec35082c10e89c4ca63870a733bf91bf45c76421c6cc722d37b72f':
        raise ValueError('Intel CPUID manual changed')
    interpreter = Path('vmm/src/x86_firmware.c')
    if digest(interpreter) != '8945ed93d2ecd81f4aa5182f8f73bdb51f7ade69547e21f970ad59ca2c43e55c':
        raise ValueError('Interpreter changed; re-audit all CR4 mutation paths')
    source = interpreter.read_text()
    if ('memset(s,0,sizeof *s);s->ip=0xfff0;' not in source or
            'if(cr==4 && (value&~0x204u))return X86_FW_UNSUPPORTED;' not in source):
        raise ValueError('Re-audit CR4 reset/write paths before using this finding')
    rows = []
    for cpu in reference['cpus']:
        candidates = [r for r in cpu['rows'] if r['leaf'] == '00000001']
        if len(candidates) != 1:
            raise ValueError('Expected one leaf-1 observation per CPU')
        row = candidates[0]
        ebx, ecx = int(row['ebx'], 16), int(row['ecx'], 16)
        rows.append({
            'report_cpu': cpu['report_cpu'], 'observed': row,
            'initial_apic_id': ebx >> 24,
            'clflush_line_bytes': ((ebx >> 8) & 255) * 8,
            'max_addressable_logical_id_field': (ebx >> 16) & 255,
            'osxsave': bool(ecx & (1 << 27)),
            'xsave': bool(ecx & (1 << 26)),
            'avx': bool(ecx & (1 << 28)),
            'snapshot_compatible_with_current_interpreter_cr4': not bool(ecx & (1 << 27)),
        })
    return {
        'scope': 'Offline same-CPU snapshot audit; no generated runtime profile or guest progress',
        'sources': reference['source'],
        'intel_manual': {
            'url': 'https://cdrdv2-public.intel.com/835757/325383-sdm-vol-2abcd.pdf',
            'path': str(manual), 'sha256': digest(manual),
            'sections': 'CPUID table 3-17 leaf 1; table 3-19 OSXSAVE',
            'extract': 'downloads/intel-link-cpuid-leaf1-source.txt',
            'extract_sha256': digest('downloads/intel-link-cpuid-leaf1-source.txt'),
        },
        'interpreter': {'path': str(interpreter), 'sha256': digest(interpreter),
                        'cr4_reset': 0, 'accepted_cr4_mask': '00000204',
                        'osxsave_can_be_set': False},
        'rows': rows,
        'conclusions': [
            'Leaf 1 is not an ECX-indexed subleaf interface; report input ECX remains unknown, not reconstructed.',
            'OSXSAVE is live CR4 state, not a static SKU capability. Copying these observed ECX values would contradict current interpreter state.',
            'EBX logical-ID field describes addressable capacity, not the number of running virtual processors. Do not replace it with the report row count.',
            'Clearing OSXSAVE alone does not establish an executable XSAVE/AVX profile, consistent topology, or MSR initialization.',
            'The Dell snapshot remains distinct from Link reset state. This audit alone does not authorize runtime CPUID; see the separate bounded target-profile inventory.',
        ],
    }


if __name__ == '__main__':
    result = audit()
    destination = Path('docs/link-leaf1-audit.json')
    destination.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(f'{destination}: {len(result["rows"])} observations audited; no runtime profile emitted')

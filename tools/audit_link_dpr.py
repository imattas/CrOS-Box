"""Record conflicting DPR evidence without manufacturing register semantics."""
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REV = '5e26df13aa2d58d9ec9d3cd667e9d62c86fc3f37'
PINS = {
    'downloads/intel-txt-315168-017-7.pdf': '074afd202020162d3f132e3f2badb31b41b372cf81abb299fae4b543d642c662',
    'downloads/coreboot-dpr-history-ede87184.json': '8d2bf3a5ded8960f2f8ac459bb6cf12fe4637ecac67688ed9e92867446025293',
    'downloads/coreboot-dpr-history-68ff3372.json': '62c540c25269f8bfb38e757cda58a97e736c980292946fd043a855f26cfb551b',
    'downloads/intel-326769-004.pdf': 'd44d50387302718a8b01ad6b2a2b6913b6351e9c8eebb093c644a247d023a00a',
    'logs/link-original-coreboot_ram.bin': 'eb0e40351220b2b42f9ea7c8958714dc916f55d0f14e1914f05f0a4b36553a88',
    'downloads/coreboot-dpr-romstage.c': '87ed21f2125f5314207c17fd53f14e8c9f8e7839a05b5d1c0301f4f3c264b022',
    'downloads/coreboot-dpr-memmap.c': '0b63dc203ee312b3bdee9c6bf85bba1eeb11f96ab5acce4b039ba86ab8e211ea',
    'downloads/coreboot-dpr-host-bridge.h': '07add62c6800bcaac94644cafb0bee4a5ece40966d3f3846b4dd7ee8f6231aba',
    'downloads/coreboot-dpr-txt-register.h': '461251a3f965c57b2a627b0a9635e754602c6e53e24853aaef861d0d4e9b99ba',
    'downloads/link-published-raminit.c': '57c8093a86ff891568d7a130a891dd956d252efb41106370b2c137439d5a10d2',
    'downloads/link-published-raminit.h': '8ffdf9b851721c38134c8a26f9c7b936821f7ca6a7ae422b8576f1c970254c50',
}


def main():
    for path, expected in PINS.items():
        if hashlib.sha256((ROOT/path).read_bytes()).hexdigest() != expected:
            raise ValueError('Evidence changed: ' + path)
    stage = (ROOT/'logs/link-original-coreboot_ram.bin').read_bytes()
    # Original read/OR/write; not proof the physical register accepts the bit.
    expected = bytes.fromhex('a15c0000f083c801a35c0000f0')
    if stage[0x3a98b:0x3a998] != expected:
        raise ValueError('Original DPR finalizer bytes changed')
    memory_history = json.loads((ROOT/'downloads/coreboot-dpr-history-ede87184.json').read_text())
    boot_history = json.loads((ROOT/'downloads/coreboot-dpr-history-68ff3372.json').read_text())
    if ('DPR base 0x7fd00000 size 3M' not in memory_history['message'] or
            'Dell OptiPlex 9010' not in boot_history['message']):
        raise ValueError('Published hardware-test evidence changed')
    paths = ['src/northbridge/intel/sandybridge/romstage.c',
             'src/northbridge/intel/sandybridge/memmap.c',
             'src/northbridge/intel/sandybridge/registers/host_bridge.h',
             'src/security/intel/txt/txt_register.h']
    report = {
        'scope': 'Pinned source comparison; no DPR implementation or additional firmware execution',
        'original_sequence': {'stage_offset': '0x3a98b', 'bytes': expected.hex(),
                              'operations': ['read32 F000005C', 'OR bit 0', 'write32 F000005C']},
        'intel_326769_004': {
            'page': 57, 'section': '2.5.16', 'visually_checked': True,
            'render_command': 'pdftoppm -f 57 -l 57 -singlefile -scale-to 1600 -png downloads/intel-326769-004.pdf logs/intel-dpr-page57',
            'reset': '0', 'bit_0': 'RO reserved', 'bit_1': 'RO-V PRS',
            'bit_2': 'RW-L EPM', 'bits_31_3': 'RO reserved',
            'conflict': 'No lock or size/top fields defined despite whole-register RW-KL access summary',
            'routing_page': 22,
            'routing_scope': 'DPR applies to DMA and GMADR after VT-d, independent of other protection checks',
        },
        'newer_coreboot': {
            'revision': REV,
            'urls': [f'https://github.com/coreboot/coreboot/blob/{REV}/{p}' for p in paths],
            'field_layout': {'lock': [0, 0], 'prs': [1, 1], 'epm': [2, 2],
                             'size_mib': [11, 4], 'top_mib': [31, 20]},
            'chipset_specific_behavior': [
                'Sandybridge romstage programs lock=1, epm=1, configured size before RAM init when INTEL_TXT is enabled',
                'DPR top described as hardware-updated read-only mirror of TSEG base',
                'Usable-memory calculation subtracts DPR size when EPM is set',
            ],
            'limit': 'Newer board-generation-specific software evidence; not the original Link firmware revision or a hardware observation',
        },
        'published_test_history': {
            'memory_commit': memory_history['sha'], 'memory_url': memory_history['url'],
            'memory_observation': {'tseg_base': '0x80000000', 'dpr_base': '0x7fd00000', 'dpr_size_mib': 3},
            'boot_commit': boot_history['sha'], 'boot_url': boot_history['url'],
            'boot_observation': 'Author reports Dell OptiPlex 9010 TXT boot with QubesOS/TBoot and recovery after forced power-button shutdown or power removal',
            'limit': 'Published author reports, not reproduced here; not Link measurements, register traces, or proof of DMA isolation/PRS timing',
        },
        'txt_guide': {
            'document': '315168-017 revision 017.7, October 2025',
            'url': 'https://cdrdv2-public.intel.com/315168/315168_TXT_MLE_DG_rev_017_7.pdf',
            'pages': [21, 109, 110],
            'register': 'TXT MMIO offset 0x330, not the chipset PCI register at 0x5c',
            'field_distinction': 'TXT.DPR bits 3:1 are reserved; do not transplant the PCI EPM/PRS fields',
            'applicability_note': 'Guide describes migration to uncore PCI DPR on SGX platforms and refers back to platform datasheets; this does not establish Link behavior',
        },
        'remaining_requirements': [
            'Resolve lock and field applicability against the target processor/profile',
            'Establish lock reset domain and retained state',
            'Establish EPM-to-PRS transition and pending DMA behavior',
            'Enforce the active protected interval on DMA/GMADR accesses after translation',
            'Keep ordinary CPU accesses and independent protection checks separate',
        ],
        'decision': 'Keep original finalizer probe stopped at DPR; neither ignore bit 0 nor copy a newer-CPU register wholesale',
        'artifacts': PINS,
    }
    out = ROOT/'docs/link-dpr-evidence.json'
    out.write_text(json.dumps(report, indent=2) + '\n')
    print('Pinned DPR conflict and chipset-specific source evidence verified; no emulated response supplied')
    print(out)


if __name__ == '__main__':
    main()

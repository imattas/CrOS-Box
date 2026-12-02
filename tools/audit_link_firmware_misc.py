"""Original firmware MISC_ENABLE write intent, not executed/reset state."""
import hashlib
import json
from pathlib import Path
from capstone import Cs, CS_ARCH_X86, CS_MODE_32

ROOT = Path(__file__).resolve().parents[1]
PINS = {
    'logs/link-original-coreboot_ram.bin': 'eb0e40351220b2b42f9ea7c8958714dc916f55d0f14e1914f05f0a4b36553a88',
    'downloads/link-published-model-206ax-init.c': 'eebed90bcb83875ca3119c6b5239591bb5277b07405f587fa1a29d28bd9411b0',
}


def main():
    report = ROOT / 'docs/link-firmware-misc-evidence.json'
    report.write_text(json.dumps({'status': 'incomplete'}) + '\n')
    for name, expected in PINS.items():
        if hashlib.sha256((ROOT / name).read_bytes()).hexdigest() != expected:
            raise ValueError('Evidence changed: ' + name)
    stage = (ROOT / 'logs/link-original-coreboot_ram.bin').read_bytes()
    start, end = 0x275, 0x2c9
    instructions = list(Cs(CS_ARCH_X86, CS_MODE_32).disasm(stage[start:end], 0x100000+start))
    if sum(i.size for i in instructions) != end-start:
        raise ValueError('Incomplete decode')
    decoded = {i.address: (i.mnemonic, i.op_str) for i in instructions}
    required = {
        0x100275: ('mov', 'ebp, 0x602'),
        0x1002af: ('mov', 'ecx, ebp'),
        0x1002bc: ('mov', 'cx, 0x1a0'),
        0x1002c0: ('rdmsr', ''),
        0x1002c2: ('or', 'eax, 0x10009'),
        0x1002c7: ('wrmsr', ''),
    }
    if any(decoded.get(a) != op for a, op in required.items()):
        raise ValueError('Original MISC sequence changed')
    # Pin the complete interval too: intermediate instructions must not silently
    # change the EBP/ECX dependency or introduce a branch around the sequence.
    expected = ('bd0206000089e90f322500e0ffff8954241c89442418b801000000'
                '8b74241889df0fa289fb8b54241881ce9001000081ca18010000'
                '3d0006030089e90f42f28b54241c89f00f3066b9a0010f320d090001000f30')
    if stage[start:end].hex() != expected:
        raise ValueError('Original dataflow interval changed')
    report.write_text(json.dumps({
        'status': 'passed', 'scope': 'Static original-firmware write intent only',
        'artifacts': PINS,
        'source_url': 'https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/4bef46f6aa2be4e5ede97541673685ff6e1c3795/src/cpu/intel/model_206ax/model_206ax_init.c',
        'source_revision_matches_original': False,
        'instructions': [{'address': hex(i.address), 'bytes': i.bytes.hex(),
                          'instruction': (i.mnemonic+' '+i.op_str).strip()} for i in instructions],
        'requested_transform': 'new = old | 0x10009',
        'requested_set_bits': [0, 3, 16],
        'limits': ['No cold-reset or complete handoff value', 'No path execution demonstrated',
                   'No proof hardware accepts bit 3 or assigns it published-source semantics',
                   'No exhaustive inventory of other firmware writes', 'No runtime behavior changed'],
    }, indent=2)+'\n')
    print('Original MISC_ENABLE read/OR/write intent verified; no handoff value inferred')


if __name__ == '__main__':
    main()

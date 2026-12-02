"""Compare original Link reservation arithmetic with published hardware rules.

Static evidence only: neither a register readback nor original guest execution.
"""
import hashlib
import json
import struct
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from audit_link_memory_map import ROOT, PINS

EXTRACT = 'downloads/intel-326769-004-reservations.txt'
EXTRACT_SHA = '897a2417802cfb42fa018735a83ec6aa7c56fb98c1d182a0e9bdf4fa5e5c36ad'
FINALIZE = 'downloads/link-published-sandybridge-finalize.c'
FINALIZE_SHA = '250122d721b9b768236b4e74c5cd88a6cb1df460ddf57d8014e3f6a5eabb7219'
DISPATCH_PINS = {
    'downloads/link-published-cpu-finalize.c': '70643c71a7e33a82795a0b52a0d010cbb162b796a67331115ce3731383f79d31',
    'downloads/link-published-cpu-model.h': 'd96fe5aa512ba7758f158cca44eef6ebe965f15e0d7b35472b8ee6127ade67c6',
    'downloads/link-published-pch-smihandler.c': 'a42350a9985a545c8995965a5b0733b2ddf34290ca9cb38d61253172b0ee904c',
    'downloads/link-published-mainboard-smi.c': 'd3aeea4da6515dd422ab76daa70e378006a8455a78bb1998556b49b298297376',
    'downloads/link-published-mainboard.c': 'a2c3d22285d60cb124ebc1c1b33ae50826f1f40a515c5f24cca368e76de7d479',
}


def main():
    pins = {**PINS, EXTRACT: EXTRACT_SHA, FINALIZE: FINALIZE_SHA, **DISPATCH_PINS}
    for name, expected in pins.items():
        if hashlib.sha256((ROOT / name).read_bytes()).hexdigest() != expected:
            raise ValueError('Evidence changed: ' + name)
    stage = (ROOT / 'logs/link-original-coreboot_ram.bin').read_bytes()
    code = stage[0x176c:0x18da]
    insns = list(Cs(CS_ARCH_X86, CS_MODE_32).disasm(code, 0x10176c))
    decoded = {i.address: (i.mnemonic, i.op_str) for i in insns}
    required = {
        0x10176e: ('push', '0x50'),
        0x101771: ('call', '0x10ec39'),
        0x101779: ('test', 'al, 2'),
        0x10177d: ('jne', '0x10182a'),
        0x101793: ('mov', 'ecx, esi'),
        0x101798: ('shr', 'cx, 3'),
        0x10179c: ('and', 'ecx, 0x1f'),
        0x10179f: ('shl', 'ecx, 0xf'),
        0x1017c6: ('shl', 'esi, 2'),
        0x1017c9: ('and', 'esi, 0xc00'),
        0x10182e: ('push', '0xb8'),
        0x101834: ('call', '0x10ec67'),
        0x101839: ('mov', 'ecx, eax'),
        0x10183b: ('mov', 'eax, dword ptr [0x13f898]'),
        0x101840: ('sub', 'eax, ecx'),
        0x101854: ('sbb', 'edx, edi'),
        0x10185a: ('shrd', 'eax, edx, 0xa'),
    }
    if sum(i.size for i in insns) != len(code) or any(decoded.get(a) != v for a, v in required.items()):
        raise ValueError('Original reservation arithmetic changed')
    # This is a location in the expanded stage image, not an asserted runtime
    # SMM entry point. The firmware's relocation/call ordering is not executed.
    locks = list(Cs(CS_ARCH_X86, CS_MODE_32).disasm(stage[0x3a97c:0x3aa0d], 0x13a97c))
    lock_offsets = [0x50, 0x5c, 0x78, 0x90, 0x98, 0xa0, 0xa8, 0xb0, 0xb4, 0xb8, 0xbc]
    expected_locks = []
    for offset in lock_offsets:
        register, width = ('ax', 'word') if offset == 0x50 else ('eax', 'dword')
        memory = f'{width} ptr [{hex(0xf0000000 + offset)}]'
        expected_locks.extend([('mov', f'{register}, {memory}'),
                               ('or', 'ah, 4' if offset == 0x78 else 'eax, 1'),
                               ('mov', f'{memory}, {register}')])
    if [(i.mnemonic, i.op_str) for i in locks] != expected_locks or sum(i.size for i in locks) != 0x91:
        raise ValueError('Original lock sequence changed')
    dispatch = list(Cs(CS_ARCH_X86, CS_MODE_32).disasm(stage[0x3a8c8:0x3a979], 0x13a8c8))
    dispatch_decoded = {i.address: (i.mnemonic, i.op_str) for i in dispatch}
    dispatch_required = {
        0x13a8c9: ('call', '0x13cc07'),
        0x13a8ce: ('add', 'ebx, 0x43e6'),
        0x13a8d8: ('mov', 'al, byte ptr [esp + 0x10]'),
        0x13a8dc: ('cmp', 'al, 0xcb'),
        0x13a8de: ('je', '0x13a8ee'),
        0x13a8ee: ('cmp', 'dword ptr [ebx - 0x3f8], 0'),
        0x13a8f5: ('je', '0x13a909'),
        0x13a907: ('jmp', '0x13a96e'),
        0x13a909: ('call', '0x13ac6c'),
        0x13a90e: ('call', '0x13aaf8'),
        0x13a913: ('call', '0x13a97c'),
        0x13a918: ('call', '0x1376c1'),
        0x13a91d: ('mov', 'dword ptr [ebx - 0x3f8], 1'),
    }
    if sum(i.size for i in dispatch) != 0xb1 or any(dispatch_decoded.get(a) != v for a, v in dispatch_required.items()):
        raise ValueError('Original finalization dispatch changed')
    # NOP padding then a standard PIC thunk loads the caller's return address.
    if stage[0x3cc07:0x3cc13] != b'\x90' * 8 + b'\x8b\x1c\x24\xc3':
        raise ValueError('Original PIC thunk changed')
    guard_offset = 0x3a8ce + 0x43e6 - 0x3f8
    if struct.unpack_from('<I', stage, guard_offset)[0] != 0:
        raise ValueError('Initial finalization guard changed')
    if stage[0x1404e:0x14053] != bytes.fromhex('b0cbe6b2c3'):
        raise ValueError('Original APMC trigger bytes changed')
    # Audit whole routines, including the tail call and both halves of the
    # MSR helper. Addresses are expanded-image locations, not SMM runtime PCs.
    cpu = list(Cs(CS_ARCH_X86, CS_MODE_32).disasm(stage[0x37688:0x3770c], 0x137688))
    cpu_expected = '''push ebp
mov ecx, eax
mov ebp, eax
push edi
push esi
mov esi, edx
rdmsr
cmp esi, 0x1f
ja 0x1376a9
mov ecx, esi
mov edi, 1
shl edi, cl
test eax, edi
jne 0x1376bd
or eax, edi
jmp 0x1376b9
lea ecx, [esi - 0x20]
mov edi, 1
shl edi, cl
test edx, edi
jne 0x1376bd
or edx, edi
mov ecx, ebp
wrmsr
pop esi
pop edi
pop ebp
ret
push edi
mov edx, 0xf
mov eax, 0xe2
call 0x137688
mov eax, 1
mov edi, ebx
cpuid
mov ebx, edi
and ecx, 0x2000000
je 0x1376f0
xor edx, edx
mov eax, 0x13c
call 0x137688
mov edx, 0x16
mov eax, 0x1aa
call 0x137688
pop edi
xor edx, edx
mov eax, 0x2e7
jmp 0x137688'''.splitlines()
    if (sum(i.size for i in cpu) != 0x84 or
            [(i.mnemonic + ' ' + i.op_str).strip() for i in cpu] != cpu_expected):
        raise ValueError('Original CPU finalizer or MSR helper changed')
    mib = 1024 * 1024
    result = {
        'scope': 'Static original arithmetic versus Intel register contract; no emulation or observed board values',
        'original_function': '0x101635 domain set_resources',
        'finalization_dispatch': {
            'stage_image_offset': '0x3a8c8',
            'command': '0xcb', 'initial_guard': 0, 'guard_stage_offset': hex(guard_offset),
            'behavior': 'Nonzero guard skips finalizers; zero guard calls four routines then stores 1',
            'call_targets_as_stage_addresses': ['0x13ac6c', '0x13aaf8', '0x13a97c', '0x1376c1'],
            'published_call_order': ['intel_me_finalize_smm', 'intel_pch_finalize_smm', 'intel_sandybridge_finalize_smm', 'intel_model_206ax_finalize_smm'],
            'identity_limit': 'Northbridge and CPU targets independently matched; ME/PCH roles remain source-order correspondence in this audit',
            'verified_instructions': [{'stage_image_address': hex(i.address), 'bytes': i.bytes.hex(),
                                       'instruction': i.mnemonic + ' ' + i.op_str}
                                      for i in dispatch if i.address in dispatch_required],
            'trigger': {'stage_image_offset': '0x1404e', 'bytes': 'b0cbe6b2c3',
                        'instructions': ['mov al, 0xcb', 'out 0xb2, al', 'ret'],
                        'published_context': 'mainboard_suspend_resume; not evidence of cold-boot invocation'},
            'published_pch_dispatch': 'Reads APM_CNT, relocates mainboard callback with tseg_relocate, invokes callback with command',
            'source_urls': ['https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/4bef46f6aa2be4e5ede97541673685ff6e1c3795/' + p for p in [
                'src/southbridge/intel/bd82x6x/smihandler.c', 'src/mainboard/google/link/mainboard_smi.c', 'src/mainboard/google/link/mainboard.c']],
            'unproven': ['Original SMI delivery', 'SMM relocation and runtime address', 'Cold-boot invocation order', 'Successful finalizer execution and RSM'],
        },
        'cpu_finalization': {
            'stage_image_offset': '0x376c1',
            'helper_stage_image_offset': '0x37688',
            'matching_published_function': 'intel_model_206ax_finalize_smm',
            'published_source_url': 'https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/4bef46f6aa2be4e5ede97541673685ff6e1c3795/src/cpu/intel/model_206ax/finalize.c',
            'revision_limit': 'Published source differs from original firmware; instruction sequence independently checked',
            'operations': [
                {'msr': '0xe2', 'set_bit': 15, 'source_name': 'MSR_PMG_CST_CONFIG_CONTROL'},
                {'msr': '0x13c', 'set_bit': 0, 'source_name': 'MSR_FEATURE_CONFIG',
                 'condition': 'CPUID leaf 1 ECX bit 25 set'},
                {'msr': '0x1aa', 'set_bit': 22, 'source_name': 'MSR_MISC_PWR_MGMT'},
                {'msr': '0x2e7', 'set_bit': 0, 'source_name': 'MSR_LT_LOCK_MEMORY', 'tail_call': True},
            ],
            'helper_behavior': 'RDMSR, test selected bit, return without WRMSR if set; otherwise OR only that bit and WRMSR with original index',
            'power_limit_block': 'Optional published LOCK_POWER_CONTROL_REGISTERS operations absent in this original routine',
            'verified_instructions': [{'stage_image_address': hex(i.address), 'bytes': i.bytes.hex(),
                                       'instruction': (i.mnemonic + ' ' + i.op_str).strip()} for i in cpu],
            'not_established': ['MSR reset values and hardware side effects', 'Runtime CPUID AES value',
                                'SMM entry and relocation', 'Original finalizer execution or RSM'],
        },
        'lock_sequence': {
            'stage_image_offset': '0x3a97c',
            'runtime_entry_or_order_proven': False,
            'matching_published_function': 'intel_sandybridge_finalize_smm',
            'published_source_url': 'https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/4bef46f6aa2be4e5ede97541673685ff6e1c3795/src/northbridge/intel/sandybridge/finalize.c',
            'revision_limit': 'Published source revision differs from original firmware',
            'config_offsets': [hex(o) for o in lock_offsets],
            'verified_instructions': [{'stage_image_address': hex(i.address), 'bytes': i.bytes.hex(),
                                       'instruction': i.mnemonic + ' ' + i.op_str} for i in locks],
        },
        'verified_instructions': [{'address': hex(i.address), 'bytes': i.bytes.hex(),
                                   'instruction': i.mnemonic + ' ' + i.op_str}
                                  for i in insns if i.address in required],
        'original_arithmetic': {
            'graphics_branch': 'GGC bit 1 clear',
            'gms_size_bytes': '((GGC >> 3) & 31) * 32 MiB',
            'ggms_size_bytes': '((GGC >> 8) & 3) * 1 MiB',
            'tseg_size_kib': '(UMA base - raw TSEGMB readback) >> 10',
        },
        'published_contract': {
            'gms': {'0': '0 MiB', '1..16': 'code * 32 MiB', '17': '1 GiB', '18..31': 'reserved'},
            'ggms': {'0': '0 MiB', '1': '1 MiB', '2': '2 MiB', '3': 'reserved'},
            'ivd_bit_1': 'IGD VGA decode disable, not a general device-disable bit',
            'bios_constraint': 'IVD=0 requires nonzero GMS; disabled Device 2 requires IVD=1',
            'cpu_tseg_protection': 'SMRR and SMM/cache attributes; TSEGMB is used for DMA protection',
            'dpr': 'DMA/GMADR protection after VT-d translation; not a CPU exclusion rule',
            'gsm': 'Direct access prohibited; translation/fetch access is distinct',
        },
        'illustrative_comparisons_not_execution': {
            'gms_17': {'original_bytes': 17 * 32 * mib, 'hardware_bytes': 1024 * mib},
            'ggms_3': {'original_bytes': 3 * mib, 'hardware': 'reserved, no assured behavior'},
            'tseg_lock_bit': {
                'uma_base': '0x20000000', 'unlocked_tseg': '0x1f800000', 'locked_tseg': '0x1f800001',
                'unlocked_original_kib': (0x20000000 - 0x1f800000) >> 10,
                'locked_original_kib': (0x20000000 - 0x1f800001) >> 10,
                'limit': 'Shows ordering sensitivity; does not establish actual firmware lock timing',
            },
        },
        'integration_requirements': [
            'Do not implement hardware GMS/GGMS solely from the old firmware size formula',
            'Do not choose a GGC value solely to make allocator execution succeed',
            'Keep CPU, SMM, DMA and graphics translation permissions distinct',
            'Establish lock ordering before constructing a post-DRAM firmware entry state',
            'Preserve unsupported behavior for reserved encodings and missing protection state',
        ],
        'artifacts': pins,
    }
    output = ROOT / 'docs/link-reserved-memory-audit.json'
    output.write_text(json.dumps(result, indent=2) + '\n')
    print('Original GGC/TSEG arithmetic, northbridge locks and CPU finalizer instructions verified')
    print(output)


if __name__ == '__main__':
    main()

"""Resolve a candidate ROM using published Gumboz coreboot rules, read-only.

This does not identify fitted board hardware, create FSP HOBs, or configure a GPU.
Unlike firmware's fallback on a missing HOB, unknown evidence is rejected here.
"""
import argparse
import hashlib
import json

from inspect_atom_rom import ROOT, ROMS

SOURCE = 'https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/picasso/'


def uint32(value):
    if type(value) is not int or not 0 <= value <= 0xffffffff:
        raise ValueError('Expected an unsigned 32-bit integer')


def resolve(physical_pci_id, cpuid_eax, hob_silicon_id):
    for value in (physical_pci_id, cpuid_eax):
        uint32(value)
    if hob_silicon_id is not None:
        uint32(hob_silicon_id)
    if physical_pci_id != 0x100215d8:
        raise ValueError('Only the published 1002:15d8 ROM-remapping path is supported')
    # soc_util.c:get_silicon_type tests Family 17h Model 20h first. For
    # apparent Model 18h/11h, a missing HOB cannot rule out disguised RV2.
    if cpuid_eax >> 4 == 0x00820f01 >> 4:
        silicon = 'RV2'
    elif hob_silicon_id is None:
        raise ValueError('FSP silicon-ID evidence required to distinguish disguised Raven2')
    elif hob_silicon_id & (1 << 30):
        silicon = 'RV2'
    elif cpuid_eax >> 4 == 0x00810f81 >> 4:
        silicon = 'PCO'
    elif cpuid_eax >> 4 == 0x00810f10 >> 4:
        silicon = 'RV1'
    else:
        raise ValueError('Unknown silicon; refuse firmware fallback ROM selection')
    # graphics.c:map_oprom_vendev_rev deliberately changes the lookup ID.
    rom = ('gumboz-pci1002-15dd-c4.rom' if silicon == 'RV2'
           else 'gumboz-pci1002-15d8-c1.rom')
    return {'physical_pci_id': '1002:15d8', 'cpuid_eax': f'{cpuid_eax:08x}',
            'hob_silicon_id': hob_silicon_id, 'silicon': silicon, 'rom': rom,
            'selected_board_gpu': None, 'sources': [SOURCE + name for name in
                ('graphics.c', 'soc_util.c', 'include/soc/cpu.h')]}


def verify_rom(name, data):
    digest = hashlib.sha256(data).hexdigest()
    if name not in ROMS or digest != ROMS[name]:
        raise ValueError('Unknown or altered original ROM')
    return digest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pci-id', type=lambda s: int(s, 0), required=True)
    parser.add_argument('--cpuid', type=lambda s: int(s, 0), required=True)
    parser.add_argument('--hob-silicon-id', type=lambda s: int(s, 0))
    args = parser.parse_args()
    try:
        result = resolve(args.pci_id, args.cpuid, args.hob_silicon_id)
        result['rom_sha256'] = verify_rom(result['rom'],
                                        (ROOT / 'images' / result['rom']).read_bytes())
    except (ValueError, OSError) as error:
        parser.error(str(error))
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()

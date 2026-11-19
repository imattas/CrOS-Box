"""Read-only ATOM table inventory for the two preserved Gumboz AMD ROMs.

Layouts: original kernel f1167629f209, drivers/gpu/drm/amd/include/atomfirmware.h.
No ATOM commands are executed and no runtime GPU state is inferred.
"""
import hashlib
import json
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[2]
SOURCE = 'https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/atomfirmware.h'
ROMS = {
    'gumboz-pci1002-15d8-c1.rom': '7e163ca6016b404b4064d271df1a77960d19aa542d0aaed3beb7fb50595b77de',
    'gumboz-pci1002-15dd-c4.rom': '57e34ca58781d979ccff256240502c35ac319defb5aa6f949f516396ce74606b',
}
NAMES = '''utilitypipeline multimedia_info smc_dpm_info sw_datatable3 firmwareinfo
sw_datatable5 lcd_info sw_datatable7 smu_info sw_datatable9 sw_datatable10
vram_usagebyfirmware gpio_pin_lut sw_datatable13 gfx_info powerplayinfo
sw_datatable16 sw_datatable17 sw_datatable18 sw_datatable19 sw_datatable20
sw_datatable21 displayobjectinfo indirectioaccess umc_info sw_datatable25
sw_datatable26 dce_info vram_info sw_datatable29 integratedsysteminfo
asic_profiling_info voltageobject_info sw_datatable33 sw_datatable34'''.split()

# atom_master_list_of_command_functions_v2_1: preserve internal slots by name.
COMMAND_NAMES = [f'cmd_function{i}' for i in range(81)]
for index, name in {
    0: 'asic_init', 4: 'digxencodercontrol', 10: 'setengineclock',
    11: 'setmemoryclock', 12: 'setpixelclock', 13: 'enabledisppowergating',
    34: 'blankcrtc', 35: 'enablecrtc', 41: 'getsmuclockinfo',
    42: 'selectcrtc_source', 46: 'setdceclock', 47: 'getmemoryclock',
    48: 'getengineclock', 49: 'setcrtc_usingdtdtiming',
    50: 'externalencodercontrol', 54: 'processi2cchanneltransaction',
    60: 'computegpuclockparam', 63: 'dynamicmemorysettings',
    64: 'memorytraining', 67: 'setvoltage', 69: 'readefusevalue',
    76: 'dig1transmittercontrol', 78: 'processauxchanneltransaction',
    80: 'getvoltageinfo',
}.items():
    COMMAND_NAMES[index] = name

def parse_atom(rom):
    def unpack(fmt, offset):
        if offset < 0 or offset + struct.calcsize(fmt) > len(rom):
            raise ValueError(f'ROM bounds at {offset:#x}')
        return struct.unpack_from(fmt, rom, offset)

    def table(offset):
        size, major, minor = unpack('<HBB', offset)
        if size < 4 or offset + size > len(rom):
            raise ValueError(f'Table bounds at {offset:#x}')
        return {'offset': offset, 'bytes': size, 'revision': [major, minor],
                'sha256': hashlib.sha256(rom[offset:offset+size]).hexdigest()}

    header_offset, = unpack('<H', 0x48)
    header = table(header_offset)
    if header['revision'] != [2, 2] or header['bytes'] != 40 or unpack('4s', header_offset+4)[0] != b'ATOM':
        raise ValueError('Unsupported ATOM ROM header')
    master_offset, = unpack('<H', header_offset+32)
    master = table(master_offset)
    if master['revision'] != [2, 1] or master['bytes'] != 4+2*len(NAMES):
        raise ValueError('Unsupported ATOM master data table')
    tables = {}
    for i, name in enumerate(NAMES):
        offset, = unpack('<H', master_offset+4+2*i)
        tables[name] = table(offset) if offset else None
    info = tables['firmwareinfo']
    if info and info['revision'] == [3, 1]:
        if info['bytes'] != 72: raise ValueError('Unexpected firmware-info v3.1 size')
        values = unpack('<IIIIII', info['offset']+4)
        info['fields'] = dict(zip(('firmware_revision', 'bootup_sclk_in10khz',
            'bootup_mclk_in10khz', 'firmware_capability', 'main_call_parser_entry',
            'bios_scratch_reg_startaddr_dword'), values))
    info = tables['integratedsysteminfo']
    if info and info['revision'] == [1, 11]:
        if info['bytes'] != 1024: raise ValueError('Unexpected integrated-system-info v1.11 size')
        values = unpack('<IIII', info['offset']+4)
        info['fields'] = dict(zip(('vbios_misc', 'gpucapinfo', 'system_config', 'cpucapinfo'), values))
        memory_type, channels = unpack('<BB', info['offset']+42)
        info['fields'].update(memorytype=memory_type, umachannelnumber=channels)
    info = tables['displayobjectinfo']
    if info and info['revision'] == [1, 4]:
        if info['bytes'] < 8: raise ValueError('Truncated display-object header')
        devices, count, _ = unpack('<HBB', info['offset']+4)
        if 8+count*16 > info['bytes']: raise ValueError('Display paths exceed table bounds')
        info['supporteddevices'] = devices
        keys = ('display_objid', 'disp_recordoffset', 'encoderobjid', 'extencoderobjid',
                'encoder_recordoffset', 'extencoder_recordoffset', 'device_tag', 'priority_id', 'reserved')
        info['paths'] = [dict(zip(keys, unpack('<7HBB', info['offset']+8+i*16))) for i in range(count)]
    command_offset, = unpack('<H', header_offset+30)
    command_master = None
    commands = {}
    if command_offset:
        command_master = table(command_offset)
        if command_master['revision'] != [2, 1] or command_master['bytes'] != 4+2*len(COMMAND_NAMES):
            raise ValueError('Unsupported ATOM master command table')
        for i, name in enumerate(COMMAND_NAMES):
            offset, = unpack('<H', command_offset+4+2*i)
            info = table(offset) if offset else None
            if info and info['bytes'] < 6:
                raise ValueError('Truncated ATOM command header')
            commands[name] = info
    return {'header': header, 'master_data': master, 'tables': tables,
            'master_commands': command_master, 'commands': commands}

def main():
    result = {'layout_source': SOURCE, 'selected_board_gpu': None,
              'interpretation': 'ROM data only; runtime platform fixups and GPU behavior are not verified', 'roms': {}}
    for name, expected in ROMS.items():
        rom = (ROOT/'images'/name).read_bytes()
        digest = hashlib.sha256(rom).hexdigest()
        if digest != expected: raise ValueError(f'Unpinned ROM: {name}')
        result['roms'][name] = {'sha256': digest, **parse_atom(rom)}
    output = ROOT/'logs/stock-atom-inventory.json'
    output.parent.mkdir(exist_ok=True)
    output.write_text(json.dumps(result, indent=2)+'\n')
    print(output)

if __name__ == '__main__': main()

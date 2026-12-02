"""Static ATOM command control flow, never a hardware execution trace.

Encodings: ChromiumOS kernel f1167629f209 amdgpu/atom.c and atom.h.
Both conditional edges are included. Register operands are encoded indexes,
not resolved MMIO addresses (reg_block and I/O mode are runtime state).
Unsupported opcodes reject the analysis instead of guessing their length.
"""
import hashlib
import argparse
import json
import struct
from inspect_atom_rom import ROOT, ROMS, COMMAND_NAMES, parse_atom

KINDS = ('REG', 'PS', 'WS', 'FB', 'ID', 'IMM', 'PLL', 'MC')
DESTINATIONS = (0, 1, 2, 3, 6, 7)
GROUPS = {1: 'move', 7: 'and', 13: 'or', 19: 'shift_left',
          25: 'shift_right', 31: 'mul', 37: 'div', 43: 'add', 49: 'sub',
          60: 'compare', 74: 'test', 84: 'clear', 92: 'mask',
          103: 'xor', 109: 'shl', 115: 'shr'}

def decode(data):
    if len(data) < 6 or struct.unpack_from('<H', data)[0] != len(data):
        raise ValueError('Invalid command extent')
    pending, nodes, occupied = [6], {}, {}
    while pending:
        start = pending.pop()
        if start in nodes:
            continue
        if start < 6 or start >= len(data) or start in occupied:
            raise ValueError(f'Invalid instruction target {start:#x}')
        pos = start

        def take(size):
            nonlocal pos
            if pos+size > len(data):
                raise ValueError(f'Truncated instruction at {start:#x}')
            value = int.from_bytes(data[pos:pos+size], 'little')
            pos += size
            return value

        def operand(kind, alignment=0):
            size = (4 if alignment == 0 else 2 if alignment < 4 else 1) if kind == 5 else 2 if kind in (0, 4) else 1
            return {'kind': KINDS[kind], 'value' if kind == 5 else 'index': take(size)}

        op = take(1)
        node = {'offset': start, 'opcode': op}
        group = next((base for base in GROUPS if base <= op < base+6), None)
        if group is not None:
            name = GROUPS[group]
            attr = take(1)
            node.update(operation=name, attributes=attr,
                        destination=operand(DESTINATIONS[op-group]))
            if name == 'mask':
                node['mask'] = operand(5, (attr >> 3) & 7)['value']
            if name in ('shift_left', 'shift_right'):
                node['shift'] = take(1)
            elif name != 'clear':
                node['source'] = operand(attr & 7, (attr >> 3) & 7)
                node['source']['alignment'] = (attr >> 3) & 7
        elif 123 <= op <= 126:
            attr = take(1)
            node.update(operation='mul32' if op < 125 else 'div32', attributes=attr,
                        destination=operand(1 if op & 1 else 2))
            node['source'] = operand(attr & 7, (attr >> 3) & 7)
            node['source']['alignment'] = (attr >> 3) & 7
        elif op in (55, 56, 57, 58):
            node.update(operation={55: 'setport_ati', 56: 'setport_pci',
                                   57: 'setport_sysio', 58: 'setregblock'}[op],
                        value=take(2 if op in (55, 58) else 1))
        elif op == 59:
            # atom_op_setfbbase: attribute byte, then atom_get_src. This is
            # an unresolved operand, not a framebuffer address or memory access.
            attr = take(1)
            node.update(operation='setfbbase', attributes=attr,
                        source=operand(attr & 7, (attr >> 3) & 7))
            node['source']['alignment'] = (attr >> 3) & 7
        elif op == 66:
            attr = take(1)
            node.update(operation='switch', attributes=attr,
                        source=operand(attr & 7, (attr >> 3) & 7), cases=[])
            node['source']['alignment'] = (attr >> 3) & 7
            while data[pos:pos+2] != b'\x5a\x5a':
                if take(1) != 0x63:
                    raise ValueError(f'Invalid switch case at {start:#x}')
                value = operand(5, (attr >> 3) & 7)['value']
                node['cases'].append({'value': value, 'target': take(2)})
            take(2)
        elif 67 <= op <= 73:
            node.update(operation='jump', condition=op-67, target=take(2))
        elif op == 82:
            node.update(operation='calltable', table_index=take(1))
        elif op == 102:
            node.update(operation='setdatablock', table_index=take(1))
        elif op in (80, 81):
            node.update(operation='delay_ms' if op == 80 else 'delay_us', count=take(1))
        elif op in (90, 91):
            node['operation'] = 'nop' if op == 90 else 'return'
        else:
            raise ValueError(f'Unsupported opcode {op:#x} at {start:#x}')
        for byte in range(start, pos):
            if byte in occupied:
                raise ValueError(f'Overlapping instructions at {start:#x}')
            occupied[byte] = start
        successors = [] if op == 91 else [pos]
        if 67 <= op <= 73:
            successors = [node['target']] if op == 67 else [pos, node['target']]
        elif op == 66:
            successors.extend(case['target'] for case in node['cases'])
        node.update(bytes=pos-start, successors=successors)
        nodes[start] = node
        pending.extend(successors)
    return [nodes[offset] for offset in sorted(nodes)]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--command', choices=('setdceclock', 'setpixelclock', 'asic_init'), default='setdceclock')
    root_command = parser.parse_args().command
    result = {'interpretation': 'Static potential control flow; no hardware execution or resolved MMIO addresses',
              'root_command': root_command, 'roms': {}}
    for name, expected in ROMS.items():
        rom = (ROOT/'images'/name).read_bytes()
        if hashlib.sha256(rom).hexdigest() != expected:
            raise ValueError(f'Unpinned ROM: {name}')
        inventory = parse_atom(rom)
        pending, commands = [root_command], {}
        while pending:
            command = pending.pop()
            if command in commands:
                continue
            table = inventory['commands'][command]
            if table is None:
                commands[command] = None
                continue
            nodes = decode(rom[table['offset']:table['offset']+table['bytes']])
            calls = sorted({n['table_index'] for n in nodes if n['operation'] == 'calltable'})
            if any(i >= len(COMMAND_NAMES) for i in calls):
                raise ValueError('Call outside command master')
            names = [COMMAND_NAMES[i] for i in calls]
            commands[command] = {'table': table, 'instructions': nodes, 'calls': names}
            pending.extend(names)
        result['roms'][name] = {'rom_sha256': expected, 'commands': commands}
    output = ROOT/'logs'/({'setpixelclock': 'stock-atom-pixel-clock-control-flow.json',
                          'setdceclock': 'stock-atom-clock-control-flow.json',
                          'asic_init': 'stock-atom-asic-init-control-flow.json'}[root_command])
    output.parent.mkdir(exist_ok=True)
    output.write_text(json.dumps(result, indent=2)+'\n')
    print(output)

if __name__ == '__main__': main()

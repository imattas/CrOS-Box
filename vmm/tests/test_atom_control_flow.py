import pathlib
import struct
import sys
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'tools'))
from inspect_atom_control_flow import decode
from inspect_atom_rom import ROOT, ROMS, parse_atom
import hashlib

def command(code):
    return struct.pack('<HBBBB', 6+len(code), 2, 1, 0, 0)+bytes(code)

class AtomControlFlow(unittest.TestCase):
    def test_branches_returns_and_embedded_data(self):
        # Conditional jump to second return; garbage after returns is not code.
        result = decode(command([68, 10, 0, 91, 91, 255]))
        self.assertEqual([n['offset'] for n in result], [6, 9, 10])

    def test_operands_and_call(self):
        result = decode(command([1, 5, 0x40, 1, 0x78, 0x56, 0x34, 0x12, 82, 19, 91]))
        self.assertEqual(result[0]['destination'], {'kind': 'REG', 'index': 0x140})
        self.assertEqual(result[0]['source'], {'kind': 'IMM', 'value': 0x12345678, 'alignment': 0})
        self.assertEqual(result[1]['table_index'], 19)

    def test_invalid_control_flow(self):
        for code in ([0], [1, 5], [67, 0, 0], [67, 255, 255],
                     [68, 7, 0, 91], [90]):
            with self.subTest(code=code), self.assertRaises(ValueError):
                decode(command(code))

    def test_loop_and_mask_width(self):
        result = decode(command([92, 0x0d, 0x18, 1, 0xf8, 0xff, 1, 1,
                                 68, 6, 0, 91]))
        self.assertEqual(result[0]['mask'], 0xfff8)
        self.assertEqual(result[0]['source']['value'], 0x101)
        self.assertEqual(result[1]['successors'], [17, 6])

    def test_wide_arithmetic_operands(self):
        for op, name, kind in ((123, 'mul32', 'PS'), (124, 'mul32', 'WS'),
                               (125, 'div32', 'PS'), (126, 'div32', 'WS')):
            with self.subTest(op=op):
                nodes = decode(command([op, 5, 0, 100, 0, 0, 0, 91]))
                self.assertEqual(nodes[0]['operation'], name)
                self.assertEqual(nodes[0]['destination'], {'kind': kind, 'index': 0})
                self.assertEqual(nodes[0]['source']['value'], 100)
                with self.assertRaises(ValueError): decode(command([op, 5, 0, 100]))

    def test_switch_targets_and_malformed_cases(self):
        nodes = decode(command([66, 0x21, 0, 0x63, 1, 16, 0, 0x5a, 0x5a, 91, 91]))
        self.assertEqual(nodes[0]['cases'], [{'value': 1, 'target': 16}])
        self.assertEqual(nodes[0]['successors'], [15, 16])
        for code in ([66, 0x21, 0, 0x62], [66, 0x21, 0, 0x63, 1],
                     [66, 0x21, 0, 0x63, 1, 10, 0, 0x5a, 0x5a, 91]):
            with self.subTest(code=code), self.assertRaises(ValueError): decode(command(code))

    def test_original_clock_and_helper(self):
        decoded = []
        for name, digest in ROMS.items():
            rom = (ROOT/'images'/name).read_bytes()
            self.assertEqual(hashlib.sha256(rom).hexdigest(), digest)
            tables = parse_atom(rom)['commands']
            commands = []
            for key, count in (('setdceclock', 116), ('cmd_function19', 15)):
                t = tables[key]
                nodes = decode(rom[t['offset']:t['offset']+t['bytes']])
                self.assertEqual(len(nodes), count)
                commands.append(nodes)
            self.assertEqual([n['table_index'] for n in commands[0]
                              if n['operation'] == 'calltable'], [19, 19])
            self.assertEqual(sum(n['operation'] == 'return' for n in commands[0]), 4)
            decoded.append(commands)
        self.assertEqual(decoded[0], decoded[1])

    def test_original_pixel_clock_dependencies(self):
        decoded = []
        for name, digest in ROMS.items():
            rom = (ROOT/'images'/name).read_bytes()
            self.assertEqual(hashlib.sha256(rom).hexdigest(), digest)
            tables = parse_atom(rom)['commands']
            commands = {}
            for key, count, calls in (('setpixelclock', 304, {35, 46}),
                    ('enablecrtc', 17, {20}), ('cmd_function20', 20, set())):
                t = tables[key]
                nodes = decode(rom[t['offset']:t['offset']+t['bytes']])
                self.assertEqual(len(nodes), count)
                self.assertEqual({n['table_index'] for n in nodes
                                  if n['operation'] == 'calltable'}, calls)
                commands[key] = nodes
            self.assertEqual(sum(n['operation'] == 'switch'
                                 for n in commands['cmd_function20']), 1)
            decoded.append(commands)
        for key in ('setpixelclock', 'enablecrtc'):
            self.assertEqual(decoded[0][key], decoded[1][key])
        offsets = [next(n for n in r['cmd_function20'] if n['offset'] == 50)
                   ['source']['value'] for r in decoded]
        self.assertEqual(offsets, [32, 30])

if __name__ == '__main__': unittest.main()

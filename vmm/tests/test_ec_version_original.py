"""Characterize original Eve GET_VERSION with synthetic NPCX/RAM fixtures.

Original executable bytes remain read-only and unmodified. Altered mapped-flash
metadata is a negative-test fixture, never a guest image or firmware update.
This is not an EC boot, signature-verification or native-device integration test.
"""
import hashlib
import json
import struct
import unittest
import zipfile

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_PROT_READ, UC_PROT_EXEC
from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC
from test_ec_dispatch_original import ROOT, BASE, ARGS, STOP, MEMBER, SECTIONS, inspect

FLASH = 0x64000000
FWCTRL = 0x4000C007
RESPONSE = ARGS + 0x200
DATA_OFFSET = 0x140


class Version(unittest.TestCase):
    def test_original_version_contract(self):
        package = ROOT / 'downloads/eve-firmwareupdate'
        inspect(package)
        with zipfile.ZipFile(package) as archive:
            raw = archive.read(MEMBER)
        records = []
        for section, lock in zip(SECTIONS, (0x1009c3c4, 0x100a0d30)):
            code = raw[section['offset']:section['offset'] + 0x38000]
            entries = struct.iter_unpack('<III', code[section['table'] - BASE:section['end'] - BASE])
            handler, _, versions = next(entry for entry in entries if entry[1] == 2)
            self.assertEqual(versions, 1)

            def literal(pc):
                instruction = struct.unpack_from('<H', code, pc - BASE)[0]
                self.assertEqual(instruction & 0xf800, 0x4800)
                address = ((pc + 4) & ~3) + (instruction & 255) * 4
                return struct.unpack_from('<I', code, address - BASE)[0]

            current, tasks = literal(lock + 2), literal(lock + 4)
            active = 0 if section['name'] == 'RO' else 1
            inactive = 1 - active
            offsets = [0x40 + DATA_OFFSET, 0x40000 + DATA_OFFSET]
            for case in ('baseline', 'cookie1', 'cookie2', 'inactive_version',
                         'active_flash_version', 'unterminated_version'):
                for fill in (0, 0x5a, 0xff):
                    flash = bytearray(raw)
                    inactive_data = offsets[inactive]
                    if case == 'cookie1':
                        flash[inactive_data] ^= 1
                    elif case == 'cookie2':
                        flash[inactive_data + 44] ^= 1
                    elif case == 'inactive_version':
                        flash[inactive_data + 4:inactive_data + 36] = b'fixture\0' + bytes(24)
                    elif case == 'active_flash_version':
                        start = offsets[active] + 4
                        flash[start:start + 32] = b'not-resident\0' + bytes(19)
                    elif case == 'unterminated_version':
                        flash[inactive_data + 4:inactive_data + 36] = b'X' * 32
                    u = Uc(UC_ARCH_ARM, UC_MODE_THUMB)
                    u.mem_map(BASE, 0x38000)
                    u.mem_write(BASE, code)
                    u.mem_protect(BASE, 0x38000, UC_PROT_READ | UC_PROT_EXEC)
                    u.mem_map(FLASH, len(raw))
                    u.mem_write(FLASH, bytes(flash))
                    u.mem_protect(FLASH, len(raw), UC_PROT_READ)
                    u.mem_map(0x4000C000, 0x1000)
                    # Exercise upper bits too: only RO_REGION (bit zero)
                    # selects the image, not the byte's overall truth value.
                    fwctrl = (fill & 0xfe) | (1 if active == 0 else 0)
                    u.mem_write(FWCTRL, bytes([fwctrl]))
                    u.mem_map(ARGS, 0x100000)
                    # Uncontended original flash mutex: a valid synthetic task.
                    u.mem_write(current, struct.pack('<I', tasks + 24))
                    u.mem_write(ARGS + 4, struct.pack('<HB', 2, 0))
                    u.mem_write(ARGS + 16, struct.pack('<I', RESPONSE))
                    u.mem_write(ARGS + 20, struct.pack('<H', 248))
                    u.mem_write(RESPONSE, bytes([fill]) * 248)
                    u.reg_write(UC_ARM_REG_R0, ARGS)
                    u.reg_write(UC_ARM_REG_SP, ARGS + 0xf000)
                    u.reg_write(UC_ARM_REG_LR, STOP | 1)
                    u.emu_start(handler, STOP, count=10000)
                    self.assertEqual(u.reg_read(UC_ARM_REG_PC), STOP)
                    self.assertEqual(u.reg_read(UC_ARM_REG_R0), 0)
                    self.assertEqual(struct.unpack('<H', u.mem_read(ARGS + 22, 2))[0], 100)
                    expected = bytearray([fill] * 248)
                    for index in range(2):
                        if index == active:
                            version = code[DATA_OFFSET + 4:DATA_OFFSET + 36]
                        elif case in ('cookie1', 'cookie2'):
                            version = b''
                        else:
                            version = bytes(flash[inactive_data + 4:inactive_data + 36])
                        text = version.split(b'\0', 1)[0][:31] + b'\0'
                        expected[index * 32:index * 32 + len(text)] = text
                    struct.pack_into('<I', expected, 96, active + 1)
                    actual = bytes(u.mem_read(RESPONSE, 248))
                    self.assertEqual(actual, bytes(expected), (section['name'], case, fill))
                    self.assertEqual(bytes(u.mem_read(BASE, len(code))), code)
                    self.assertEqual(bytes(u.mem_read(FLASH, len(raw))), bytes(flash))
                    self.assertEqual(bytes(u.mem_read(FWCTRL, 1)), bytes([fwctrl]))
                    records.append(dict(section=section['name'], case=case, fill=fill,
                                        fwctrl=fwctrl, handler=handler, response=actual[:100].hex()))
        (ROOT / 'logs/eve-ec-version-original.json').write_text(json.dumps(dict(
            scope=__doc__, ec_sha256=hashlib.sha256(raw).hexdigest(),
            comparisons=len(records), records=records), indent=2) + '\n')


if __name__ == '__main__':
    unittest.main()

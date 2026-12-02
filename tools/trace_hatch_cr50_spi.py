"""Execute pinned original Cr50 routines in an isolated instruction harness.

Requires unicorn 2.1.4 in the analysis environment. This is not a VMM backend,
physical device trace, complete firmware boot, or TPM implementation. No guest
bytes are patched. Logging and sleep accounting callees are intercepted; SPP
registers are a fixed test fixture, not a validated peripheral emulator.
"""
import hashlib
import json
from pathlib import Path
import struct

import unicorn
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_HOOK_CODE, UC_HOOK_MEM_WRITE
from unicorn.arm_const import (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2,
                              UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC)

ROOT = Path(__file__).resolve().parents[1]
PAYLOAD = ROOT / 'downloads/hatch-cr50.bin.prod'
SHA256 = '5eba08822d3afcfa8920a61ec4d5d06dddcc1f1637e8781ed96d8755f358d5ec'
FLASH = 0x40000
STOP = 0x2f000
SPP = 0x40510000
FIFO = 0x40511000
TXBUF = 0x18ff5
# Identified from the original call sites and corresponding public source.
# None of these hooks supplies a TPM register value or edits the TX buffer.
HOOKS = {0x641a4: 'diagnostic logging', 0x609c6: 'sleep deadline accounting',
         0x4ec3c: 'enable sleep mask', 0x4ed44: 'disable sleep mask'}


def run():
    raw = PAYLOAD.read_bytes()
    if len(raw) != 524288 or hashlib.sha256(raw).hexdigest() != SHA256:
        raise ValueError('Unexpected production payload; refuse address-based execution')
    # Check the diagnostic string reference and SPI TX-buffer literal.
    assert struct.unpack_from('<I', raw, 0x2df0c)[0] == 0x7c004
    assert raw[0x3c004:0x3c004 + 16] == b'tpm_register_get'
    assert struct.unpack_from('<I', raw, 0x21ad8)[0] == TXBUF
    uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB)
    uc.mem_map(FLASH, len(raw))
    uc.mem_write(FLASH, raw)
    uc.mem_map(0x10000, 0x20000)
    uc.mem_map(SPP, 0x2000)
    hooks_seen = []
    returned = False
    in_register_write = False
    register_write_stores = []

    def hook(machine, address, size, context):
        nonlocal returned, in_register_write
        if address == 0x6f22c:
            in_register_write = machine.reg_read(UC_ARM_REG_R0) == 8
        elif address == 0x6f2a2:
            in_register_write = False  # default-path tail call to logging
        if address == STOP:
            returned = True
            machine.emu_stop()
        elif address in HOOKS:
            hooks_seen.append(HOOKS[address])
            machine.reg_write(UC_ARM_REG_PC, machine.reg_read(UC_ARM_REG_LR))

    uc.hook_add(UC_HOOK_CODE, hook)

    def memory_write(machine, access, address, size, value, context):
        if in_register_write:
            register_write_stores.append((address, size))
            if not 0x2d000 <= address <= 0x2e000 - size:
                raise AssertionError('Register write touched non-stack memory')

    uc.hook_add(UC_HOOK_MEM_WRITE, memory_write)

    def call(address, args=()):
        nonlocal returned
        returned = False
        for reg, value in zip((UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2), args):
            uc.reg_write(reg, value)
        uc.reg_write(UC_ARM_REG_SP, 0x2e000)
        uc.reg_write(UC_ARM_REG_LR, STOP | 1)
        uc.emu_start(address | 1, 0, count=100000)
        if not returned:
            raise RuntimeError('Original routine did not return within instruction bound')

    # Distinct initial bytes make a forced zero return or stale-data result visible.
    uc.mem_write(TXBUF, b'\x99\xa1\xb2\xc3\xd4')
    uc.mem_write(0x147c4, b'\x80')  # explicit fixture: valid, unowned ACCESS
    call(0x618f0)  # original init_new_cycle
    assert bytes(uc.mem_read(TXBUF, 5)) == b'\x99\xa1\xb2\xc3\xd4'
    samples = []
    writes = []

    def read(address, length, expected):
        uc.mem_write(SPP + 0x30, struct.pack('<I', 0))  # TX read cursor
        uc.mem_write(SPP + 0x34, struct.pack('<I', 0))  # TX write cursor
        uc.mem_write(FIFO, b'\xcc' * 16)
        header = bytes([0x80 | (length - 1), 0xd4, address >> 8, address & 255])
        uc.mem_write(0x1f000, header)
        call(0x61920, (0x1f000, 4, 0))  # original receive handler
        published = bytes(uc.mem_read(FIFO, length + 1))
        cursor = struct.unpack('<I', uc.mem_read(SPP + 0x34, 4))[0]
        assert cursor == length + 1
        assert published == b'\x01' + expected, (hex(address), published.hex())
        snapshot = bytes(uc.mem_read(TXBUF, 5))
        call(0x61920, (0x1f000, 0, 1))  # CS release, original cycle reset
        assert bytes(uc.mem_read(TXBUF, 5)) == snapshot
        samples.append({'register': hex(address), 'length': length,
                        'fifo_bytes': published.hex(), 'write_cursor': cursor,
                        'tx_buffer_after_release': snapshot.hex()})

    read(0x08, 4, bytes.fromhex('a1b2c3d4'))
    read(0xf00, 4, bytes.fromhex('e01a2800'))
    read(0x08, 4, bytes.fromhex('e01a2800'))
    read(0x00, 1, bytes.fromhex('80'))
    read(0x08, 4, bytes.fromhex('801a2800'))

    def write_interrupt_enable(payload):
        # The original SPI handler collects the header separately, and takes
        # the final N received bytes as payload on CS release. Include one
        # explicit poll-clock byte before the actual write data.
        before_tpm = bytes(uc.mem_read(0x10000, 0x8000))
        before_tx = bytes(uc.mem_read(TXBUF, 65))
        store_count = len(register_write_stores)
        header = bytes([len(payload) - 1, 0xd4, 0, 8])
        uc.mem_write(0x1f000, header)
        call(0x61920, (0x1f000, 4, 0))
        uc.mem_write(0x1f000, b'\x00' + payload)
        call(0x61920, (0x1f000, len(payload) + 1, 1))
        assert bytes(uc.mem_read(0x10000, 0x8000)) == before_tpm
        assert bytes(uc.mem_read(TXBUF, 65)) == before_tx
        assert not in_register_write and len(register_write_stores) > store_count
        writes.append({'register': '0x8', 'payload': payload.hex(),
                       'ram_0x10000_0x17fff_unchanged': True,
                       'tx_buffer_65_bytes_unchanged': True,
                       'register_write_stack_stores': len(register_write_stores) - store_count,
                       'register_write_nonstack_stores': 0})
        read(0x08, 4, bytes.fromhex('801a2800'))

    for payload in (bytes(4), bytes.fromhex('0f000000'), bytes.fromhex('ffffffff')):
        write_interrupt_enable(payload)
    read(0x14, 4, bytes.fromhex('15060030'))
    read(0xf04, 1, bytes.fromhex('00'))
    # Probe-time STS read with locality unowned, using explicit initial state.
    uc.mem_write(0x147c8, bytes.fromhex('803f0004'))
    read(0x18, 4, bytes.fromhex('803f0004'))
    fifo_samples = []
    for length in (62, 63, 64):
        # Independent ready-state fixtures; no command engine is invoked.
        uc.mem_write(0x147b8, struct.pack('<III', 1, 0, 0))
        payload = bytes.fromhex('8001000008000000017a') + bytes(range(length - 10))
        header = bytes([length - 1, 0xd4, 0, 0x24])
        uc.mem_write(0x1f000, header)
        call(0x61920, (0x1f000, 4, 0))
        uc.mem_write(0x1f000, b'\x00' + payload)
        call(0x61920, (0x1f000, length + 1, 1))
        state, read_index, write_index = struct.unpack('<III', uc.mem_read(0x147b8, 12))
        assert state == 2 and read_index == 0 and write_index == length
        assert bytes(uc.mem_read(0x147cc, length)) == payload
        assert struct.unpack('<I', uc.mem_read(0x147c8, 4))[0] & 8
        fifo_samples.append({'length': length, 'state': state, 'write_index': write_index,
                             'payload_sha256': hashlib.sha256(payload).hexdigest(),
                             'expect_more_data': True})
    # Deliberately synthetic identity fixture: tests stream mechanics only.
    version = b'fixture-version\0'
    uc.mem_write(0x14fd8, version + bytes(80 - len(version)))
    uc.mem_write(0x14fd0, struct.pack('<I', 0))
    read(0xf90, 4, b'fixt')
    read(0xf90, 4, b'ure-')
    header = bytes([0, 0xd4, 0x0f, 0x90])
    uc.mem_write(0x1f000, header)
    call(0x61920, (0x1f000, 4, 0))
    uc.mem_write(0x1f000, b'\x00\xa5')  # poll byte and arbitrary reset value
    call(0x61920, (0x1f000, 2, 1))
    assert struct.unpack('<I', uc.mem_read(0x14fd0, 4))[0] == 0
    read(0xf90, 4, b'fixt')
    read(0xf90, 16, b'ure-version\0' + bytes(4))
    assert struct.unpack('<I', uc.mem_read(0x14fd0, 4))[0] == 15
    read(0xf90, 4, bytes(4))
    return {'scope': __doc__, 'payload_sha256': SHA256,
            'unicorn_version': unicorn.__version__, 'flash_base': hex(FLASH),
            'fixture': {'initial_tx_buffer': '99a1b2c3d4',
                        'access_register': '80', 'spp_registers': 'zero except cursors written by original code'},
            'intercepted_calls': {hex(k): v for k, v in HOOKS.items()},
            'observed_hook_names': sorted(set(hooks_seen)), 'samples': samples,
            'write_samples': writes, 'fifo_write_samples': fifo_samples,
            'version_fixture': {'value': 'fixture-version', 'actual_identity': False,
                                'reset_value': 'a5', 'terminal_cursor': 15}}


if __name__ == '__main__':
    print(json.dumps(run(), indent=2))

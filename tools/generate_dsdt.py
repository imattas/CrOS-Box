"""Encode the small constant AML namespace used by CrOS-Box.

Only Name, Device, Scope, Method, Return, integer/string and Package opcodes are
needed. This avoids a runtime dependency on an ASL compiler. The definitions below
document the namespace; the actual stock kernel interprets the AML in tests.
"""
from pathlib import Path
import struct
import argparse

def length(payload):
    for width in range(1, 5):
        total = payload + width
        if total < (64 if width == 1 else 1 << (4 + 8 * (width - 1))):
            if width == 1:
                return bytes([total])
            return bytes([((width - 1) << 6) | (total & 15)]) + (total >> 4).to_bytes(width - 1, 'little')
    raise ValueError('AML package too large')

def block(op, body):
    return op + length(len(body)) + body

def integer(n):
    if n in (0, 1):
        return bytes([n])
    if n <= 255:
        return b'\x0a' + bytes([n])
    return b'\x0c' + struct.pack('<I', n)

def string(s):
    return b'\x0d' + s.encode('ascii') + b'\0'

def package(*items):
    return block(b'\x12', bytes([len(items)]) + b''.join(items))

def name(n, value):
    return b'\x08' + n.encode('ascii') + value

def method(n, value):
    return block(b'\x14', n.encode('ascii') + b'\x00\xa4' + value)

def device(n, body):
    return block(b'\x5b\x82', n.encode('ascii') + body)

chrome = name('_HID', string('GOOG0016')) + name('_UID', integer(0))
chrome += name('_STA', integer(15))
# Legacy vboot shared-data ABI, development loader only. No key verification,
# TPM versions, or completed firmware selection are asserted.
shared = bytearray(1096)
struct.pack_into('<IIQQQI', shared, 0, 0x44536256, 3, 1096, 1096, 1096, 0x00000010)
shared[146] = 0xff
values = {
    'FRID': package(string('Google_Gumboz.CrOSBox-development')),
    'FWID': package(string('CrOS-Box-development')),
    'HWID': package(string('GUMBOZ CROS-BOX DEVELOPMENT')),
    'CHSW': package(integer(0x220)),
    'BINF': package(integer(256), integer(256), integer(0), integer(2), integer(256)),
    'GPIO': package(),
    'VDAT': package(block(b'\x11', integer(len(shared)) + shared)),
    # Zork Kconfig VBOOT_VBNV_OFFSET=0x2a; coreboot vbnv_layout.h=16.
    # /dev/nvram byte zero maps to CMOS byte 14: physical bytes 56..71.
    'VBNV': package(integer(0x2a), integer(16)),
}
for key, value in values.items():
    chrome += method(key, value)
chrome += method('MLST', package(*(string(key) for key in values)))
pci = name('_HID', string('PNP0A03')) + name('_UID', integer(0)) + name('_BBN', integer(0))
# ACPI producer windows: bus 0..255, I/O 0..65535, MMIO above guest RAM
# up to (but excluding) the architectural IOAPIC/APIC region.
resources = b'\x88\x0d\x00' + struct.pack('<BBB5H', 2, 12, 0, 0, 0, 255, 0, 256)
resources += b'\x87\x17\x00' + struct.pack('<BBB5I', 1, 12, 3, 0, 0, 65535, 0, 65536)
resources += b'\x87\x17\x00' + struct.pack('<BBB5I', 0, 12, 1, 0, 0x20000000, 0xfebfffff, 0, 0xdec00000)
resources += b'\x79\x00'
pci += name('_CRS', block(b'\x11', integer(len(resources)) + resources))
pci += name('_PRT', package(package(integer(0x1ffff), integer(0), integer(0), integer(6)),
                            package(integer(0x2ffff), integer(0), integer(0), integer(13)),
                            package(integer(0x3ffff), integer(0), integer(0), integer(10)),
                            # The virtual e1000 occupies 00:04.0 and is wired to
                            # the same synthetic PIC input published by its PCI
                            # interrupt-line register.
                            package(integer(0x4ffff), integer(0), integer(0), integer(10)),
                            # Optional VirtIO-net probe at 00:05.0 uses the
                            # free synthetic PIC input 5 (IRQ11 is I2C edge/high).
                            package(integer(0x5ffff), integer(0), integer(0), integer(5))))
# Keep direct-GSI _PRT entries aligned with the active virtual PCI wiring.
assert package(integer(0x5ffff), integer(0), integer(0), integer(5)) in pci
# Virtual 00:03.x INTA is hardwired to PIC input 10 (Windows VirtIO probe).
# This describes CrOS-Box wiring, not a physical Chromebook's routing table.
# Gumboz/Dalboz: Picasso I2C3, AMDI0010 UID3, fedc5000/4KiB, IRQ11 edge/high.
# The experimental PCI NVMe devices use separate PIC lines 6/13 (PIRQ A/B).
i2c = name('_HID', string('AMDI0010')) + name('_UID', integer(3)) + name('_STA', integer(15))
ires = b'\x89\x06\x00' + struct.pack('<BBI', 3, 1, 11)
ires += b'\x86\x09\x00' + struct.pack('<BII', 1, 0xfedc5000, 0x1000) + b'\x79\x00'
i2c += name('_CRS', block(b'\x11', integer(len(ires)) + ires))
# Coreboot e6103af7ae DesignWare equations: 150MHz, rise98ns/fall17ns,
# hold300ns. Our synchronous model selects FS_SPKLEN=0, not a measured chip value.
i2c += name('SSCN', package(integer(687), integer(791), integer(45)))
i2c += name('FMCN', package(integer(125), integer(227), integer(45)))
# Pinned coreboot drivers/i2c/tpm/chip.c and acpi/device.c descriptors.
# I2cSerialBus revision1: controller-initiated, 7-bit, 400kHz.
serial_body = struct.pack('<BBBBHBHIH', 1, 0, 1, 2, 0, 1, 6, 400000, 0x50) + b'\\_SB.I2C3\0'
tres = b'\x8e' + struct.pack('<H', len(serial_body)) + serial_body
tres_polling = tres + b'\x79\0'
# GpioInt: consumer, edge-low, exclusive, default pull, pin3.
gpio_source = b'\\_SB.GPIO\0'
gpio_body = struct.pack('<BBHHBHHHBHHH', 1, 0, 1, 3, 0, 0, 0, 23, 0, 25, 25+len(gpio_source), 0)
gpio_body += struct.pack('<H', 3) + gpio_source
tres += b'\x8c' + struct.pack('<H', len(gpio_body)) + gpio_body + b'\x79\0'
tpm = name('_HID', string('GOOG0005')) + name('_UID', integer(0)) + name('_STA', integer(15))
i2c_polling = i2c + device('TPMI', tpm + name('_CRS', block(b'\x11', integer(len(tres_polling)) + tres_polling)))
tpm += name('_CRS', block(b'\x11', integer(len(tres)) + tres))
i2c += device('TPMI', tpm)
gpio = name('_HID', string('AMD0030')) + name('_UID', integer(0)) + name('_STA', integer(15))
# Picasso GPIO resource: IRQ7 level/low, 1KiB at fed81500.
gres = b'\x89\x06\x00' + struct.pack('<BBI', 5, 1, 7)
gres += b'\x86\x09\x00' + struct.pack('<BII', 1, 0xfed81500, 0x400) + b'\x79\x00'
gpio += name('_CRS', block(b'\x11', integer(len(gres)) + gres))
frid_slot = b'CROS_BOX_ATTACHED_ROM_FRID'.ljust(64, b'\0')
virtual_chrome = name('_HID', string('GOOG0016')) + name('_UID', integer(0)) + name('_STA', integer(15))
virtual_chrome += name('FRBF', block(b'\x11', integer(64) + frid_slot))
for key, value in values.items():
    if key == 'FRID':
        # Same ToString + returned package contract as coreboot chromeos.asl.
        body = name('DIR1', string('')) + b'\x9cFRBF' + integer(63) + b'DIR1'
        body += name('DIRF', package(b'DIR1')) + b'\xa4DIRF'
        virtual_chrome += block(b'\x14', b'FRID\x08' + body)
    elif key == 'HWID':
        virtual_chrome += method(key, package(string('CROS-BOX VIRTIO DEVELOPMENT')))
    else:
        virtual_chrome += method(key, value)
virtual_chrome += method('MLST', package(*(string(key) for key in values)))
identity_chrome = name('_HID', string('GOOG0016')) + name('_UID', integer(0)) + name('_STA', integer(15))
identity_chrome += name('FRBF', block(b'\x11', integer(64) + frid_slot))
for key, value in values.items():
    if key == 'FRID':
        body = name('DIR1', string('')) + b'\x9cFRBF' + integer(63) + b'DIR1'
        body += name('DIRF', package(b'DIR1')) + b'\xa4DIRF'
        identity_chrome += block(b'\x14', b'FRID\x08' + body)
    elif key == 'HWID':
        identity_chrome += method(key, package(string('CROS-BOX VIRTUAL DEVELOPMENT')))
    else:
        identity_chrome += method(key, value)
identity_chrome += method('MLST', package(*(string(key) for key in values)))
old_window = struct.pack('<BBB5I', 0, 12, 1, 0, 0x20000000, 0xfebfffff, 0, 0xdec00000)
new_window = struct.pack('<BBB5I', 0, 12, 1, 0, 0x80000000, 0xfebfffff, 0, 0x7ec00000)
cml_window = struct.pack('<BBB5I', 0, 12, 1, 0, 0x40000000, 0xfebfffff, 0, 0xbec00000)
assert pci.count(old_window) == 1
virtual_pci = pci.replace(old_window, new_window)  # 2 GiB RAM, same AML lengths
cml_pci = pci.replace(old_window, cml_window)  # 1 GiB CML RAM, no host-window overlap

def dsdt(bus, virtual=False, cml=False, identity=False):
    pci_namespace = virtual_pci if virtual else (cml_pci if cml else pci)
    if identity:
        # Nautilus identity only: the 2 GiB guest RAM geometry needs this PCI
        # window, but the Poppy EC/I2C/TPM wiring is not inferred here.
        aml = block(b'\x10', b'\\_SB_' + device('PCI0', virtual_pci) + device('CROS', identity_chrome))
    else:
        aml = block(b'\x10', b'\\_SB_' + device('PCI0', pci_namespace) + device('CROS', virtual_chrome if virtual else chrome) + device('I2C3', bus) + device('GPIO', gpio))
    header = bytearray(struct.pack('<4sIBB6s8sI4sI', b'DSDT', 36+len(aml), 2, 0,
                                   b'CROSBX', b'CROSBOX ', 1, b'CBVM', 1))
    header[9] = (-sum(header + aml)) & 255
    return bytes(header) + aml

target = Path(__file__).resolve().parents[1] / 'include/dsdt.h'
text = '/* Generated by tools/generate_dsdt.py. */\n'
for symbol, data in (('cros_box_dsdt', dsdt(i2c)), ('cros_box_dsdt_polling', dsdt(i2c_polling)),
                     ('cros_box_dsdt_cml', dsdt(i2c, cml=True)), ('cros_box_dsdt_cml_polling', dsdt(i2c_polling, cml=True)),
                     ('cros_box_dsdt_virtual', dsdt(i2c, True)), ('cros_box_dsdt_virtual_polling', dsdt(i2c_polling, True)),
                     ('cros_box_dsdt_identity', dsdt(i2c, identity=True))):
    text += ('static const unsigned char ' + symbol + '[] = {\n'
             + '\n'.join('    ' + ','.join(f'0x{x:02x}' for x in data[i:i+16]) + ','
                         for i in range(0, len(data), 16)) + '\n};\n')
    if 'virtual' in symbol or 'identity' in symbol:
        assert data.count(frid_slot) == 1
        text += '#define ' + symbol.upper() + '_FRID_OFFSET ' + str(data.index(frid_slot)) + '\n'
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--check', action='store_true', help='Fail if the checked-in header is stale')
args = parser.parse_args()
if args.check:
    if not target.exists() or target.read_text() != text:
        parser.exit(1, 'Stale DSDT header; run python tools/generate_dsdt.py\n')
else:
    target.write_text(text, newline='\n')

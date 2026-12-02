"""Read-only descriptor evidence for the pinned original Link AP image."""
import hashlib
import json
import struct
import sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
AP_SHA256 = '3867f2efe74abf5b252885955cc8f62e877085bc07d65f7545e4872cf3c05c90'
def inspect(path):
    data = Path(path).read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    if len(data) != 0x800000 or digest != AP_SHA256:
        raise ValueError('Expected the pinned unmodified 8 MiB Link AP image')
    signature, flmap0 = struct.unpack_from('<II', data, 0x10)
    if signature != 0x0ff0a55a:
        raise ValueError('Missing descriptor signature at 0x10')
    component_base = (flmap0 & 0xff) << 4
    if component_base < 0x20 or component_base + 12 > 0x1000:
        raise ValueError('Component section outside descriptor bounds')
    flcomp = struct.unpack_from('<I', data, component_base)[0]
    selector = (flcomp >> 24) & 7
    return {'scope':'Static original-image data, not observed guest SPI execution',
            'ap_sha256':digest,'signature_offset':'0x10',
            'flmap0':f'0x{flmap0:08x}','component_base':f'0x{component_base:x}',
            'flcomp':f'0x{flcomp:08x}', 'write_erase_selector':selector,
            'write_erase_mhz':{0:20,1:33,4:50}.get(selector),
            'expected_fdoc':'0x00001000','expected_fdod':f'0x{flcomp:08x}',
            'limits':['Requires descriptor-mode controller initialization from this image',
                      'No physical clock timing or SPI transaction is demonstrated']}
if __name__ == '__main__':
    if len(sys.argv) > 2:
        raise SystemExit('usage: inspect_link_spi_descriptor.py [original-ap-image]')
    print(json.dumps(inspect(sys.argv[1] if len(sys.argv)==2 else ROOT/'images/link-stock-ap.bin'),indent=2))

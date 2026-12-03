import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from inventory_online_graphics import extract_kernel_config_only


def make_vboot_kernel(config_offset=4096, body_bytes=24576):
    keyblock = bytearray(112)
    keyblock[:8] = b"CHROMEOS"
    struct.pack_into("<I", keyblock, 16, 112)
    preamble = bytearray(112)
    struct.pack_into("<I", preamble, 0, 112)
    struct.pack_into("<II", preamble, 32, 2, 1)
    load_address = 0x100000
    boot_address = load_address + 8192 + config_offset
    struct.pack_into("<QQ", preamble, 48, load_address, boot_address)
    struct.pack_into("<I", preamble, 88, body_bytes)
    # This Linux header pointer is deliberately invalid. The config pointer is
    # independently in range and can still be read from the vboot preamble.
    struct.pack_into("<Q", preamble, 96, load_address + body_bytes + 1)
    body = bytearray(body_bytes)
    body[config_offset:config_offset + 13] = b"CONFIG_DRM=y\0"
    return bytes(keyblock + preamble + body)


class KernelConfigFallbackTests(unittest.TestCase):
    def test_reads_preamble_addressed_config_when_linux_header_is_invalid(self):
        data = make_vboot_kernel()
        self.assertEqual(extract_kernel_config_only(data), "CONFIG_DRM=y")

    def test_rejects_out_of_body_config_address(self):
        data = make_vboot_kernel(config_offset=24576)
        with self.assertRaisesRegex(ValueError, "configuration outside kernel body"):
            extract_kernel_config_only(data)


if __name__ == "__main__":
    unittest.main()

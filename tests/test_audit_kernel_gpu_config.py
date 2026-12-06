import lzma
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import audit_kernel_gpu_config as audit  # noqa: E402


class KernelPayloadExtraction(unittest.TestCase):
    def test_extracts_xz_elf_with_exact_payload_length(self):
        elf = b"\x7fELF" + b"kernel-data"
        compressed = lzma.compress(elf)
        self.assertEqual(audit.extract_kernel_elf_payload(compressed), (elf, b""))

    def test_accepts_only_matching_four_byte_uncompressed_length_trailer(self):
        elf = b"\x7fELF" + b"kernel-data"
        compressed = lzma.compress(elf)
        trailer = len(elf).to_bytes(4, "little")
        self.assertEqual(audit.extract_kernel_elf_payload(compressed + trailer), (elf, trailer))

    def test_rejects_truncated_xz_payload(self):
        compressed = lzma.compress(b"\x7fELFkernel-data")
        with self.assertRaisesRegex(ValueError, "incomplete XZ"):
            audit.extract_kernel_elf_payload(compressed[:-8])

    def test_rejects_unexplained_payload_trailer(self):
        elf = b"\x7fELF" + b"kernel-data"
        compressed = lzma.compress(elf)
        with self.assertRaisesRegex(ValueError, "unexpected bytes after XZ"):
            audit.extract_kernel_elf_payload(compressed + b"\x00\x00\x00\x00")

    def test_rejects_non_elf_decompressed_payload(self):
        compressed = lzma.compress(b"not-elf")
        with self.assertRaisesRegex(ValueError, "not an ELF image"):
            audit.extract_kernel_elf_payload(compressed)

    def test_kernel_request_strings_alone_do_not_prove_firmware_is_available(self):
        result = audit.firmware_inventory(
            ["amdgpu/picasso_ce.bin"], [], [],
        )
        self.assertEqual(result["request_paths_found_in_root"], [])
        self.assertEqual(result["request_paths_configured_as_extra_firmware"], [])
        self.assertEqual(result["request_paths_unaccounted_for"], ["amdgpu/picasso_ce.bin"])

    def test_matches_build_config_firmware_list(self):
        result = audit.firmware_inventory(
            ["amdgpu/picasso_ce.bin", "amdgpu/raven2_ce.bin"], [],
            ["amdgpu/picasso_ce.bin", "amdgpu/raven2_ce.bin"],
        )
        self.assertEqual(result["request_paths_configured_as_extra_firmware"],
                         ["amdgpu/picasso_ce.bin", "amdgpu/raven2_ce.bin"])
        self.assertEqual(result["request_paths_unaccounted_for"], [])

    def test_matches_root_files_by_exact_firmware_path(self):
        result = audit.firmware_inventory(
            ["amdgpu/picasso_ce.bin"], ["/lib/firmware/amdgpu/picasso_ce.bin"], [],
        )
        self.assertEqual(result["request_paths_found_in_root"], ["amdgpu/picasso_ce.bin"])
        self.assertEqual(result["request_paths_unaccounted_for"], [])

    def test_parses_quoted_space_separated_extra_firmware_config(self):
        lines = ['CONFIG_EXTRA_FIRMWARE="amdgpu/a.bin amdgpu/b.bin"']
        self.assertEqual(audit.config_extra_firmware(lines),
                         ["amdgpu/a.bin", "amdgpu/b.bin"])


if __name__ == "__main__":
    unittest.main()

"""Tests for cloning ChromeOS partitions into an isolated larger disk."""

import hashlib
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import uuid
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from inspect_installed import gpt  # noqa: E402
from prepare_writable_diagnostic_target import prepare  # noqa: E402

SECTOR = 512
KERNEL_TYPE = "fe3a2a5d-4f32-41a7-b725-accc3285a309"
ROOT_TYPE = "3cb8e202-3b7e-47dd-8a3c-7ff2a13cfcec"
STATE_TYPE = "700bda43-7a34-4507-b179-eeb93d7a7ca3"


def make_disk(path, *, sectors=512, corrupt_backup=False):
    disk = bytearray(sectors * SECTOR)
    # Retain recognizable boot-code bytes while publishing a protective MBR.
    disk[:440] = b"B" * 440
    disk[446:462] = bytes((0, 0, 2, 0, 0xee, 0xff, 0xff, 0xff))
    struct.pack_into("<II", disk, 454, 1, min(sectors - 1, 0xffffffff))
    disk[510:512] = b"\x55\xaa"

    definitions = [
        ("KERN-A", KERNEL_TYPE, 40, 47, 101),
        ("ROOT-A", ROOT_TYPE, 48, 79, 102),
        ("KERN-B", KERNEL_TYPE, 80, 87, 103),
        ("ROOT-B", ROOT_TYPE, 88, 95, 104),
        ("STATE", STATE_TYPE, 96, 127, 105),
    ]
    entry_count, entry_size = 128, 128
    entries = bytearray(entry_count * entry_size)
    for index, (name, kind, first, last, part_id) in enumerate(definitions):
        offset = index * entry_size
        entries[offset:offset + 16] = uuid.UUID(kind).bytes_le
        entries[offset + 16:offset + 32] = uuid.UUID(int=part_id).bytes_le
        struct.pack_into("<QQQ", entries, offset + 32, first, last, 0)
        encoded = name.encode("utf-16le")
        entries[offset + 56:offset + 56 + len(encoded)] = encoded
    table_crc = zlib.crc32(entries)
    backup_lba = sectors - 1
    backup_entries_lba = backup_lba - len(entries) // SECTOR
    for current, other, table_lba in (
        (1, backup_lba, 2),
        (backup_lba, 1, backup_entries_lba),
    ):
        header = bytearray(SECTOR)
        header[:8] = b"EFI PART"
        struct.pack_into("<IIII", header, 8, 0x10000, 92, 0, 0)
        struct.pack_into("<QQQQ", header, 24, current,
                         backup_lba - 1 if corrupt_backup and current == 1 else other,
                         34, backup_entries_lba - 1)
        header[56:72] = uuid.UUID(int=200).bytes_le
        struct.pack_into("<QIII", header, 72, table_lba, entry_count,
                         entry_size, table_crc)
        struct.pack_into("<I", header, 16, zlib.crc32(header[:92]))
        disk[current * SECTOR:(current + 1) * SECTOR] = header
        disk[table_lba * SECTOR:table_lba * SECTOR + len(entries)] = entries
    for index, (_, _, first, last, _) in enumerate(definitions):
        start = first * SECTOR
        size = (last - first + 1) * SECTOR
        disk[start:start + size] = bytes((index + 1,)) * size
    path.write_bytes(disk)


class PrepareWritableDiagnosticTarget(unittest.TestCase):
    def test_expands_only_state_and_preserves_original_payloads_guids_and_source(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / "recovery.bin"
            target = root / "diagnostic.img"
            make_disk(source)
            original_hash = hashlib.sha256(source.read_bytes()).hexdigest()
            with source.open("rb") as stream:
                source_parts = {p["name"]: p for p in gpt(stream, source.stat().st_size, 1)}

            result = prepare(source, target, target_size=1024 * SECTOR,
                             resize_state=False)

            self.assertEqual(hashlib.sha256(source.read_bytes()).hexdigest(), original_hash)
            with target.open("rb") as stream:
                self.assertEqual(target.stat().st_size, 1024 * SECTOR)
                target_parts = {p["name"]: p for p in gpt(stream, target.stat().st_size, 1)}
                self.assertEqual(list(target_parts.values()),
                                 gpt(stream, target.stat().st_size, 1023))
                for name in ("KERN-A", "ROOT-A", "KERN-B", "ROOT-B"):
                    self.assertEqual(target_parts[name]["guid"], source_parts[name]["guid"])
                    first = source_parts[name]["start"] * SECTOR
                    size = source_parts[name]["sectors"] * SECTOR
                    stream.seek(first)
                    self.assertEqual(stream.read(size), bytes((
                        ("KERN-A", "ROOT-A", "KERN-B", "ROOT-B").index(name) + 1,
                    )) * size)
                state = target_parts["STATE"]
                self.assertEqual(state["guid"], source_parts["STATE"]["guid"])
                self.assertEqual(state["start"], source_parts["STATE"]["start"])
                self.assertEqual(state["sectors"], 1023 - 32 - 1 - state["start"] + 1)
                stream.seek(0)
                mbr = stream.read(SECTOR)
                self.assertEqual(mbr[:440], b"B" * 440)
                self.assertEqual(struct.unpack_from("<I", mbr, 458)[0], 1023)
                self.assertTrue(result["manifest"]["state_filesystem_resized"] is False)

    def test_refuses_existing_target_without_overwriting_it(self):
        with tempfile.TemporaryDirectory() as temp:
            source, target = Path(temp) / "source.bin", Path(temp) / "target.img"
            make_disk(source)
            target.write_bytes(b"preserve")
            with self.assertRaisesRegex(ValueError, "already exists"):
                prepare(source, target, target_size=1024 * SECTOR, resize_state=False)
            self.assertEqual(target.read_bytes(), b"preserve")

    def test_refuses_source_alias(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "source.bin"
            make_disk(source)
            with self.assertRaisesRegex(ValueError, "differ"):
                prepare(source, source, target_size=1024 * SECTOR,
                        resize_state=False)

    def test_refuses_target_that_cannot_fit_state_and_backup_gpt(self):
        with tempfile.TemporaryDirectory() as temp:
            source, target = Path(temp) / "source.bin", Path(temp) / "target.img"
            make_disk(source)
            with self.assertRaisesRegex(ValueError, "larger than source"):
                prepare(source, target, target_size=512 * SECTOR,
                        resize_state=False)
            self.assertFalse(target.exists())

    def test_refuses_corrupt_source_backup_header_without_creating_target(self):
        with tempfile.TemporaryDirectory() as temp:
            source, target = Path(temp) / "source.bin", Path(temp) / "target.img"
            make_disk(source, corrupt_backup=True)
            with self.assertRaises(ValueError):
                prepare(source, target, target_size=1024 * SECTOR,
                        resize_state=False)
            self.assertFalse(target.exists())


if __name__ == "__main__":
    unittest.main()

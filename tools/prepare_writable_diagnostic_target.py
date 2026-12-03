"""Clone an original ChromeOS disk into a larger, isolated diagnostic target.

Only the copied STATE partition is resized. Google kernel, root, firmware, and
source recovery bytes are preserved. This is not an installer or firmware boot.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import uuid
import zlib

from inspect_installed import gpt, read_at
from select_boot_kernel import validated_partitions

SECTOR = 512
DEFAULT_TARGET_SIZE = 64 * 1024**3
CHUNK = 1024 * 1024
REQUIRED_PARTITIONS = ("KERN-A", "ROOT-A", "KERN-B", "ROOT-B", "STATE")
DISCLAIMER = (
    "Writable diagnostic clone only; not an installer, firmware-managed boot, "
    "Verified Boot implementation, or production-mode security claim."
)


def _sha256_file(path):
    digest = hashlib.sha256()
    with Path(path).open("rb") as stream:
        for block in iter(lambda: stream.read(CHUNK), b""):
            digest.update(block)
    return digest.hexdigest()


def _partition_hash(stream, part):
    digest = hashlib.sha256()
    stream.seek(part["start"] * SECTOR)
    remaining = part["sectors"] * SECTOR
    while remaining:
        block = stream.read(min(CHUNK, remaining))
        if not block:
            raise ValueError(f"Truncated {part['name']} partition")
        digest.update(block)
        remaining -= len(block)
    return digest.hexdigest()


def _unique(parts, name):
    found = [part for part in parts if part["name"] == name]
    if len(found) != 1:
        raise ValueError(f"Expected exactly one {name} partition")
    return found[0]


def _copy_range(source, output, start, length):
    source.seek(start)
    output.seek(start)
    remaining = length
    while remaining:
        block = source.read(min(CHUNK, remaining))
        if not block:
            raise ValueError("Truncated source while copying disk data")
        if output.write(block) != len(block):
            raise OSError("Short diagnostic image write")
        remaining -= len(block)


def _create_sparse(path, size):
    if os.name == "nt":
        subprocess.run(["fsutil.exe", "sparse", "setflag", str(path)],
                       check=True, capture_output=True, text=True)
    with path.open("r+b") as stream:
        stream.truncate(size)


def _updated_gpt(source, source_size, target_size, parts):
    if target_size % SECTOR or target_size <= source_size:
        raise ValueError("Target size must be sector aligned and larger than source")
    target_sectors = target_size // SECTOR
    last_lba = target_sectors - 1
    primary = bytearray(read_at(source, SECTOR, SECTOR))
    if primary[:8] != b"EFI PART":
        raise ValueError("Missing primary GPT header")
    header_size = int.from_bytes(primary[12:16], "little")
    entry_lba, entry_count, entry_size, _ = struct.unpack_from("<QIII", primary, 72)
    if not 92 <= header_size <= SECTOR or entry_size < 128 or entry_size % 128:
        raise ValueError("Unsupported GPT header or entry geometry")
    entry_bytes = entry_count * entry_size
    if entry_count == 0 or entry_bytes > 16 * 1024 * 1024:
        raise ValueError("Invalid GPT entry table size")
    table_sectors = (entry_bytes + SECTOR - 1) // SECTOR
    backup_table_lba = last_lba - table_sectors
    last_usable = backup_table_lba - 1
    if last_usable <= max(part["start"] for part in parts):
        raise ValueError("Target is too small for the expanded STATE partition")

    state = _unique(parts, "STATE")
    if any(part["name"] != "STATE" and
           part["start"] + part["sectors"] - 1 >= state["start"]
           for part in parts):
        raise ValueError("STATE must be the last ChromeOS partition")
    if last_usable <= state["start"] + state["sectors"] - 1:
        raise ValueError("Target is too small to expand STATE")

    table = bytearray(read_at(source, entry_lba * SECTOR, entry_bytes))
    state_index = state["index"] - 1
    offset = state_index * entry_size
    if table[offset:offset + 16] == bytes(16):
        raise ValueError("STATE GPT entry is empty")
    if str(uuid.UUID(bytes_le=bytes(table[offset:offset + 16]))) != state["type_guid"]:
        raise ValueError("STATE GPT type changed while reading source")
    state_guid = str(uuid.UUID(bytes_le=bytes(table[offset + 16:offset + 32])))
    if state_guid != state["guid"]:
        raise ValueError("STATE GPT GUID changed while reading source")
    old_first = int.from_bytes(table[offset + 32:offset + 40], "little")
    if old_first != state["start"]:
        raise ValueError("STATE GPT start LBA changed while reading source")
    table[offset + 40:offset + 48] = last_usable.to_bytes(8, "little")

    backup = bytearray(read_at(source, source_size - SECTOR, SECTOR))
    original_last = source_size // SECTOR - 1
    if (int.from_bytes(primary[24:32], "little") != 1 or
            int.from_bytes(primary[32:40], "little") != original_last or
            int.from_bytes(backup[24:32], "little") != original_last or
            int.from_bytes(backup[32:40], "little") != 1):
        raise ValueError("Source GPT headers do not point to the source disk edges")
    source_backup_lba = int.from_bytes(backup[72:80], "little")
    source_table = read_at(source, source_backup_lba * SECTOR, entry_bytes)
    if source_table != read_at(source, entry_lba * SECTOR, entry_bytes):
        raise ValueError("Source primary and backup GPT entry arrays differ")

    table_crc = zlib.crc32(table)
    struct.pack_into("<QQ", primary, 24, 1, last_lba)
    struct.pack_into("<QQ", primary, 40, 34, last_usable)
    struct.pack_into("<Q", primary, 72, entry_lba)
    struct.pack_into("<I", primary, 88, table_crc)
    struct.pack_into("<I", primary, 16, 0)
    struct.pack_into("<I", primary, 16, zlib.crc32(primary[:header_size]))

    backup[:]=primary
    struct.pack_into("<QQ", backup, 24, last_lba, 1)
    struct.pack_into("<Q", backup, 72, backup_table_lba)
    struct.pack_into("<I", backup, 16, 0)
    struct.pack_into("<I", backup, 16, zlib.crc32(backup[:header_size]))
    return {
        "primary_header": bytes(primary),
        "backup_header": bytes(backup),
        "entry_table": bytes(table),
        "primary_entries_lba": entry_lba,
        "backup_entries_lba": backup_table_lba,
        "table_sectors": table_sectors,
        "target_last_lba": last_lba,
        "last_usable_lba": last_usable,
        "state_new_sectors": last_usable - state["start"] + 1,
    }


def _resize_ext4_state(image_path, state_start, state_sectors):
    """Grow the cloned ext4 STATE using WSL2 e2fsprogs on a bounded loop device."""
    wsl = "wsl.exe"
    common = [wsl, "-d", "Ubuntu", "-u", "root", "--"]
    path_result = subprocess.run(common + ["wslpath", "-a", image_path.as_posix()],
                                 check=True, capture_output=True, text=True)
    linux_path = path_result.stdout.strip()
    if not linux_path.startswith("/"):
        raise RuntimeError("WSL did not translate the temporary image path")
    attached = subprocess.run(
        common + ["losetup", "--find", "--show", "--offset",
                  str(state_start * SECTOR), "--sizelimit",
                  str(state_sectors * SECTOR), linux_path],
        check=True, capture_output=True, text=True,
    )
    loop = attached.stdout.strip()
    if not loop.startswith("/dev/loop"):
        raise RuntimeError("WSL did not return a bounded loop device")
    try:
        check = subprocess.run(common + ["e2fsck", "-f", "-y", loop],
                               capture_output=True, text=True)
        if check.returncode not in (0, 1):
            raise RuntimeError(f"e2fsck could not repair copied STATE: {check.stderr}")
        subprocess.run(common + ["resize2fs", loop], check=True,
                       capture_output=True, text=True)
        verify = subprocess.run(common + ["e2fsck", "-f", "-n", loop],
                                capture_output=True, text=True)
        if verify.returncode != 0:
            raise RuntimeError("Expanded STATE failed read-only e2fsck verification")
    finally:
        subprocess.run(common + ["losetup", "-d", loop], check=True,
                       capture_output=True, text=True)


def prepare(source_path, target_path, target_size=DEFAULT_TARGET_SIZE,
            resize_state=True):
    source = Path(source_path).resolve(strict=True)
    target = Path(target_path).resolve()
    if source == target or (target.exists() and target.samefile(source)):
        raise ValueError("Source and target paths must differ")
    if target.exists():
        raise ValueError("Target image already exists; refusing to overwrite it")
    manifest_path = Path(str(target) + ".diagnostic-state.json")
    if manifest_path.exists():
        raise ValueError("Target manifest exists without a managed image")
    if target_size <= 0 or target_size % SECTOR:
        raise ValueError("Target size must be a positive multiple of 512 bytes")
    target.parent.mkdir(parents=True, exist_ok=True)

    source_hash = _sha256_file(source)
    temporary = None
    temporary_manifest = None
    target_created = False
    try:
        with source.open("rb") as input_stream:
            source_size = os.fstat(input_stream.fileno()).st_size
            if source_size % SECTOR:
                raise ValueError("Source image size is not sector aligned")
            parts = validated_partitions(input_stream, source_size)
            by_name = {part["name"]: part for part in parts}
            if any(name not in by_name for name in REQUIRED_PARTITIONS):
                raise ValueError("Source image is missing required ChromeOS partitions")
            for name in REQUIRED_PARTITIONS:
                _unique(parts, name)
            geometry = _updated_gpt(input_stream, source_size, target_size, parts)
            state = by_name["STATE"]
            original_hashes = {
                part["name"]: _partition_hash(input_stream, part)
                for part in parts if part["name"] != "STATE"
            }
            input_stream.seek(0)

            with tempfile.NamedTemporaryFile(
                prefix=target.name + ".", suffix=".tmp", dir=target.parent,
                delete=False,
            ) as output:
                temporary = Path(output.name)
            temporary.unlink()
            temporary.touch(exist_ok=False)
            _create_sparse(temporary, target_size)
            with temporary.open("r+b") as output:
                # Preserve the complete protective MBR and every original
                # partition extent. Gaps remain sparse/zero-filled.
                _copy_range(input_stream, output, 0, SECTOR)
                for part in parts:
                    _copy_range(input_stream, output, part["start"] * SECTOR,
                                part["sectors"] * SECTOR)
                output.seek(SECTOR)
                output.write(geometry["primary_header"])
                output.seek(geometry["primary_entries_lba"] * SECTOR)
                output.write(geometry["entry_table"])
                output.seek(geometry["backup_entries_lba"] * SECTOR)
                output.write(geometry["entry_table"])
                output.seek(geometry["target_last_lba"] * SECTOR)
                output.write(geometry["backup_header"])

                # Update the protective MBR's size to cover the expanded disk.
                output.seek(0)
                mbr = bytearray(output.read(SECTOR))
                protective = [i for i in range(4)
                              if mbr[446 + i * 16 + 4] == 0xee]
                if len(protective) != 1 or mbr[510:512] != b"\x55\xaa":
                    raise ValueError("Source image lacks a valid protective MBR")
                mbr_off = 446 + protective[0] * 16
                old_start = int.from_bytes(mbr[mbr_off + 8:mbr_off + 12], "little")
                if old_start != 1:
                    raise ValueError("Protective MBR does not begin at LBA 1")
                mbr[mbr_off + 12:mbr_off + 16] = min(
                    geometry["target_last_lba"], 0xffffffff
                ).to_bytes(4, "little")
                output.seek(0)
                output.write(mbr)
                output.flush()
                os.fsync(output.fileno())

        if resize_state:
            _resize_ext4_state(temporary, state["start"],
                               geometry["state_new_sectors"])
        with temporary.open("rb") as output:
            final_parts = validated_partitions(output, target_size)
            final_by_name = {part["name"]: part for part in final_parts}
            if final_by_name["STATE"]["sectors"] != geometry["state_new_sectors"]:
                raise RuntimeError("Expanded STATE GPT geometry does not match output")
            for name, expected_hash in original_hashes.items():
                actual = _partition_hash(output, final_by_name[name])
                if actual != expected_hash:
                    raise RuntimeError(f"Original {name} bytes changed in diagnostic copy")
            state_sha = _partition_hash(output, final_by_name["STATE"])
            final_partition_hashes = {
                name: _partition_hash(output, final_by_name[name])
                for name in REQUIRED_PARTITIONS
            }

        if _sha256_file(source) != source_hash:
            raise RuntimeError("Source image changed while preparing diagnostic target")
        target_hash = _sha256_file(temporary)
        manifest = {
            "format": "cros-box-writable-diagnostic-target-v1",
            "source_path": str(source),
            "target_path": str(target),
            "source_sha256": source_hash,
            "target_sha256": target_hash,
            "target_size_bytes": target_size,
            "partitions": {
                name: {
                    "guid": final_by_name[name]["guid"],
                    "sectors": final_by_name[name]["sectors"],
                    "sha256": final_partition_hashes[name],
                }
                for name in REQUIRED_PARTITIONS
            },
            "non_state_payloads_preserved": True,
            "state_filesystem_resized": bool(resize_state),
            "state_partition_sha256_after_resize": state_sha,
            "disclaimer": DISCLAIMER,
        }
        with tempfile.NamedTemporaryFile(
            mode="w", encoding="utf-8", newline="\n",
            prefix=manifest_path.name + ".", suffix=".tmp",
            dir=manifest_path.parent, delete=False,
        ) as output:
            temporary_manifest = Path(output.name)
            json.dump(manifest, output, indent=2, sort_keys=True)
            output.write("\n")
            output.flush()
            os.fsync(output.fileno())
        os.replace(temporary, target)
        temporary = None
        target_created = True
        os.replace(temporary_manifest, manifest_path)
        temporary_manifest = None
        return {"target_path": str(target), "manifest_path": str(manifest_path),
                "manifest": manifest}
    except Exception:
        if temporary is not None:
            temporary.unlink(missing_ok=True)
        if temporary_manifest is not None:
            temporary_manifest.unlink(missing_ok=True)
        if target_created:
            target.unlink(missing_ok=True)
            manifest_path.unlink(missing_ok=True)
        raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", required=True, type=Path)
    parser.add_argument("--target", required=True, type=Path)
    parser.add_argument("--size-gib", type=int, default=64)
    parser.add_argument("--skip-state-resize", action="store_true",
                        help="Create only a GPT test copy; not suitable for normal init")
    args = parser.parse_args()
    result = prepare(args.source, args.target, args.size_gib * 1024**3,
                     resize_state=not args.skip_state_resize)
    print(json.dumps(result["manifest"], indent=2, sort_keys=True))
    print(f"Manifest: {result['manifest_path']}")


if __name__ == "__main__":
    main()

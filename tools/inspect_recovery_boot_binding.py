"""Read-only audit of a recovery image's signed KERN-A to KERN-B root binding.

This checks the recovery image contract used by ChromiumOS recovery init. It
does not verify the vboot signatures, hash ROOT-A's dm-verity tree, run the
recovery installer, or boot firmware.
"""

from __future__ import annotations

import argparse
import base64
import hashlib
import json
from pathlib import Path
import shlex
import sys

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))

from inspect_installed import extract_kernel, read_at
from select_boot_kernel import KERNEL_TYPE, validated_partitions

ROOT_TYPE = "3cb8e202-3b7e-47dd-8a3c-7ff2a13cfcec"
SECTOR_SIZE = 512
MAX_KERNEL_PARTITION = 64 * 1024 * 1024


def _verity_digest(name: str, data: bytes = b""):
    if name == "blake2b-256":
        return hashlib.blake2b(data, digest_size=32)
    if name in ("sha1", "sha256"):
        return hashlib.new(name, data)
    raise ValueError("unsupported dm-verity hash algorithm")


def _args(config: str) -> dict[str, str]:
    """Parse relevant unique kernel arguments; unrelated flags may repeat."""
    relevant = {"kern_guid", "kern_b_hash", "root", "dm", "cros_part_hash"}
    result: dict[str, str] = {}
    for token in shlex.split(config):
        key, separator, value = token.partition("=")
        if separator and key in relevant:
            if key in result:
                raise ValueError(f"duplicate kernel argument {key}")
            result[key] = value
    return result


def _hash(data: bytes, expected_hex: str) -> tuple[str, str]:
    if len(expected_hex) == 64:
        algorithm = "sha256"
    elif len(expected_hex) == 40:
        algorithm = "sha1"
    else:
        raise ValueError("kern_b_hash has unsupported digest length")
    return algorithm, hashlib.new(algorithm, data).hexdigest()


def _verity_table(value: str) -> dict:
    fields = value.split()
    if len(fields) < 8 or fields[:4] != ["1", "vroot", "none", "ro"]:
        raise ValueError("unsupported ChromeOS dm table prefix")
    if fields[4] != "1,0" or fields[6] != "verity":
        raise ValueError("unsupported ChromeOS dm table target")
    try:
        payload_sectors = int(fields[5], 10)
    except ValueError as exc:
        raise ValueError("invalid dm payload sector count") from exc
    options: dict[str, str] = {}
    for field in fields[7:]:
        key, separator, value = field.partition("=")
        if not separator or key in options:
            raise ValueError("malformed or duplicate dm-verity option")
        options[key] = value
    required = {"payload", "hashtree", "hashstart", "alg", "root_hexdigest", "salt"}
    if set(options) != required:
        raise ValueError("unsupported or incomplete dm-verity option set")
    try:
        hashstart = int(options["hashstart"], 10)
        root_digest = bytes.fromhex(options["root_hexdigest"])
        salt = bytes.fromhex(options["salt"])
    except ValueError as exc:
        raise ValueError("invalid dm-verity numeric or hexadecimal field") from exc
    algorithm = options["alg"]
    if len(root_digest) != _verity_digest(algorithm).digest_size:
        raise ValueError("dm-verity root digest length does not match algorithm")
    if not salt or payload_sectors <= 0 or hashstart < payload_sectors:
        raise ValueError("invalid dm-verity payload/hash-tree bounds")
    reference = "PARTUUID=%U/PARTNROFF=1"
    if options["payload"] != reference or options["hashtree"] != reference:
        raise ValueError("recovery dm-verity table does not use the signed relative ROOT-A reference")
    return {
        "payload_sectors": payload_sectors,
        "hashstart_sector": hashstart,
        "algorithm": algorithm,
        "root_hexdigest": options["root_hexdigest"],
        "salt_hex": options["salt"],
        "payload_reference": options["payload"],
        "hashtree_reference": options["hashtree"],
    }


def audit(image: Path) -> dict:
    image = Path(image).resolve(strict=True)
    with image.open("rb") as stream:
        parts = validated_partitions(stream, image.stat().st_size)
        by_name: dict[str, dict] = {}
        for part in parts:
            if part["name"] in ("KERN-A", "KERN-B", "ROOT-A"):
                if part["name"] in by_name:
                    raise ValueError(f"duplicate required GPT partition {part['name']}")
                by_name[part["name"]] = part
        kern_a = by_name.get("KERN-A")
        kern_b = by_name.get("KERN-B")
        if not kern_a or not kern_b or kern_a["type_guid"] != KERNEL_TYPE or kern_b["type_guid"] != KERNEL_TYPE:
            raise ValueError("expected unique KERN-A and KERN-B kernel partitions")
        if kern_b["sectors"] * SECTOR_SIZE > MAX_KERNEL_PARTITION:
            raise ValueError("KERN-B exceeds the bounded hash/extraction size")
        # Some recovery GPTs reserve a 512 MiB KERN-A slot while storing a
        # signed kernel smaller than 64 MiB. The signed keyblock, preamble,
        # body, and boot config must all fit within the bounded prefix.
        data_a = read_at(stream, kern_a["start"] * SECTOR_SIZE,
                         min(kern_a["sectors"] * SECTOR_SIZE, MAX_KERNEL_PARTITION))
        data_b = read_at(stream, kern_b["start"] * SECTOR_SIZE, kern_b["sectors"] * SECTOR_SIZE)
        _, config_a = extract_kernel(data_a)
        _, config_b = extract_kernel(data_b)

        args_a = _args(config_a)
        args_b = _args(config_b)
        if args_a.get("kern_guid") != "%U":
            raise ValueError("KERN-A lacks the expected signed kern_guid placeholder")
        if args_b.get("root") != "/dev/dm-0":
            raise ValueError("KERN-B does not declare the expected dm-verity root")
        if args_a.get("root") not in ("/dev/dm-0", "PARTUUID=%U/PARTNROFF=1"):
            raise ValueError("unsupported KERN-A root argument")
        if args_b.get("kern_guid") != "%U":
            raise ValueError("KERN-B lacks the expected signed kern_guid placeholder")
        expected_b_hash = args_a.get("kern_b_hash")
        if not expected_b_hash:
            raise ValueError("KERN-A has no signed kern_b_hash")
        hash_algorithm, actual_b_hash = _hash(data_b, expected_b_hash)
        if actual_b_hash != expected_b_hash.lower():
            raise ValueError(f"KERN-B {hash_algorithm} does not match KERN-A kern_b_hash")

        dm_values = [value for key, value in _args(config_b).items() if key == "dm"]
        if len(dm_values) != 1:
            raise ValueError("KERN-B must contain exactly one signed dm table")
        table = _verity_table(dm_values[0])
        root = next((part for part in parts if part["index"] == kern_a["index"] + 1), None)
        if not root or root["name"] != "ROOT-A" or root["type_guid"] != ROOT_TYPE:
            raise ValueError("KERN-A is not immediately followed by the expected ROOT-A partition")
        table["root_partition"] = root
        table["resolved_payload_reference"] = f"PARTUUID={kern_a['guid']}/PARTNROFF=1"
        table["resolved_hashtree_reference"] = table["resolved_payload_reference"]
        table["payload_fits_root"] = table["payload_sectors"] <= root["sectors"]
        table["hashstart_inside_root"] = table["hashstart_sector"] < root["sectors"]
        if not table["payload_fits_root"] or not table["hashstart_inside_root"]:
            raise ValueError("signed recovery dm table exceeds ROOT-A bounds")

        checked_extra_hashes = []
        for entry in filter(None, args_a.get("cros_part_hash", "").split(",")):
            number, separator, encoded = entry.partition(":")
            if not separator or not number.isdecimal():
                raise ValueError("malformed cros_part_hash entry")
            part = next((part for part in parts if part["index"] == int(number)), None)
            if not part:
                raise ValueError("cros_part_hash references a missing GPT partition")
            expected = base64.b64decode(encoded, validate=True).hex()
            actual = hashlib.sha256(read_at(stream, part["start"] * SECTOR_SIZE,
                                            part["sectors"] * SECTOR_SIZE)).hexdigest()
            if actual != expected:
                raise ValueError(f"signed cros_part_hash mismatch for GPT entry {number}")
            checked_extra_hashes.append({"index": int(number), "sha256": actual, "matches": True})

    return {
        "scope": "Read-only recovery KERN-A/KERN-B/ROOT-A binding; not vboot signature or dm-verity tree verification",
        "image": str(image),
        "kern_a": {"index": kern_a["index"], "guid": kern_a["guid"],
                   "extraction_prefix_bytes": len(data_a),
                   "config": config_a},
        "kern_b": {"index": kern_b["index"], "partition_sha256": hashlib.sha256(data_b).hexdigest(),
                   "hash_algorithm": hash_algorithm, "matches_kern_a_hash": True,
                   "config": config_b},
        "recovery_dm_verity": table,
        "signed_extra_partition_hashes": checked_extra_hashes,
        "limitations": [
            "KERN-A signature must be separately verified under the matching AP recovery key",
            "full dm-verity tree extent is not calculated and the root digest is not recomputed",
            "firmware selection, TPM rollback state, recovery installation, and guest boot are not exercised",
        ],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path, help="original recovery .bin image")
    parser.add_argument("--output", type=Path, help="optional JSON report")
    args = parser.parse_args()
    report = audit(args.image)
    rendered = json.dumps(report, indent=2)
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(rendered + "\n", encoding="utf-8")
    print(rendered)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

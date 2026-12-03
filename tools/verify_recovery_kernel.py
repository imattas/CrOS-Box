"""Offline-check a recovery KERN partition with the AP image's GBB recovery key.

This verifies signatures only. It does not validate firmware authenticity,
execute firmware, enforce normal-mode policy, update rollback state, or verify
the dm-verity root filesystem.
"""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))

from output_paths import validate_outputs
from select_boot_kernel import KERNEL_TYPE, validated_partitions

KERNEL_INPUT_LIMIT = 64 * 1024 * 1024


def extract_recovery_key(ap: bytes) -> tuple[bytes, dict]:
    """Find the unique full-flash FMAP and safely extract its GBB recovery key."""
    candidates = []
    start = 0
    while (start := ap.find(b"__FMAP__", start)) >= 0:
        if start + 56 <= len(ap):
            major, minor = ap[start + 8:start + 10]
            base, size = struct.unpack_from("<QI", ap, start + 10)
            name = ap[start + 22:start + 54].split(b"\0", 1)[0]
            modern_flash_map = (
                major == 1 and minor == 1 and size == len(ap)
                and (base == 0 or base + size == 0x100000000)
                and name == b"FLASH"
            )
            legacy_flash_map = (
                major == 1 and minor == 0 and size == len(ap)
                and base == 0 and name == b"FMAP"
            )
            if modern_flash_map or legacy_flash_map:
                candidates.append(start)
        start += 8
    if len(candidates) != 1:
        raise ValueError(f"ambiguous or missing matching full-flash FMAP header; found {len(candidates)}")

    fmap = candidates[0]
    count = struct.unpack_from("<H", ap, fmap + 54)[0]
    table_end = fmap + 56 + count * 42
    if count == 0 or table_end > len(ap):
        raise ValueError("FMAP area table is empty or outside the AP image")
    areas = {}
    for index in range(count):
        offset, size, raw_name, _flags = struct.unpack_from(
            "<II32sH", ap, fmap + 56 + index * 42
        )
        name = raw_name.split(b"\0", 1)[0].decode("ascii", "strict")
        if not name or name in areas:
            raise ValueError("FMAP contains an empty or duplicate area name")
        if size == 0 or offset > len(ap) or size > len(ap) - offset:
            raise ValueError(f"FMAP area {name!r} lies outside the AP image")
        areas[name] = (offset, size)
    if "GBB" not in areas:
        raise ValueError("FMAP has no GBB area")
    gbb_offset, gbb_size = areas["GBB"]
    gbb = ap[gbb_offset:gbb_offset + gbb_size]
    if len(gbb) < 128 or gbb[:4] != b"$GBB":
        raise ValueError("GBB header is missing or truncated")
    major, minor, header_size = struct.unpack_from("<HHI", gbb, 4)
    if major != 1 or minor < 1 or header_size < 128 or header_size > len(gbb):
        raise ValueError("unsupported or invalid GBB header")
    key_offset, key_size = struct.unpack_from("<II", gbb, 40)
    if (key_size < 16 or key_offset < header_size or key_offset > len(gbb)
            or key_size > len(gbb) - key_offset):
        raise ValueError("GBB recovery key has invalid bounds")
    key = gbb[key_offset:key_offset + key_size]
    metadata = {
        "fmap_offset": fmap,
        "fmap_version": f"{ap[fmap + 8]}.{ap[fmap + 9]}",
        "fmap_area_count": count,
        "gbb_offset": gbb_offset,
        "gbb_size": gbb_size,
        "gbb_version": f"{major}.{minor}",
        "recovery_key_offset": key_offset,
        "recovery_key_size": key_size,
        "recovery_key_sha256": hashlib.sha256(key).hexdigest(),
    }
    return key, metadata


def _sha256_partition(stream, start: int, size: int) -> str:
    stream.seek(start)
    digest = hashlib.sha256()
    remaining = size
    while remaining:
        block = stream.read(min(1024 * 1024, remaining))
        if not block:
            raise ValueError("truncated kernel partition")
        digest.update(block)
        remaining -= len(block)
    return digest.hexdigest()


def verify(ap_path: Path, image_path: Path, output: Path | None = None) -> dict:
    ap_path = Path(ap_path).resolve(strict=True)
    image_path = Path(image_path).resolve(strict=True)
    if output is not None:
        output = Path(output).resolve()
        validate_outputs([output], [ap_path, image_path])
    ap = ap_path.read_bytes()
    recovery_key, gbb = extract_recovery_key(ap)
    verifier = ROOT / "build/vboot-chain-verify.exe"
    if not verifier.is_file():
        raise FileNotFoundError("build/vboot-chain-verify.exe missing; run scripts/test-vboot-native.ps1 first")

    with image_path.open("rb") as stream:
        size = image_path.stat().st_size
        parts = validated_partitions(stream, size)
        kernels = [p for p in parts if p["name"] == "KERN-A"]
        if len(kernels) != 1 or kernels[0]["type_guid"] != KERNEL_TYPE:
            raise ValueError("expected exactly one ChromeOS KERN-A partition")
        kernel = kernels[0]
        partition_bytes = kernel["sectors"] * 512
        signed_input_bytes = min(partition_bytes, KERNEL_INPUT_LIMIT)
        stream.seek(kernel["start"] * 512)
        kernel_data = stream.read(signed_input_bytes)
        if len(kernel_data) != signed_input_bytes:
            raise ValueError("truncated KERN-A partition")
        partition_sha = _sha256_partition(stream, kernel["start"] * 512, partition_bytes)

    with tempfile.TemporaryDirectory(prefix="crosbox-recovery-vboot-") as directory:
        key_path = Path(directory) / "gbb-recovery-key.bin"
        kernel_path = Path(directory) / "kern-a.bin"
        key_path.write_bytes(recovery_key)
        kernel_path.write_bytes(kernel_data)
        result = subprocess.run(
            [str(verifier), "--recovery", str(key_path), str(kernel_path)],
            capture_output=True,
            timeout=30,
        )
    verification_log = (result.stdout + result.stderr).decode("utf-8", "replace")
    with image_path.open("rb") as stream:
        image_sha256 = _sha256_partition(stream, 0, image_path.stat().st_size)
    report = {
        "scope": "Offline KERN-A signature check under the supplied AP GBB recovery key only",
        "limitations": [
            "AP firmware authenticity is not established by this host-side tool",
            "firmware execution and normal-mode kernel selection are not performed",
            "rollback policy, TPM state, GPT writes, and dm-verity root mounting are not checked",
        ],
        "ap_image": str(ap_path),
        "ap_sha256": hashlib.sha256(ap).hexdigest(),
        "ap_gbb": gbb,
        "recovery_image": str(image_path),
        "recovery_image_sha256": image_sha256,
        "kernel_partition": kernel,
        "kernel_partition_sha256": partition_sha,
        "kernel_bytes_supplied_to_verifier": signed_input_bytes,
        "signature_verified": result.returncode == 0,
        "verifier_returncode": result.returncode,
        "verifier_log": verification_log,
    }
    if output is not None:
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    if result.returncode != 0:
        raise RuntimeError("KERN-A signature did not verify under the supplied GBB recovery key")
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ap", required=True, type=Path, help="raw AP flash image for the board profile")
    parser.add_argument("--image", required=True, type=Path, help="original ChromeOS recovery image")
    parser.add_argument("--output", type=Path, help="optional JSON report path")
    args = parser.parse_args()
    report = verify(args.ap, args.image, args.output)
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

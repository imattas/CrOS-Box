"""Rank indexed original ChromeOS images for an early VirtIO GPU path.

This is a read-only shortlist tool. It combines the paired image inventories;
it does not inspect a new image, boot a guest, or prove Mesa dependency closure.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys
from typing import Any

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_LOADING = ROOT / "docs" / "all-board-driver-loading-index.json"
DEFAULT_GRAPHICS = ROOT / "docs" / "all-board-graphics-index.json"
VIRTIO_KO = "kernel/drivers/gpu/drm/virtio/virtio-gpu.ko"
VIRTIO_RENDERER = "virtio_gpu_dri.so"

# Reven is identified as ChromeOS Flex in all-board-coverage.md. Keep the
# exclusion explicit and overridable; the inventory itself has no product-type
# field and must not silently classify boards from their names.
KNOWN_FLEX_BOARDS = {"reven": "ChromeOS Flex image; excluded from Chromebook candidates"}


def _key(record: dict[str, Any], hash_name: str) -> tuple[str, str, str]:
    return (
        str(record.get("board", "")),
        str(record.get("platform_version", "")),
        str(record.get(hash_name, "")),
    )


def _driver_path(value: str) -> bool:
    normalized = value.replace("\\", "/").lower()
    if normalized.endswith(".gz"):
        normalized = normalized[:-3]
    return normalized.endswith("/drm/virtio/virtio-gpu.ko") or normalized == VIRTIO_KO


def _driver_status(record: dict[str, Any]) -> dict[str, Any]:
    builtin = [
        path for path in record.get("root_a_builtin_graphics_metadata", [])
        if isinstance(path, str) and _driver_path(path)
    ]
    initramfs = [
        path for path in record.get("initramfs_gpu_module_paths", [])
        if isinstance(path, str) and _driver_path(path)
    ]
    root_modules = [
        path for path in record.get("root_a_module_paths", [])
        if isinstance(path, str) and _driver_path(path)
    ]
    if builtin:
        status = "built-in metadata"
        early = True
    elif initramfs:
        status = "initramfs module"
        early = True
    elif root_modules and record.get("initramfs_status") == "archive found":
        status = "ROOT-A module only"
        early = False
    elif record.get("initramfs_status") == "archive found":
        status = "not found in built-in metadata, initramfs, or ROOT-A modules"
        early = False
    else:
        status = "unknown; initramfs not proven"
        early = None
    return {
        "status": status,
        "early_available": early,
        "builtin_metadata_paths": builtin,
        "initramfs_module_paths": initramfs,
        "root_a_module_paths": root_modules,
        "initramfs_status": record.get("initramfs_status"),
    }


def rank_inventories(
    loading_index: dict[str, Any],
    graphics_index: dict[str, Any],
    flex_exclusions: dict[str, str] | None = None,
) -> dict[str, Any]:
    """Pair two image inventories, rejecting disagreement instead of merging it."""
    exclusions = KNOWN_FLEX_BOARDS if flex_exclusions is None else flex_exclusions
    loading_records = loading_index.get("boards")
    graphics_records = graphics_index.get("boards")
    if not isinstance(loading_records, list) or not isinstance(graphics_records, list):
        raise ValueError("both indexes must contain a boards list")
    if len(loading_records) != len(graphics_records):
        raise ValueError("paired indexes have different record counts")
    if loading_index.get("board_count") != len(loading_records):
        raise ValueError("driver-loading board_count does not match records")
    if graphics_index.get("board_count") != len(graphics_records):
        raise ValueError("graphics board_count does not match records")

    graphics_by_key: dict[tuple[str, str, str], dict[str, Any]] = {}
    for record in graphics_records:
        if not isinstance(record, dict):
            raise ValueError("graphics index contains a non-object record")
        key = _key(record, "recovery_image_sha256")
        if key in graphics_by_key:
            raise ValueError(f"duplicate graphics inventory key: {key}")
        graphics_by_key[key] = record

    entries = []
    seen: set[tuple[str, str, str]] = set()
    for loading in loading_records:
        if not isinstance(loading, dict):
            raise ValueError("driver-loading index contains a non-object record")
        key = _key(loading, "image_sha256")
        if key in seen:
            raise ValueError(f"duplicate driver-loading inventory key: {key}")
        seen.add(key)
        graphics = graphics_by_key.pop(key, None)
        if graphics is None:
            raise ValueError(f"no matching graphics record for {key}")

        driver = _driver_status(loading)
        renderer_files = graphics.get("root_a_renderer_driver_files", [])
        if not isinstance(renderer_files, list) or not all(isinstance(x, str) for x in renderer_files):
            raise ValueError(f"invalid renderer-file list for {key[0]}")
        has_renderer_file = VIRTIO_RENDERER in renderer_files
        early = driver["early_available"]
        excluded_reason = exclusions.get(key[0])

        if excluded_reason:
            classification = "excluded"
        elif early is True and has_renderer_file:
            classification = "early-driver-and-renderer-file"
        elif early is True:
            classification = "early-driver-no-virtio-renderer-file"
        elif has_renderer_file:
            classification = "renderer-file-no-proven-early-driver"
        elif early is None:
            classification = "early-driver-status-unknown"
        else:
            classification = "no-proven-early-virtio-driver-or-renderer-file"

        evidence_score = (4 if early is True else 0) + (2 if has_renderer_file else 0)
        entries.append({
            "board": key[0],
            "platform_version": key[1],
            "image_sha256": key[2],
            "kernel_sha256": loading.get("kernel_sha256"),
            "image_path": loading.get("image_path"),
            "recovery_url": graphics.get("recovery_url"),
            "products": graphics.get("products", []),
            "early_driver": driver,
            "renderer": {
                "virtio_gpu_dri_file_present": has_renderer_file,
                "renderer_driver_files": renderer_files,
                "dependency_closure": "not assessed by these inventories",
                "gpu_generation_compatibility": "not established by filename presence",
            },
            "excluded_reason": excluded_reason,
            "classification": classification,
            "evidence_score": evidence_score,
            "guest_run": "not inferred from package inventory",
        })

    if graphics_by_key:
        raise ValueError(f"graphics index has unmatched records: {sorted(graphics_by_key)[:3]}")

    entries.sort(key=lambda entry: (-entry["evidence_score"], entry["board"], entry["platform_version"]))
    eligible = [entry for entry in entries if not entry["excluded_reason"]]
    early_count = sum(entry["early_driver"]["early_available"] is True for entry in entries)
    root_module_count = sum(entry["early_driver"]["status"] == "ROOT-A module only" for entry in entries)
    renderer_count = sum(entry["renderer"]["virtio_gpu_dri_file_present"] for entry in entries)
    both = [
        entry for entry in entries
        if entry["early_driver"]["early_available"] is True
        and entry["renderer"]["virtio_gpu_dri_file_present"]
    ]
    non_flex_both = [
        entry for entry in eligible
        if entry["early_driver"]["early_available"] is True
        and entry["renderer"]["virtio_gpu_dri_file_present"]
    ]
    initramfs_modules = sum(
        bool(entry["early_driver"]["initramfs_module_paths"]) for entry in entries
    )
    return {
        "scope": "read-only paired-index ranking; no image mutation, guest boot, renderer closure, or hardware identity inferred",
        "input_indexes": {
            "driver_loading_scope": loading_index.get("scope"),
            "graphics_scope": graphics_index.get("scope"),
            "record_count": len(entries),
        },
        "excluded_boards": exclusions,
        "summary": {
            "indexed_images": len(entries),
            "early_virtio_driver_evidence": early_count,
            "initramfs_virtio_gpu_module": initramfs_modules,
            "root_a_virtio_module_only": root_module_count,
            "virtio_gpu_renderer_file": renderer_count,
            "early_driver_plus_renderer_file": len(both),
            "non_excluded_early_driver_plus_renderer_file": len(non_flex_both),
            "complete_renderer_closure_proven": 0,
            "guest_graphical_login_proven": 0,
        },
        "shortlist": [entry for entry in entries if entry["evidence_score"] > 0],
        "records": entries,
    }


def _load(path: Path) -> dict[str, Any]:
    try:
        with path.open("r", encoding="utf-8") as stream:
            value = json.load(stream)
    except (OSError, json.JSONDecodeError) as error:
        raise ValueError(f"cannot read index {path}: {error}") from error
    if not isinstance(value, dict):
        raise ValueError(f"index root must be an object: {path}")
    return value


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--driver-index", type=Path, default=DEFAULT_LOADING)
    parser.add_argument("--graphics-index", type=Path, default=DEFAULT_GRAPHICS)
    parser.add_argument("--output", type=Path, help="write JSON to this file; stdout by default")
    args = parser.parse_args(argv)
    try:
        result = rank_inventories(_load(args.driver_index), _load(args.graphics_index))
    except ValueError as error:
        parser.error(str(error))
    rendered = json.dumps(result, indent=2, sort_keys=True) + "\n"
    if args.output:
        args.output.write_text(rendered, encoding="utf-8")
    else:
        sys.stdout.write(rendered)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

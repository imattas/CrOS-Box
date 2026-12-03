"""Read-only, hash-pinned audit of an original ChromeOS i915 candidate image.

This records recovery-image, kernel, initramfs, ROOT-A module, firmware and
renderer evidence. It does not boot the guest and never writes to the image.
"""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import shlex
import stat
import sys

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))

from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream
from inspect_installed import extract_kernel, gpt
from inventory_online_initramfs import inspect_kernel as inspect_initramfs


def _hash_stream(stream, offset: int, size: int) -> str:
    stream.seek(offset)
    digest = hashlib.sha256()
    remaining = size
    while remaining:
        chunk = stream.read(min(1024 * 1024, remaining))
        if not chunk:
            raise ValueError("truncated image partition")
        digest.update(chunk)
        remaining -= len(chunk)
    return digest.hexdigest()


def _hash_path(path: Path) -> str:
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def _read_file(fs: ExtFS, path: str) -> bytes | None:
    try:
        node = fs.get(path)
    except FileNotFoundError:
        return None
    if node.filetype != stat.S_IFREG:
        return None
    return node.open().read()


def _renderer_files(fs: ExtFS, expected_names: list[str]) -> list[dict]:
    found = []
    for base in ("/usr/lib64/dri", "/usr/lib/dri", "/usr/lib32/dri", "/lib/dri"):
        try:
            directory = fs.get(base)
        except FileNotFoundError:
            continue
        pending = [(base, directory)]
        seen = set()
        while pending:
            parent, node = pending.pop()
            if node.inum in seen:
                continue
            seen.add(node.inum)
            if node.filetype == stat.S_IFDIR:
                for child in node.iterdir():
                    if child.filename not in (".", ".."):
                        pending.append((parent.rstrip("/") + "/" + child.filename, child))
            elif node.filename in expected_names and node.filetype == stat.S_IFREG:
                raw = node.open().read()
                found.append({
                    "path": parent,
                    "bytes": len(raw),
                    "sha256": hashlib.sha256(raw).hexdigest(),
                })
    return sorted(found, key=lambda item: item["path"])


def inspect_candidate(image: Path, board: str,
                      graphics_index: Path | None = None) -> dict:
    """Verify one original image against the repository's metadata index."""
    image = Path(image).resolve(strict=True)
    index_path = graphics_index or ROOT / "docs/all-board-graphics-index.json"
    index = json.loads(index_path.read_text(encoding="utf-8"))
    candidates = [entry for entry in index["boards"] if entry["board"] == board]
    if not candidates:
        raise ValueError(f"unknown graphics-index board: {board}")

    image_sha = _hash_path(image)
    matches = [entry for entry in candidates
               if entry.get("recovery_image_sha256") == image_sha]
    if len(matches) != 1:
        raise ValueError("image SHA-256 does not match board image index")
    expected = matches[0]
    if not expected.get("root_a_renderer_driver_files"):
        raise ValueError("selected image has no indexed ROOT-A DRI renderer")
    if not any("i915" in item.lower()
               for item in expected.get("root_a_builtin_graphics_drivers", [])):
        raise ValueError("selected image has no indexed built-in i915 listing")

    with image.open("rb") as stream:
        size = image.stat().st_size
        primary = gpt(stream, size, 1)
        backup = gpt(stream, size, size // 512 - 1)
        if primary != backup:
            raise ValueError("primary and backup GPT entries disagree")
        by_name: dict[str, dict] = {}
        for part in primary:
            if part["name"] in ("KERN-A", "ROOT-A"):
                if part["name"] in by_name:
                    raise ValueError(f"duplicate {part['name']} partition")
                by_name[part["name"]] = part
        if set(by_name) != {"KERN-A", "ROOT-A"}:
            raise ValueError("image must contain unique KERN-A and ROOT-A partitions")

        partition_evidence = {}
        for name, part in by_name.items():
            digest = _hash_stream(stream, part["start"] * 512, part["sectors"] * 512)
            expected_key = "kern_a_partition_sha256" if name == "KERN-A" else "root_a_partition_sha256"
            if digest != expected.get(expected_key):
                raise ValueError(f"{name} hash differs from graphics index")
            partition_evidence[name] = {
                "start_lba": part["start"],
                "sectors": part["sectors"],
                "sha256": digest,
            }

        kernel_part = by_name["KERN-A"]
        stream.seek(kernel_part["start"] * 512)
        kernel_partition = stream.read(kernel_part["sectors"] * 512)
        kernel, commandline = extract_kernel(kernel_partition)
        kernel_sha = hashlib.sha256(kernel).hexdigest()
        if kernel_sha != expected.get("extracted_kernel_sha256"):
            raise ValueError("extracted KERN-A kernel hash differs from graphics index")
        initramfs = inspect_initramfs(kernel)

        root_part = by_name["ROOT-A"]
        fs = ExtFS(RangeStream(stream, root_part["start"] * 512,
                               root_part["sectors"] * 512))
        release = expected["linux_version"]
        module_prefix = f"/lib/modules/{release}"
        builtin_path = module_prefix + "/modules.builtin"
        builtin_raw = _read_file(fs, builtin_path)
        if builtin_raw is None:
            raise ValueError("ROOT-A lacks modules.builtin for the indexed kernel release")
        builtin_lines = builtin_raw.decode("utf-8", errors="replace").splitlines()
        i915_entries = [line for line in builtin_lines if "/i915/" in line.lower()]
        if not i915_entries:
            raise ValueError("ROOT-A modules.builtin does not list i915")

        # A full .config is often not shipped in a ChromeOS root image. Record
        # its absence explicitly; modules.builtin is separate build metadata.
        config_candidates = [
            f"/boot/config-{release}",
            module_prefix + "/build/.config",
            "/usr/src/linux/.config",
        ]
        packaged_configs = []
        for path in config_candidates:
            raw = _read_file(fs, path)
            if raw is not None:
                packaged_configs.append({
                    "path": path,
                    "bytes": len(raw),
                    "sha256": hashlib.sha256(raw).hexdigest(),
                    "i915_lines": [line for line in raw.decode("utf-8", errors="replace").splitlines()
                                   if line.startswith(("CONFIG_DRM_I915=", "CONFIG_DRM="))],
                })

        modinfo_path = module_prefix + "/modules.builtin.modinfo"
        modinfo_raw = _read_file(fs, modinfo_path) or b""
        firmware_names = sorted({
            item.partition("=")[2]
            for item in modinfo_raw.decode("utf-8", errors="replace").split("\0")
            if item.startswith("i915.firmware=") and "/bxt_" in item
        })
        firmware_evidence = []
        for name in firmware_names:
            path = "/lib/firmware/" + name
            raw = _read_file(fs, path)
            firmware_evidence.append({
                "name": name,
                "root_a_path": path,
                "present": raw is not None,
                "bytes": len(raw) if raw is not None else None,
                "sha256": hashlib.sha256(raw).hexdigest() if raw is not None else None,
            })

        renderer_names = expected["root_a_renderer_driver_files"]
        renderers = _renderer_files(fs, renderer_names)
        if not renderers:
            raise ValueError("indexed DRI renderer was not found in ROOT-A DRI directories")

    board_manifest_exists = any((ROOT / "boards" / name / "board.json").is_file()
                                for name in (board, board + "-santa", board + "_santa"))
    firmware_candidate_evidence = None
    if board == "coral":
        ap = ROOT / "images/recovery-firmware/coral-stable/santa/ap.bin"
        if ap.is_file():
            ap_sha = _hash_path(ap)
            expected_ap_sha = "be7a21f9ad0e788726662abffb79436024f4bb9f0c5c0d1409eb0ce3ed3c6af5"
            if ap_sha != expected_ap_sha:
                raise ValueError("Santa AP hash differs from documented firmware candidate")
            firmware_candidate_evidence = {
                "profile": "santa",
                "path": str(ap.relative_to(ROOT)).replace("\\", "/"),
                "sha256": ap_sha,
                "matches_documented_candidate": True,
                "scope": "separate updater AP candidate; not executed or attached to a guest run",
            }
    commandline_clean = commandline.strip()
    return {
        "scope": "Read-only audit of original recovery image; no guest boot or GPU behavior inferred.",
        "board": board,
        "products_in_board_image_index": expected.get("products", []),
        "firmware_candidate": firmware_candidate_evidence,
        "image": {
            "filename": image.name,
            "sha256": image_sha,
            "bytes": size,
            "platform_version": expected["platform_version"],
            "recovery_url": expected["recovery_url"],
            "matches_index": True,
        },
        "partitions": partition_evidence,
        "kernel": {
            "release": release,
            "sha256": kernel_sha,
            "commandline": commandline_clean,
            "commandline_graphics_tokens": [token for token in shlex.split(commandline_clean)
                                            if token.startswith(("i915.", "drm."))],
            "config": {
                "full_config_status": "packaged" if packaged_configs else "not packaged",
                "embedded_ikconfig_marker_found": kernel.find(b"IKCFG_ST") >= 0,
                "packaged_configs": packaged_configs,
                "modules_builtin_path": builtin_path,
                "modules_builtin_sha256": hashlib.sha256(builtin_raw).hexdigest(),
                "i915_builtin_entries": i915_entries,
            },
        },
        "initramfs": initramfs,
        "root_a": {
            "renderer": renderers,
            "i915_firmware_metadata": firmware_evidence,
        },
        "gpu_pci_identity": {
            "status": "unresolved",
            "vendor_id": None,
            "device_id": None,
            "evidence_blocker": (
                "Coral is a multi-product baseboard image. The selected Santa VBT/AP "
                "does not establish a unique PCI ID, and the recovery image does not "
                "identify the active GPU for a selected physical product. Package "
                "metadata lists driver capabilities, not the active device. The AP is kept as "
                "separate evidence and was not executed or matched to a physical device."
            ),
        },
        "guest_run": {
            "status": "not attempted",
            "reason": (
                "No Coral/Santa device profile exists and the exact GPU PCI identity "
                "and matching chipset/topology contract are unresolved. A guest run "
                "would require inventing identity or reusing another board's profile."
            ),
            "board_manifest_exists": board_manifest_exists,
        },
        "assessment": "candidate packaging verified; guest integration blocked on device identity/profile",
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--board", required=True)
    parser.add_argument("--image", required=True, type=Path)
    parser.add_argument("--graphics-index", type=Path,
                        default=ROOT / "docs/all-board-graphics-index.json")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    result = inspect_candidate(args.image, args.board, args.graphics_index)
    encoded = json.dumps(result, indent=2) + "\n"
    if args.output:
        args.output.write_text(encoded, encoding="utf-8")
    else:
        print(encoded, end="")


if __name__ == "__main__":
    main()

"""Inventory packaged kernel drivers from original recovery ROOT-A images.

This reports only module metadata. It does not prove that a driver initializes
or that the matching hardware is present.
"""

from __future__ import annotations

import argparse
import json
import re
import stat
import sys
from pathlib import Path

from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))
from inspect_installed import gpt

CATEGORIES = {
    "storage": re.compile(r"(?:ahci|ata_piix|libata|nvme|virtio[_-](?:blk|scsi)|sd_mod|mmc|pata|uas|usb[_-]storage)"),
    "network": re.compile(r"(?:e1000|igb|igc|r8169|virtio[_-]net|iwlwifi|ath\d+k|brcmfmac|rtl\w+|mtk|bnxt|tg3|ixgbe)"),
    "security_ec": re.compile(r"(?:tpm|cr50|cros[_-]ec|chrome[_-]ec)"),
    "input": re.compile(r"(?:i8042|atkbd|psmouse|hid|virtio[_-]input|xhci|usb[_-]h)"),
    "graphics": re.compile(r"(?:i915|amdgpu|radeon|virtio[_-]gpu|udl|evdi)"),
    "cpu_platform": re.compile(r"(?:intel[_-]uncore|intel[_-]pstate|amd[_-]pstate|intel[_-]rapl|cpufreq|kvm|acpi|apic)"),
}


def _module_path(line: str) -> str | None:
    path = line.split(":", 1)[0].strip()
    if not path.endswith(".ko"):
        return None
    return path.replace("\\", "/")


def summarize_modules(builtin_lines, dependency_lines):
    result = {
        "evidence_kind": "packaged module metadata only",
        "built_in": {name: [] for name in CATEGORIES},
        "modules": {name: [] for name in CATEGORIES},
    }
    for source, lines in (("built_in", builtin_lines), ("modules", dependency_lines)):
        found = {name: set() for name in CATEGORIES}
        for line in lines:
            path = _module_path(line)
            if path is None:
                continue
            folded = path.lower().replace("-", "_")
            for category, pattern in CATEGORIES.items():
                if pattern.search(folded):
                    found[category].add(path)
        result[source] = {name: sorted(paths) for name, paths in found.items()}
    return result


def _find_module_metadata(fs):
    builtins, dependencies = [], []
    stack, seen = [("", fs.root)], set()
    while stack:
        parent, node = stack.pop()
        if node.filetype == stat.S_IFDIR:
            if node.inum in seen:
                continue
            seen.add(node.inum)
            stack.extend((parent + "/" + item.filename, item)
                         for item in node.iterdir()
                         if item.filename not in (".", ".."))
            continue
        name = parent.lower()
        if name.endswith("/modules.builtin") and node.filetype == stat.S_IFREG:
            builtins.extend(node.open().read().decode("utf-8", "replace").splitlines())
        elif name.endswith("/modules.dep") and node.filetype == stat.S_IFREG:
            dependencies.extend(node.open().read().decode("utf-8", "replace").splitlines())
    return builtins, dependencies


def inventory_image(path: Path, board: str, release: str, image_sha256: str) -> dict:
    path = Path(path).resolve(strict=True)
    with path.open("rb") as stream:
        partitions = gpt(stream, path.stat().st_size, 1)
        roots = [part for part in partitions if part["name"] == "ROOT-A"]
        if len(roots) != 1:
            raise ValueError("expected one ROOT-A partition")
        root = roots[0]
        fs = ExtFS(RangeStream(stream, root["start"] * 512, root["sectors"] * 512))
        builtins, dependencies = _find_module_metadata(fs)
    return {
        "board": board,
        "release": release,
        "image_sha256": image_sha256,
        "modules": summarize_modules(builtins, dependencies),
    }


def summarize_manifest(manifest: dict, root: Path, source_manifest: str) -> dict:
    images, errors = [], []
    for item in manifest.get("completed", []):
        try:
            images.append(inventory_image(
                root / item["raw_image_path"], item["board"], item["platform_version"],
                item["raw_image_sha256"],
            ))
        except Exception as exc:
            errors.append({"board": item.get("board"), "error": str(exc)})
    counts = {}
    for category in CATEGORIES:
        counts[category] = {
            "built_in": sum(bool(row["modules"]["built_in"][category]) for row in images),
            "module_available": sum(bool(row["modules"]["modules"][category]) for row in images),
        }
    return {
        "scope": "Read-only ROOT-A kernel module metadata; not device initialization evidence",
        "source_manifest": source_manifest,
        "image_count": len(images),
        "errors": errors,
        "category_image_counts": counts,
        "images": images,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path, help="all-board recovery download manifest")
    parser.add_argument("--output", type=Path, required=True, help="output inventory JSON")
    args = parser.parse_args()
    manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
    result = summarize_manifest(manifest, Path.cwd(), args.manifest.as_posix())
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in result.items() if key != "images"}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Read-only inventory of board identity config packaged in recovery ROOT-A."""

from __future__ import annotations

import argparse
import hashlib
import json
import stat
import sys
from pathlib import Path

from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))
from inspect_installed import gpt

IDENTITY_KEYS = {"frid", "platform-name", "smbios-name-match", "sku-id"}


def collect_identities(value: object) -> list[dict]:
    """Collect distinct identity maps from the packaged config JSON."""
    found: dict[str, dict] = {}

    def visit(node: object) -> None:
        if isinstance(node, dict):
            identity = node.get("identity")
            if isinstance(identity, dict):
                selected = {key: identity[key] for key in sorted(IDENTITY_KEYS)
                            if key in identity}
                if selected:
                    found[json.dumps(selected, sort_keys=True)] = selected
            for child in node.values():
                visit(child)
        elif isinstance(node, list):
            for child in node:
                visit(child)

    visit(value)
    return [found[key] for key in sorted(found)]


def inventory_image(path: Path, board: str, release: str, image_sha256: str) -> dict:
    path = Path(path).resolve(strict=True)
    result = {
        "board": board,
        "release": release,
        "image_sha256_from_download_manifest": image_sha256,
        "image_bytes": path.stat().st_size,
        "evidence_kind": "read-only ChromeOS config metadata from ROOT-A",
        "files": {},
    }
    with path.open("rb") as stream:
        partitions = gpt(stream, path.stat().st_size, 1)
        roots = [part for part in partitions if part["name"] == "ROOT-A"]
        if len(roots) != 1:
            raise ValueError("expected exactly one ROOT-A partition")
        root = roots[0]
        fs = ExtFS(RangeStream(stream, root["start"] * 512, root["sectors"] * 512))
        for guest_path in (
            "/usr/share/chromeos-config/yaml/config.yaml",
            "/usr/share/chromeos-config/yaml/model.yaml",
            "/usr/share/chromeos-config/identity.bin",
        ):
            try:
                node = fs.get(guest_path.lstrip("/"))
            except FileNotFoundError:
                node = None
            if node is None or node.filetype != stat.S_IFREG:
                result["files"][guest_path] = {"status": "missing"}
                continue
            raw = node.open().read()
            result["files"][guest_path] = {
                "status": "present",
                "bytes": len(raw),
                "sha256": hashlib.sha256(raw).hexdigest(),
            }
            if guest_path.endswith("/config.yaml"):
                try:
                    config = json.loads(raw)
                except (UnicodeDecodeError, json.JSONDecodeError) as exc:
                    result["files"][guest_path]["parse_error"] = str(exc)
                else:
                    result["identities"] = collect_identities(config)
    return result


def summarize_images(images: list[dict]) -> dict:
    result = {
        "config_yaml_present": 0,
        "config_yaml_missing": 0,
        "with_identity_maps": 0,
        "with_frid": 0,
        "with_sku_id": 0,
        "without_frid": 0,
        "without_sku_id": 0,
    }
    config_path = "/usr/share/chromeos-config/yaml/config.yaml"
    for image in images:
        if image.get("files", {}).get(config_path, {}).get("status") == "present":
            result["config_yaml_present"] += 1
        else:
            result["config_yaml_missing"] += 1
        identities = image.get("identities", [])
        if not identities:
            continue
        result["with_identity_maps"] += 1
        result["with_frid"] += any("frid" in identity for identity in identities)
        result["with_sku_id"] += any("sku-id" in identity for identity in identities)
        result["without_frid"] += not any("frid" in identity for identity in identities)
        result["without_sku_id"] += not any("sku-id" in identity for identity in identities)
    return result


def build_inventory(manifest: dict, root: Path) -> dict:
    images, errors = [], []
    for row in manifest.get("completed", []):
        try:
            images.append(inventory_image(
                root / row["raw_image_path"], row["board"],
                row["platform_version"], row["raw_image_sha256"],
            ))
        except Exception as exc:
            errors.append({"board": row.get("board"), "error": str(exc)})
    return {
        "scope": "Read-only ROOT-A config identity inventory; not runtime DMI/ACPI or crosid results",
        "source_manifest": "logs/all-board-recovery-downloads.json",
        "image_count": len(images),
        "errors": errors,
        "images_with_config_identity": sum(bool(row.get("identities")) for row in images),
        "identity_coverage": summarize_images(images),
        "images": images,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", nargs="?", type=Path,
                        default=ROOT / "logs/all-board-recovery-downloads.json")
    parser.add_argument("--output", type=Path,
                        default=ROOT / "docs/all-board-identity-index.json")
    args = parser.parse_args()
    manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
    result = build_inventory(manifest, ROOT)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in result.items() if key != "images"}, indent=2))
    return 0 if not result["errors"] else 1


if __name__ == "__main__":
    raise SystemExit(main())

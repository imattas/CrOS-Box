#!/usr/bin/env python3
"""Hash firmware package metadata inside downloaded recovery images, read-only.

Firmware payloads are read in memory only. The report contains filenames,
versions, sizes, and hashes; it never writes or executes firmware binaries.
"""

from __future__ import annotations

import argparse
import hashlib
import io
import json
import posixpath
import re
import zipfile
from pathlib import Path

from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream
from extract_recovery_firmware import extract_shar_members
from inspect_installed import gpt


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _safe_archive_path(value: object) -> str:
    if not isinstance(value, str) or not value or "\\" in value:
        raise ValueError(f"unsafe firmware path: {value!r}")
    normalized = posixpath.normpath(value)
    if normalized != value or normalized.startswith("/") or normalized == ".." or normalized.startswith("../"):
        raise ValueError(f"unsafe firmware path: {value!r}")
    return normalized


def inventory_firmware_bundle(bundle_data: bytes) -> dict:
    """Return safe metadata for firmware files referenced by updater manifest."""
    try:
        archive = zipfile.ZipFile(io.BytesIO(bundle_data))
    except (zipfile.BadZipFile, OSError) as exc:
        raise ValueError("firmware updater is not a readable ZIP bundle") from exc

    with archive:
        members = archive.infolist()
        names = [member.filename for member in members]
        if len(names) != len(set(names)):
            raise ValueError("updater bundle contains duplicate paths")
        if "manifest.json" not in names:
            raise ValueError("updater bundle has no manifest.json")
        manifest_bytes = archive.read("manifest.json")
        try:
            manifest = json.loads(manifest_bytes)
        except (UnicodeDecodeError, json.JSONDecodeError) as exc:
            raise ValueError("updater manifest is not valid JSON") from exc
        if not isinstance(manifest, dict):
            raise ValueError("updater manifest must be a board-profile object")

        report = {
            "manifest_sha256": sha256(manifest_bytes),
            "profiles": {},
        }
        for profile_name, profile in sorted(manifest.items()):
            if not isinstance(profile_name, str) or not isinstance(profile, dict):
                raise ValueError("invalid board profile in updater manifest")
            result = {}
            for kind in ("host", "ec"):
                item = profile.get(kind)
                if item is None:
                    continue
                if not isinstance(item, dict) or not isinstance(item.get("versions", {}), dict):
                    raise ValueError(f"invalid {kind} metadata for profile {profile_name}")
                path = _safe_archive_path(item.get("image"))
                if path not in names:
                    raise ValueError(f"firmware image missing from updater bundle: {path}")
                payload = archive.read(path)
                entry = next(member for member in members if member.filename == path)
                result[kind] = {
                    "path": path,
                    "size": len(payload),
                    "sha256": sha256(payload),
                    "versions": item.get("versions", {}),
                }
                if "keys" in item:
                    result[kind]["key_fingerprints"] = item["keys"]
                if entry.file_size != len(payload):
                    raise ValueError(f"firmware image size mismatch: {path}")
            patches = profile.get("patches")
            if patches is not None:
                if not isinstance(patches, dict):
                    raise ValueError(f"invalid keyset metadata for profile {profile_name}")
                result["patches"] = {
                    name: _safe_archive_path(path) for name, path in sorted(patches.items())
                }
                for path in result["patches"].values():
                    if path not in names:
                        raise ValueError(f"keyset file missing from updater bundle: {path}")
            report["profiles"][profile_name] = result
        return report


def inventory_shar_bundle(bundle_data: bytes) -> dict:
    """Parse the legacy GNU shar updater without invoking shell code or writing files."""
    target = {
        key.decode("ascii").lower(): value.decode("ascii")
        for key, value in re.findall(
            rb'(?m)^\s*(TARGET_(?:RO_FWID|FWID|ECID|PDID|PLATFORM))="([^"\r\n]*)"$',
            bundle_data.split(b"##CUTHERE##", 1)[0],
        )
    }
    if "target_platform" not in target:
        raise ValueError("legacy updater has no static TARGET_PLATFORM")

    members = extract_shar_members(
        bundle_data, {"VERSION", "VERSION.md5", "bios.bin", "ec.bin"}
    )
    if not members:
        raise ValueError("legacy updater has no parseable shar entries")
    files = {
        name: {
            "size": len(content),
            "sha256": sha256(content),
            "md5": hashlib.md5(content).hexdigest(),
        }
        for name, content in members.items()
    }
    version_text = members.get("VERSION", b"").decode("utf-8", "strict")

    expected_md5 = members.get("VERSION.md5", b"")
    if expected_md5:
        for line in expected_md5.decode("ascii", "replace").splitlines():
            match = re.match(r"^([0-9a-fA-F]{32})\s+\*?(?:\./)?(.+)$", line)
            if not match:
                continue
            name = _safe_archive_path(match.group(2))
            if name in files:
                files[name]["md5_expected"] = match.group(1).lower()
                files[name]["md5_matches"] = files[name]["md5"] == match.group(1).lower()
                if not files[name]["md5_matches"]:
                    raise ValueError(f"legacy VERSION.md5 mismatch: {name}")

    profile_name = target["target_platform"]
    host = files.get("bios.bin")
    ec = files.get("ec.bin")
    profile = {}
    if host:
        profile["host"] = {
            "file": "bios.bin",
            "size": host["size"],
            "sha256": host["sha256"],
            "versions": {
                "ro": target.get("target_ro_fwid", ""),
                "rw": target.get("target_fwid", ""),
            },
        }
    if ec:
        profile["ec"] = {
            "file": "ec.bin",
            "size": ec["size"],
            "sha256": ec["sha256"],
            "versions": {"ro": target.get("target_ecid", "")},
        }
    return {
        "format": "gnu-shar",
        "manifest_sha256": None,
        "target": target,
        "version_text": version_text,
        "profiles": {profile_name: profile},
        "files": files,
    }


def scan_recovery_image(image_path: Path) -> dict:
    """Read ROOT-A updater from an image and report hashes without extracting it."""
    with image_path.open("rb") as image:
        image_size = image_path.stat().st_size
        parts = gpt(image, image_size, 1)
        if parts != gpt(image, image_size, image_size // 512 - 1):
            raise ValueError(f"GPT copies disagree: {image_path}")
        roots = [part for part in parts if part["name"] == "ROOT-A"]
        if len(roots) != 1:
            raise ValueError(f"expected one ROOT-A partition: {image_path}")
        root = roots[0]
        fs = ExtFS(RangeStream(image, root["start"] * 512, root["sectors"] * 512))
        try:
            updater = fs.get("/usr/sbin/chromeos-firmwareupdate").open().read()
        except FileNotFoundError:
            updater = None

        image.seek(0)
        image_hash = hashlib.sha256()
        while chunk := image.read(1024 * 1024):
            image_hash.update(chunk)

    report = {
        "image": image_path.name,
        "image_sha256": image_hash.hexdigest(),
    }
    if updater is None:
        report["firmware_inventory_status"] = "updater not present in ROOT-A"
        return report

    report["updater_sha256"] = sha256(updater)
    report["updater_size"] = len(updater)
    try:
        report.update(inventory_firmware_bundle(updater))
        report["firmware_inventory_status"] = "complete"
    except ValueError as zip_error:
        try:
            report.update(inventory_shar_bundle(updater))
            report["firmware_inventory_status"] = "complete legacy GNU shar"
        except ValueError as shar_error:
            report["firmware_inventory_status"] = "unsupported or invalid updater bundle"
            report["firmware_inventory_error"] = {
                "zip": str(zip_error),
                "shar": str(shar_error),
            }
    return report


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("images", nargs="+", help="downloaded recovery .bin images")
    parser.add_argument("--output", default="logs/recovery-firmware-inventory.json")
    args = parser.parse_args()
    report = {
        "scope": "read-only recovery firmware package metadata; payloads never written or executed",
        "images": [],
    }
    for raw_path in args.images:
        path = Path(raw_path)
        image_report = scan_recovery_image(path)
        report["images"].append(image_report)
        print(path.name, image_report["firmware_inventory_status"],
              len(image_report.get("profiles", {})), "firmware profiles", flush=True)
    output = Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()

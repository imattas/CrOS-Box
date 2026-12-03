"""Create a metadata-only index from read-only recovery firmware extraction."""

from __future__ import annotations

import argparse
import json
import re
from pathlib import Path

SHA256_RE = re.compile(r"^[0-9a-fA-F]{64}$")


def _sha256(value: object, label: str) -> str:
    if not isinstance(value, str) or not SHA256_RE.fullmatch(value):
        raise ValueError(f"{label} must be a 64-digit sha256")
    return value.lower()


def build_index(manifest: dict) -> dict:
    completed = manifest.get("completed")
    if not isinstance(completed, list):
        raise ValueError("manifest completed must be a list")

    firmware = []
    seen = set()
    for recovery in completed:
        if not isinstance(recovery, dict):
            raise ValueError("completed recovery entry must be an object")
        catalog_board = recovery.get("catalog_board")
        platform_version = recovery.get("platform_version")
        if not isinstance(catalog_board, str) or not catalog_board:
            raise ValueError("catalog_board must be a non-empty string")
        if not isinstance(platform_version, str) or not platform_version:
            raise ValueError("platform_version must be a non-empty string")
        recovery_hash = _sha256(recovery.get("recovery_sha256"), "recovery_sha256")
        updater_hash = _sha256(recovery.get("updater_sha256"), "updater_sha256")
        entries = recovery.get("extracted")
        if not isinstance(entries, list):
            raise ValueError("extracted must be a list")

        for entry in entries:
            if not isinstance(entry, dict):
                raise ValueError("firmware record must be an object")
            board = entry.get("board")
            kind = entry.get("kind")
            member = entry.get("member")
            size = entry.get("bytes")
            if not isinstance(board, str) or not board:
                raise ValueError("firmware board must be a non-empty string")
            if kind not in ("ap", "ec"):
                raise ValueError("firmware kind must be ap or ec")
            if not isinstance(member, str) or not member:
                raise ValueError("firmware member must be a non-empty string")
            if not isinstance(size, int) or isinstance(size, bool) or size <= 0:
                raise ValueError("firmware bytes must be a positive integer")
            digest = _sha256(entry.get("sha256"), "firmware sha256")
            key = (catalog_board, platform_version, board, kind)
            if key in seen:
                raise ValueError(f"duplicate firmware record for {key}")
            seen.add(key)
            firmware.append({
                "catalog_board": catalog_board,
                "platform_version": platform_version,
                "recovery_sha256": recovery_hash,
                "updater_sha256": updater_hash,
                "board": board,
                "kind": kind,
                "member": member,
                "bytes": size,
                "sha256": digest,
            })

    firmware.sort(key=lambda item: (
        item["catalog_board"], item["platform_version"], item["board"], item["kind"]
    ))
    return {
        "scope": "Metadata-only index of extracted recovery AP/EC firmware; binaries are not included",
        "source_manifest": manifest.get("source_manifest"),
        "catalog_board_count": manifest.get("board_count", len(completed)),
        "completed_recovery_count": len(completed),
        "failed_recovery_count": len(manifest.get("errors", [])),
        "firmware_record_count": len(firmware),
        "unique_firmware_board_count": len({item["board"] for item in firmware}),
        "unique_sha256_count": len({item["sha256"] for item in firmware}),
        "firmware": firmware,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path, help="firmware extraction manifest JSON")
    parser.add_argument("--output", type=Path, required=True, help="metadata index JSON path")
    args = parser.parse_args()
    manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
    result = build_index(manifest)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in result.items() if key != "firmware"}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

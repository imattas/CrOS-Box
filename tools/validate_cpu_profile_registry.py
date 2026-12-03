"""Validate board CPU assignments against the complete local identity index."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_REGISTRY = ROOT / "docs/board-cpu-profile-registry.json"
DEFAULT_INDEX = ROOT / "docs/all-board-identity-index.json"
VENDORS = {"GenuineIntel", "AuthenticAMD"}
FEATURE_VENDOR = {
    "VMX": "GenuineIntel",
    "SVM": "AuthenticAMD",
    "OSVW": "AuthenticAMD",
}
IDENTITY_FIELDS = ("vendor", "family", "model", "stepping", "signature", "features")


def sha256(path: Path) -> str:
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def image_key(record: dict[str, Any]) -> tuple[str, str, str]:
    return (record.get("board"), record.get("release"), record.get("image_sha256"))


def source_image_key(record: dict[str, Any]) -> tuple[str, str, str]:
    return (record.get("board"), record.get("release"),
            record.get("image_sha256_from_download_manifest"))


def decode_signature(value: Any) -> tuple[int, int, int]:
    if isinstance(value, str):
        raw = value.removeprefix("0x").removeprefix("0X")
        if not raw or len(raw) > 8:
            raise ValueError("CPUID signature must be up to eight hex digits")
        try:
            signature = int(raw, 16)
        except ValueError as error:
            raise ValueError("CPUID signature is not hexadecimal") from error
    elif isinstance(value, int) and not isinstance(value, bool) and 0 <= value <= 0xFFFFFFFF:
        signature = value
    else:
        raise ValueError("CPUID signature must be an integer or hexadecimal string")

    base_family = (signature >> 8) & 0xF
    base_model = (signature >> 4) & 0xF
    ext_family = (signature >> 20) & 0xFF
    ext_model = (signature >> 16) & 0xF
    family = base_family + ext_family if base_family == 0xF else base_family
    model = ((ext_model << 4) | base_model) if base_family in (0x6, 0xF) else base_model
    stepping = signature & 0xF
    return family, model, stepping


def validate_cpu_assignment(assignment: dict[str, Any]) -> None:
    if not isinstance(assignment, dict):
        raise ValueError("cpu_assignment must be an object")
    status = assignment.get("status")
    if status not in {"unresolved", "conditional", "confirmed"}:
        raise ValueError(f"invalid CPU assignment status: {status!r}")
    promotion_eligible = assignment.get("promotion_eligible")
    if not isinstance(promotion_eligible, bool):
        raise ValueError("promotion_eligible must be boolean")

    populated = [field for field in IDENTITY_FIELDS if assignment.get(field) is not None]
    if not populated:
        if assignment.get("profile_id") is not None:
            raise ValueError("unknown CPU identity cannot name a runnable profile")
        if promotion_eligible:
            raise ValueError("unknown CPU identity cannot be promotion eligible")
        return

    if status != "confirmed":
        raise ValueError("conditional or unresolved CPU identity fields must remain null")
    if assignment.get("vendor") not in VENDORS:
        raise ValueError("confirmed CPU vendor must be GenuineIntel or AuthenticAMD")
    for field in ("family", "model", "stepping"):
        value = assignment.get(field)
        if not isinstance(value, int) or isinstance(value, bool) or value < 0:
            raise ValueError(f"confirmed CPU {field} must be a non-negative integer")
    if assignment.get("signature") is None:
        raise ValueError("confirmed CPU identity requires its CPUID signature")
    if assignment.get("profile_id") is not None and not isinstance(assignment["profile_id"], str):
        raise ValueError("profile_id must be a string or null")

    decoded = decode_signature(assignment["signature"])
    actual = (assignment["family"], assignment["model"], assignment["stepping"])
    if decoded != actual:
        raise ValueError(f"CPUID signature decodes to {decoded}, not declared {actual}")

    evidence = assignment.get("evidence")
    if not isinstance(evidence, list) or not evidence:
        raise ValueError("confirmed CPU identity requires board-specific evidence")
    features = assignment.get("features")
    if features is not None:
        if not isinstance(features, list) or any(not isinstance(x, str) or not x for x in features):
            raise ValueError("features must be a list of names or null when unknown")
        if len(features) != len(set(features)):
            raise ValueError("CPU feature list contains duplicates")
        for feature in features:
            required_vendor = FEATURE_VENDOR.get(feature.upper())
            if required_vendor and assignment["vendor"] != required_vendor:
                raise ValueError(f"feature {feature} is inconsistent with vendor {assignment['vendor']}")

    if promotion_eligible:
        if not assignment.get("profile_id"):
            raise ValueError("promotion eligibility requires an explicit profile_id")
        if features is None:
            raise ValueError("promotion eligibility requires a known feature inventory")


def validate_registry(registry: dict[str, Any], identity_index: dict[str, Any],
                      identity_index_sha256: str | None = None,
                      source_root: Path | None = None) -> dict[str, int]:
    if registry.get("schema_version") != 1:
        raise ValueError("unsupported CPU profile registry schema")
    coverage = registry.get("coverage")
    if not isinstance(coverage, dict):
        raise ValueError("coverage object is missing")
    source_images = identity_index.get("images")
    records = registry.get("records")
    if not isinstance(source_images, list) or not isinstance(records, list):
        raise ValueError("source identity image list and registry records are required")
    if identity_index_sha256 is not None and coverage.get("identity_index_sha256") != identity_index_sha256:
        raise ValueError("identity index SHA-256 does not match the registry provenance")

    expected = [source_image_key(row) for row in source_images]
    actual = [image_key(row) for row in records]
    if len(set(expected)) != len(expected):
        raise ValueError("source identity index has duplicate board/image records")
    if len(set(actual)) != len(actual):
        raise ValueError("registry has duplicate or conflicting board/image records")
    if len(records) != coverage.get("image_record_count"):
        raise ValueError("registry record count differs from declared coverage")
    if set(actual) != set(expected):
        missing = len(set(expected) - set(actual))
        extra = len(set(actual) - set(expected))
        raise ValueError(f"registry coverage mismatch: missing={missing}, extra={extra}")

    for record in records:
        validate_cpu_assignment(record.get("cpu_assignment"))

    candidates = registry.get("reference_candidates")
    if not isinstance(candidates, list):
        raise ValueError("reference_candidates must be a list")
    index_by_board: dict[str, list[dict[str, Any]]] = {}
    for record in records:
        index_by_board.setdefault(record["board"], []).append(record)
    for candidate in candidates:
        if candidate.get("assigned_to_board") is True:
            raise ValueError("conditional reference candidate may not be assigned to a board")
        if candidate.get("promotion_eligible") is not False:
            raise ValueError("conditional reference candidate must remain promotion-blocked")
        for record in index_by_board.get(candidate.get("board"), []):
            if any(record["cpu_assignment"].get(field) is not None for field in IDENTITY_FIELDS):
                raise ValueError("conditional reference candidate leaked into board assignment")

    if source_root is not None:
        for source in registry.get("sources", {}).values():
            source_path = source_root / source["path"]
            if not source_path.is_file() or sha256(source_path) != source.get("sha256"):
                raise ValueError(f"source provenance hash mismatch: {source.get('path')}")

    return {
        "image_records": len(records),
        "boards": len({record["board"] for record in records}),
        "unresolved": sum(record["cpu_assignment"]["status"] == "unresolved" for record in records),
        "promoted": sum(record["cpu_assignment"]["promotion_eligible"] for record in records),
        "conditional_references": len(candidates),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--registry", type=Path, default=DEFAULT_REGISTRY)
    parser.add_argument("--identity-index", type=Path, default=DEFAULT_INDEX)
    args = parser.parse_args()
    registry = json.loads(args.registry.read_text(encoding="utf-8"))
    identity_index = json.loads(args.identity_index.read_text(encoding="utf-8"))
    summary = validate_registry(registry, identity_index,
                               sha256(args.identity_index), ROOT)
    print(json.dumps(summary, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

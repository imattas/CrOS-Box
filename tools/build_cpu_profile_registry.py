"""Build a conservative board/image-to-CPU evidence registry."""

from __future__ import annotations

import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
IDENTITY_INDEX = ROOT / "docs/all-board-identity-index.json"
OUTPUT = ROOT / "docs/board-cpu-profile-registry.json"
LINK_REFERENCE = ROOT / "docs/link-cpu-reference.json"
DOWNLOAD_MANIFEST = ROOT / "logs/all-board-recovery-downloads.json"


def sha256(path: Path) -> str:
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def build_registry(identity_index: dict, identity_index_sha256: str,
                   reference_sha256: str, manifest_sha256: str) -> dict:
    records = []
    seen = set()
    for image in identity_index.get("images", []):
        key = (image.get("board"), image.get("release"),
               image.get("image_sha256_from_download_manifest"))
        if None in key or key in seen:
            raise ValueError(f"missing or duplicate board/image identity key: {key!r}")
        seen.add(key)
        records.append({
            "board": key[0],
            "release": key[1],
            "image_sha256": key[2],
            "cpu_assignment": {
                "status": "unresolved",
                "profile_id": None,
                "vendor": None,
                "family": None,
                "model": None,
                "stepping": None,
                "signature": None,
                "features": None,
                "promotion_eligible": False,
                "evidence": [],
                "reason": (
                    "The recovery identity index records board/model configuration, "
                    "not the processor or its complete CPUID/MSR contract."
                ),
            },
        })
    records.sort(key=lambda row: (row["board"], row["release"], row["image_sha256"]))

    return {
        "schema_version": 1,
        "scope": (
            "Conservative CPU assignments for every local original recovery-image "
            "identity record. Unknown CPU fields are deliberately null; this is not "
            "a set of runnable CPU profiles."
        ),
        "coverage": {
            "identity_index": "docs/all-board-identity-index.json",
            "identity_index_sha256": identity_index_sha256,
            "recovery_download_manifest": "logs/all-board-recovery-downloads.json",
            "recovery_download_manifest_sha256": manifest_sha256,
            "image_record_count": len(records),
        },
        "sources": {
            "identity_index": {
                "path": "docs/all-board-identity-index.json",
                "sha256": identity_index_sha256,
                "supports": "Exact local board, release and recovery-image hash coverage only.",
            },
            "download_manifest": {
                "path": "logs/all-board-recovery-downloads.json",
                "sha256": manifest_sha256,
                "supports": "Local recovery artifact provenance only.",
            },
            "link_cpuid_reference": {
                "path": "docs/link-cpu-reference.json",
                "sha256": reference_sha256,
                "supports": "Published CPUID sample from a Dell machine with an i5-3427U, not Link hardware.",
            },
        },
        "reference_candidates": [
            {
                "board": "link",
                "product_cpu": "Intel Core i5-3427U",
                "candidate_signature": "000306A9",
                "candidate_vendor": "GenuineIntel",
                "candidate_family": 6,
                "candidate_model": 58,
                "candidate_stepping": 9,
                "status": "conditional_reference_only",
                "assigned_to_board": False,
                "promotion_eligible": False,
                "sources": [
                    {
                        "url": "https://www.chromium.org/chromium-os/developer-library/reference/development/developer-information-for-chrome-os-devices/chromebook-pixel/",
                        "supports": "Chromebook Pixel (Link) product CPU model; not a CPUID dump.",
                    },
                    {
                        "path": "docs/link-cpu-reference.json",
                        "sha256": reference_sha256,
                        "supports": "CPUID signature 000306A9 observed on a Dell XPS report naming the same CPU SKU; not Link hardware.",
                    },
                ],
                "limitation": (
                    "The signature sample is from a different machine and cannot establish "
                    "the exact Link image's CPU stepping, firmware handoff, advertised "
                    "features, microcode state, or MSR contract. Keep the board assignment null."
                ),
            }
        ],
        "records": records,
    }


def main() -> int:
    index = json.loads(IDENTITY_INDEX.read_text(encoding="utf-8"))
    registry = build_registry(index, sha256(IDENTITY_INDEX), sha256(LINK_REFERENCE),
                              sha256(DOWNLOAD_MANIFEST))
    OUTPUT.write_text(json.dumps(registry, indent=2) + "\n", encoding="utf-8")
    print(f"Wrote {OUTPUT.relative_to(ROOT)} with {len(registry['records'])} unresolved image CPU assignments")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

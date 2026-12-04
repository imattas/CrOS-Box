#!/usr/bin/env python3
"""Generate a read-only coverage register for ChromeOS recovery boards."""

from __future__ import annotations

import argparse
from collections import Counter
import json
import sys
from pathlib import Path

if __package__:
    from .fetch_all_board_recoveries import DEFAULT_MANIFEST
else:
    from fetch_all_board_recoveries import DEFAULT_MANIFEST

# These labels summarize existing CrOS-Box notes. They deliberately distinguish
# image inventory from original-guest integration and functional completion.
PROJECT_STATUS = {
    "ambassador": "Static scan: built-in i915 and Intel Vulkan ICD, no DRI .so; recovery root table is carried in KERN-B; no guest boot",
    "atlas": "Latest Beta 16883.23 KERN-A direct-kernel probe read 8086:591c and source-backed class 030000 at 00:02.0, then explicitly stopped at config offset 0x50 width 2. No i915 MMIO/DRM init or login. See `docs/atlas-i915-identity.md`.",
    "brask": "Static scan plus recovery KERN-A signature verified with Brask AP GBB recovery key; no standalone DRI renderer or guest boot",
    "brya": "Static scan plus recovery KERN-A signature verified with its AP GBB recovery key; no guest boot",
    "coral": "Stable image: built-in i915, ROOT-A i965 DRI and Broxton firmware; Santa AP GBB recovery key verifies KERN-A; binding audited. Beta 16883.23 scan still has no DRI renderer; see `docs/latest-beta-graphics-scan-2026-12-04.md`. Santa product identity remains unresolved; no guest boot.",
    "dedede": "Static scan only; i915 + ANV/ANGLE candidate; no guest boot",
    "eve": "Recovery KERN-A signature verified with Eve AP GBB recovery key; original userspace and diagnostic VirtIO scanout/input; no graphical login",
    "grunt": "Beta 16883.23 guest probe: original AMDGPU attached to 1002:98e4 and enumerated IP blocks, then stopped at unsupported indexed fuse read BAR5+0x604 (index 0xc0014044). DRM availability unverified; userspace not reached. See `docs/grunt-16883.23-amdgpu-probe.md`.",
    "guybrush": "Beta 16883.23 static scan found ROOT-A RadeonSI and Renoir/Green Sardine firmware embedded in KERN-A. The AP VBIOS targets `1002:1638`. Runtime PCI identity and guest boot remain unverified. [AMD candidate scan](guybrush-skyrim-16883.23-candidate-scan.md); [profile boundary](guybrush-skyrim-beta-gpu-candidate.md)",
    "hatch": "Recovery KERN-A signature verified with Hatch AP GBB recovery key; guest i915 stops at explicit SKL_DFSM boundary",
    "link": "Recovery KERN-A signature verified with Link AP GBB recovery key; AHCI components; original kernel stops before disk discovery; firmware not executed",
    "nami": "Current Beta 16883.23.0 guest-tested separately: ROOT-A stock `virtio_gpu.ko` manually loads; original frecon renders captured scanout; normal `/sbin/init` enumerates VirtIO PCI but did not bind DRM in the 30-second trace. No VirtIO DRI module or original login. See `docs/nami-virtio-display.md`.",
    "nautilus": "Original KBL probe stops at explicit Poppy GEN8_FUSE2; a separate same-board ROOT-B + writable STATE diagnostic reached original /sbin/init but exposed no VirtIO GPU DRM/frecon. No installer or firmware boot claim; see nautilus-guest-integration.md",
    "nissa": "Beta 16883.23 scan: built-in i915/UDL and Intel Vulkan libraries, no DRI .so or initramfs GPU payload; no guest boot. See `docs/latest-beta-graphics-scan-2026-12-04.md`.",
    "octopus": "Static scan only; i915 + ANV/ANGLE candidate; no guest boot",
    "reven": "ChromeOS Flex target, excluded from ordinary Chromebook profiles. Prior VirtIO DRM/frecon scanout and STATE-write diagnostics reached two same-process resets then developer-mode transition; no login.",
    "rammus": "Static scan plus offline KERN-A recovery signature verified with AP GBB recovery key; no firmware execution or guest boot",
    "soraka": "Original KERN-B reaches GVT-g and explicitly stops at MMIO 0x9120; no ROOT-B mount or login, see soraka-guest-integration.md",
    "skyrim": "Beta 16883.23 static scan found ROOT-A RadeonSI and Yellow Carp/GC 10.3.7 firmware embedded in KERN-A. The AP VBIOS targets `1002:1506`. Runtime PCI identity and guest boot remain unverified. [AMD candidate scan](guybrush-skyrim-16883.23-candidate-scan.md); [profile boundary](guybrush-skyrim-beta-gpu-candidate.md)",
    "volteer": "Beta 16883.23 scan: built-in i915/UDL/EVDI and Intel Vulkan libraries, no DRI .so or initramfs GPU payload. Separate 16883.10 guest probe only created `eth0`; no packet exchange or full profile. See `docs/latest-beta-graphics-scan-2026-12-04.md` and `docs/volteer-guest-integration.md`.",
    "zork": "Beta 16883.23.0 reached TPM-ready serial login through original ROOT-A/dm-verity/init after host-side KERN-A verification with the Gumboz AP key. Chrome reported failure opening the primary DRM device and `/dev/dri` was absent. [Latest-image guest trace](zork-vboot-latest-image.md)",
}


def md(value: object) -> str:
    return str(value or "—").replace("|", "\\|").replace("\n", " ")


def artifact_link(record: dict) -> str:
    release = f"{record['platform_version']} ({record['channel']})"
    return f"[{md(release)}]({record['url']})"


def kernel_columns(artifact: dict, field: str) -> list[str | None]:
    return [artifact["kernels"].get(slot, {}).get(field) for slot in ("KERN-A", "KERN-B")]


def build_report(manifest: dict) -> str:
    boards = sorted(manifest["boards"], key=lambda row: row["board"])
    board_count = manifest["board_count"]
    if len(boards) != board_count or len({row["board"] for row in boards}) != board_count:
        raise ValueError("Recovery manifest is incomplete or contains duplicate board rows")

    rows = []
    hash_rows = []
    channels = Counter()
    for board in boards:
        name = board["board"]
        selected = board["selection"]
        if selected:
            channels[selected["channel"]] += 1
            download = artifact_link(selected)
            kernel_version = selected.get("linux_version")
        else:
            latest = artifact_link(board["highest_catalogued"])
            reason = "No archive served" if board["status"] == "missing" else "Availability unknown"
            download = f"{reason}. Highest catalogued {latest}"
            kernel_version = None
        status = PROJECT_STATUS.get(name, "Catalogued; CrOS-Box image/profile not inspected")
        rows.append(
            "| "
            + " | ".join(
                (
                    md(name),
                    md(", ".join(board["products"])),
                    str(board["catalog_count"]),
                    download,
                    md(kernel_version),
                    md(status),
                )
            )
            + " |"
        )
        artifact = board["artifact"]
        if artifact:
            hashes = [artifact["raw_image_sha256"], *kernel_columns(artifact, "partition_sha256"),
                      *kernel_columns(artifact, "x86_bzimage_sha256")]
            hash_rows.append(
                "| " + " | ".join([md(name), *(f"`{digest}`" if digest else "—" for digest in hashes)]) + " |"
            )

    tracked = sum(board["board"] in PROJECT_STATUS for board in boards)
    channel_counts = ", ".join(
        f"{count} {channel.removesuffix('-channel').upper()}" for channel, count in sorted(channels.items())
    )
    return "\n".join(
        (
            "# All-board recovery coverage register",
            "",
            f"Checked {manifest['checked_at_utc']} across {board_count} catalogued board identifiers. "
            f"Google served the archive prefix for {sum(channels.values())} of {board_count} boards "
            f"({channel_counts or 'no archives confirmed'}). "
            f"{tracked} have existing CrOS-Box evidence summarized here.",
            "",
            "Each selected row shows the highest numeric platform build with a "
            "confirmed archive response among that board's catalogued Google recoveries "
            "across channels. A bounded request checks the archive prefix and length. "
            "Local hashes identify the exact selected artifact where available. "
            "The CrOS-Box evidence column describes board-specific work, which may use another build.",
            "",
            "Google's [Chrome Releases announcements](https://chromereleases.googleblog.com/) "
            "report OS rollouts. Per-board recovery archives can follow a different schedule.",
            "",
            f"Sources include the [Google recovery catalog]({manifest['google_catalog_url']}) "
            f"(SHA-256 `{manifest['google_catalog_sha256']}`) and the "
            "[MercuryWorkshop historical catalog](https://github.com/MercuryWorkshop/chromeos-releases-data) "
            f"(CC BY, [catalog JSON]({manifest['catalog_url']}), SHA-256 `{manifest['catalog_sha256']}`).",
            "",
            "| Board | Listed products | Recovery records | Highest available catalogued recovery | Catalogued kernel version | Current CrOS-Box evidence |",
            "| --- | --- | ---: | --- | --- | --- |",
            *rows,
            "",
            "## Local recovery and kernel hashes",
            "",
            f"{len(hash_rows)} selected builds have an exact-filename local raw image with a recorded SHA-256. "
            "Kernel partition hashes cover the full GPT partition, including padding. "
            "The x86 columns record the extracted bzImage when the partition uses that format. "
            "A dash denotes an unavailable hash.",
            "",
            "| Board | Raw image SHA-256 | KERN-A partition SHA-256 | KERN-B partition SHA-256 | KERN-A x86 bzImage SHA-256 | KERN-B x86 bzImage SHA-256 |",
            "| --- | --- | --- | --- | --- | --- |",
            *hash_rows,
            "",
            "See [all-board recovery acquisition](all-board-recovery-acquisition.md) to rerun the probes, "
            "record local hashes, and regenerate this report.",
            "",
        )
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--output",
        type=Path,
        default=Path("docs/all-board-coverage.md"),
        help="Markdown output path (default: docs/all-board-coverage.md)",
    )
    parser.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    args = parser.parse_args()
    try:
        manifest = json.loads(args.manifest.read_bytes())
        report = build_report(manifest)
    except (OSError, ValueError, KeyError) as exc:
        print(f"Could not read recovery manifest {args.manifest}: {exc}", file=sys.stderr)
        return 1
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(report, encoding="utf-8", newline="\n")
    print(f"wrote {args.output}: {manifest['board_count']} boards")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Generate a read-only coverage register for ChromeOS recovery boards."""

from __future__ import annotations

import argparse
import datetime as dt
import json
import sys
import urllib.request
from pathlib import Path


CATALOG_URL = (
    "https://cdn.jsdelivr.net/gh/"
    "MercuryWorkshop/chromeos-releases-data/data.json"
)
RECOVERY_PREFIX = "https://dl.google.com/dl/edgedl/chromeos/recovery/"

# These labels summarize existing CrOS-Box notes. They deliberately distinguish
# image inventory from original-guest integration and functional completion.
PROJECT_STATUS = {
    "ambassador": "Static scan: built-in i915 and Intel Vulkan ICD, no DRI .so; recovery root table is carried in KERN-B; no guest boot",
    "atlas": "Static scan only; i915 + ANV/ANGLE candidate; no guest boot",
    "brask": "Static scan plus recovery KERN-A signature verified with Brask AP GBB recovery key; no standalone DRI renderer or guest boot",
    "brya": "Static scan plus recovery KERN-A signature verified with its AP GBB recovery key; no guest boot",
    "coral": "Static scan: built-in i915, ROOT-A i965 DRI and Broxton firmware; Santa AP GBB recovery key verifies KERN-A; KERN-B binding audited; no guest boot",
    "dedede": "Static scan only; i915 + ANV/ANGLE candidate; no guest boot",
    "eve": "Recovery KERN-A signature verified with Eve AP GBB recovery key; original userspace and diagnostic VirtIO scanout/input; no graphical login",
    "grunt": "Recovery KERN-A signature verified with Grunt AP GBB recovery key; partial Stoney model; no successful guest GPU initialization",
    "hatch": "Recovery KERN-A signature verified with Hatch AP GBB recovery key; guest i915 stops at explicit SKL_DFSM boundary",
    "link": "Recovery KERN-A signature verified with Link AP GBB recovery key; AHCI components; original kernel stops before disk discovery; firmware not executed",
    "nami": "Static scan: built-in i915, ROOT-A VirtIO GPU module and Intel Vulkan ICD, no DRI .so; recovery root table is carried in KERN-B; no guest boot",
    "nautilus": "Original KBL probe stops at explicit Poppy GEN8_FUSE2; a separate same-board ROOT-B + writable STATE diagnostic reached original /sbin/init but exposed no VirtIO GPU DRM/frecon. No installer or firmware boot claim; see nautilus-guest-integration.md",
    "nissa": "Static scan only; i915 + ANV/ANGLE candidate; no guest boot",
    "octopus": "Static scan only; i915 + ANV/ANGLE candidate; no guest boot",
    "reven": "Original VirtIO DRM/frecon scanout and STATE writes demonstrated; two same-process resets then developer-mode transition, no login",
    "rammus": "Static scan plus offline KERN-A recovery signature verified with AP GBB recovery key; no firmware execution or guest boot",
    "soraka": "Original KERN-B reaches GVT-g and explicitly stops at MMIO 0x9120; no ROOT-B mount or login, see soraka-guest-integration.md",
    "volteer": "Static scan only; i915 + ANV/ANGLE candidate; no guest boot",
    "zork": "Original installed OS reaches serial login; recovery KERN-A signature verified with Gumboz AP GBB recovery key; GPU/firmware blocked",
}


def fetch_catalog(url: str) -> dict:
    request = urllib.request.Request(
        url, headers={"User-Agent": "CrOS-Box board coverage inventory"}
    )
    with urllib.request.urlopen(request, timeout=60) as response:
        return json.load(response)


def recovery_builds(board: dict) -> list[dict]:
    return [
        image
        for image in board.get("images", [])
        if isinstance(image.get("url"), str)
        and image["url"].startswith(RECOVERY_PREFIX)
    ]


def latest_build(builds: list[dict], channel: str | None = None) -> dict | None:
    candidates = [
        image for image in builds if channel is None or image.get("channel") == channel
    ]
    if not candidates:
        return None
    return max(candidates, key=lambda image: int(image.get("last_modified", 0)))


def md(value: object) -> str:
    return str(value or "—").replace("|", "\\|").replace("\n", " ")


def build_report(catalog: dict, generated: dt.date) -> str:
    rows = []
    for board_name, board in sorted(catalog.items()):
        builds = recovery_builds(board)
        if not builds:
            continue
        stable = latest_build(builds, "stable-channel")
        selected = stable or latest_build(builds)
        assert selected is not None
        product_names = ", ".join(board.get("brand_names", []))
        release = f"{selected.get('platform_version', 'unknown')} / {selected.get('channel', 'unknown')}"
        link = f"[{md(selected.get('platform_version'))}]({selected['url']})"
        status = PROJECT_STATUS.get(board_name, "Catalogued; CrOS-Box image/profile not inspected")
        rows.append(
            "| "
            + " | ".join(
                (
                    md(board_name),
                    md(product_names),
                    str(len(builds)),
                    link,
                    md(selected.get("linux_version")),
                    md(status),
                )
            )
            + " |"
        )

    tracked = sum(
        1 for name in catalog if name in PROJECT_STATUS and recovery_builds(catalog[name])
    )
    board_count = len(rows)
    return "\n".join(
        (
            "# All-board recovery coverage register",
            "",
            f"Generated {generated.isoformat()} from the public recovery catalog. "
            f"It lists {board_count} board identifiers with Google recovery images; "
            f"{tracked} have existing CrOS-Box evidence summarized here, while the "
            "rest remain queued for board-specific inspection.",
            "",
            "This is a coverage index, not a compatibility claim. A catalog entry "
            "does not prove that CrOS-Box boots that board. ‘Stable’ means the "
            "catalog's most recently modified stable-channel recovery record; if a "
            "board has no stable record, the newest catalog record is shown instead.",
            "",
            "The catalog and board metadata are maintained by "
            "[MercuryWorkshop/chromeos-releases-data](https://github.com/"
            "MercuryWorkshop/chromeos-releases-data) and licensed under CC BY; "
            "recovery downloads link directly to Google. See [cros.download's "
            "recovery index](https://cros.download/recovery) for the source and "
            "attribution details.",
            "",
            "| Board | Listed products | Recovery records | Selected recovery build | Kernel version | Current CrOS-Box evidence |",
            "| --- | --- | ---: | --- | --- | --- |",
            *rows,
            "",
            "## Scope notes",
            "",
            "- Board names are recovery-image targets; they are not interchangeable "
            "with device codenames, baseboards, or chipsets.",
            "- `ambassador`, `atlas`, `brask`, `brya`, `coral`, `dedede`, `eve`, `grunt`, `hatch`, `link`, `nami`, `nautilus`, `nissa`, "
            "`octopus`, `rammus`, `reven`, `soraka`, `volteer`, and `zork` have existing project notes. "
            "Other rows are discovery work, not evidence that those boards were tested.",
            "- Recovery images and proprietary firmware are not downloaded by this "
            "script. It retrieves only the catalog JSON and records the Google URLs.",
            "- Regenerate with `python tools/inventory_all_recovery_boards.py`.",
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
    parser.add_argument(
        "--catalog-url", default=CATALOG_URL, help=argparse.SUPPRESS
    )
    args = parser.parse_args()
    try:
        catalog = fetch_catalog(args.catalog_url)
    except Exception as exc:  # network/data errors should be actionable
        print(f"could not retrieve board catalog: {exc}", file=sys.stderr)
        return 1
    report = build_report(catalog, dt.datetime.now(dt.timezone.utc).date())
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(report, encoding="utf-8")
    board_count = sum(
        1 for board in catalog.values() if recovery_builds(board)
    )
    tracked_count = sum(
        1
        for name, board in catalog.items()
        if name in PROJECT_STATUS and recovery_builds(board)
    )
    print(
        f"wrote {args.output}: {board_count} boards, "
        f"{tracked_count} existing evidence labels"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

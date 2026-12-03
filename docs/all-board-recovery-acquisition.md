# All-board recovery image acquisition

`tools/fetch_all_board_recoveries.py` downloads and unpacks the newest stable
Google recovery image listed for each board in the public recovery catalog. If
a board has no stable image, it selects the newest available channel. Payloads
come directly from `dl.google.com`; the catalog is used only to discover board
names, releases, and URLs.

The tool does not execute recovery images, install firmware, or modify a guest.
Archives are CRC-checked as the contained `.bin` member is streamed out. File
sizes and SHA-256 hashes are recorded in
`logs/all-board-recovery-downloads.json`. Incomplete downloads use `.part`
files and resume with HTTP range requests when the server supports them. A
completed image can be re-inventoried without downloading it again.

Run from the repository root:

```powershell
.venv-tools/Scripts/python.exe tools/fetch_all_board_recoveries.py --workers 4
```

The default output is `images/all-board-recoveries/<board>/`. Recovery images,
firmware, and generated manifests are ignored by Git. The tool's offline
selection and archive tests run as part of `scripts/test-windows.ps1`.

## Scope of the inventory

Downloading a board image does not establish that CrOS-Box supports its CPU,
chipset, firmware, storage, GPU, or userspace. The downloaded raw image hash
identifies the artifact; it does not authenticate Google firmware execution or
prove that the board profile is coherent. Each image must be inspected
independently, and guest claims require an original-guest run.

Use the read-only graphics inventory on selected raw images:

```powershell
.venv-tools/Scripts/python.exe tools/inventory_online_graphics.py `
  images/all-board-recoveries/<board>/<recovery-image>.bin `
  --output logs/<board>-graphics-inventory.json
```

This scan records kernel and ROOT-A graphics files. It does not establish the
contents of an embedded recovery initramfs, renderer usability, early `frecon`
availability, or successful guest graphics initialization. Those require
separate checks and, ultimately, original-guest evidence.

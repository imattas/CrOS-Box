# All-board recovery image acquisition

`tools/fetch_all_board_recoveries.py` ranks the listed Google recovery archives
for each board by numeric ChromeOS platform build across channels. It combines
Google's model-level catalog with MercuryWorkshop's historical catalog, which
also supplies Linux release metadata. Payload URLs point directly to Google's
recovery download service. [Google recovery catalog](https://dl.google.com/dl/edgedl/chromeos/recovery/recovery2.json),
[historical catalog](https://github.com/MercuryWorkshop/chromeos-releases-data).

The tool requests four bytes from the highest-ranked archive and checks the ZIP
prefix and the archive length Google serves. HTTP 404 or 410 advances to the next
candidate. A network error or unexpected response leaves the board's current
selection unresolved for that run. The manifest records the candidates checked,
their outcomes, and the source catalogs' SHA-256 hashes.

To refresh the coverage register and hash exact-filename images already present
under `images/`, run from the repository root.

```powershell
.venv-tools/Scripts/python.exe tools/fetch_all_board_recoveries.py --probe-only --hash-local --workers 8
.venv-tools/Scripts/python.exe tools/inventory_all_recovery_boards.py
```

The Markdown register reads `logs/all-board-latest-recovery-downloads.json`.
The earlier stable-first acquisition used `logs/all-board-recovery-downloads.json`,
which remains the input for analyses tied to that snapshot.

As checked on 2026-12-06, Google's latest ChromeOS release announcements found
list Stable 16868.37.0, Beta 16883.23.0, and Dev 16905.5.0. The announcements say
these releases are rolling out to most devices; recovery availability is still
board-specific. The generated coverage register therefore selects the highest
Google-hosted recovery actually served for each board instead of assigning one
channel version to every board. See [Stable](https://chromereleases.googleblog.com/2026/12/stable-channel-update-for-chromeos.html),
[Beta](https://chromereleases.googleblog.com/2026/12/beta-channel-update-for-chromeos.html),
and [Dev](https://chromereleases.googleblog.com/2026/12/dev-channel-update-for-chromeos.html).

Run the following to acquire the selected payloads into
`images/all-board-recoveries/<board>/`.

```powershell
.venv-tools/Scripts/python.exe tools/fetch_all_board_recoveries.py --workers 4
```

Full acquisition reuses an exact-filename local raw image when present. For new
downloads, partial archives resume with HTTP range requests and ZIP entries
are CRC-checked during extraction. The manifest records the raw SHA-256 and
byte length for each local image, the archive SHA-256 when acquired, and each
present ChromeOS GPT KERN-A/B partition SHA-256. Where the partition holds an
x86 kernel in the supported format, it also records the extracted bzImage
SHA-256. The archive probe and hash inventory establish file availability and
identity at the time of the check.

## Scope of the inventory

Board compatibility requires board-specific CPU, firmware, storage, GPU, and
userspace evidence. Claims about guest behavior require running the original
guest.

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

# Recovery-image firmware extraction inventory

On 2026-12-02, the existing read-only firmware extractor processed the ten
Google ChromeOS recovery images preserved in `images/`. It unwrapped recovery
ZIPs, parsed each image's ROOT-A updater package, and extracted AP/EC firmware
payloads into the ignored `images/recovery-firmware/` directory. It did not run
the firmware updater or change any recovery image or guest partition.

The local manifest at
`images/recovery-firmware/manifest.json` records each recovery SHA-256, updater
SHA-256, board, archive member, extracted size, and payload SHA-256. The
extraction produced 545 AP/EC records across the ten recovery images. Some
images contain many board variants, so the record count is not the number of
recovery images or unique boards.

`tools/extract_recovery_amd_roms.py` then validated every manifested AP image
and searched it for bounded, checksum-valid AMD PCI option ROMs. It examined
544 distinct AP dumps and found 45 board/hash copies with PCI IDs `1002:15d8`,
`1002:15dd`, or `1002:98e0`. The full per-ROM provenance and offsets are in the
ignored `logs/recovery-amd-rom-inventory.json`.

Notable results:

* The preserved Zork/Gumboz AP SHA-256 is
  `84af3e24d8220155ff398c5227f5fea9f934060f314df8c8210b5574fa5186ec`.
  It contains checked `1002:15d8` and `1002:15dd` ROMs, matching the existing
  Gumboz option-ROM artifacts.
* The unpacked Grunt recovery image SHA-256 is
  `c2d4b2792488300cec8ebcc7f9ab19bed26103fb11c7d59dc61cac190f9940af`.
  Its extracted Grunt AP image contains three identical 65,024-byte `1002:98e0`
  ROM copies with SHA-256
  `4653b8bda2ba66be226043d392c99ce598303fe612d112254f118fd65e5a5dcc`.
* The Stoney ROM identity remains distinct from the Gumboz Picasso IDs. It does
  not establish Grunt's `1002:98e4` runtime fuse value, matching VFCT contents,
  or successful AMDGPU initialization. Gumboz ROM data likewise does not
  establish the unknown NBIO STRAP0 value or the complete VRAM contract.

The images were downloaded from Google-hosted URLs listed by the
[cros.download recovery catalog](https://cros.download/recovery), an unofficial
catalog. The recovery archives and extracted firmware remain local, ignored
research inputs; no proprietary firmware payload is committed. The MrChromebox
[`download-fullrom.sh`](https://github.com/MrChromebox/scripts/blob/main/download-fullrom.sh)
is a separate source for MrChromebox replacement firmware, not for these
Google recovery payloads.

Reproduce the extraction and scan with:

```powershell
.venv-tools/Scripts/python.exe tools/extract_recovery_firmware.py
.venv-tools/Scripts/python.exe tools/extract_recovery_amd_roms.py
```

These results provide original firmware/ROM inputs for inspection. They are not
dynamic GPU register dumps and do not demonstrate guest graphics or a desktop.

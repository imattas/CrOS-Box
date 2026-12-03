# All-board recovery firmware inventory

On 2026-12-03, CrOS-Box extracted AP/EC firmware members from the official
recovery updater found in 143 of the 144 downloaded board recovery images.
The remaining image is Reven 16868.29.0 (ChromeOS Flex), which has no
`/usr/sbin/chromeos-firmwareupdate` member. This is expected for this image and
is not evidence that its EFI files are missing.

The extraction produced 955 metadata records for 912 updater board names and
451 distinct SHA-256 payloads: 932 AP records and 23 EC records. These counts
include firmware variants packaged together for board families; they are not
counts of physical Chromebook models or independently validated firmware
targets. 120 recovery updater packages had no EC record discoverable by the
current extractor. That says only what these updater packages exposed to this
scan.

The [metadata-only firmware index](all-board-recovery-firmware-index.json)
records the source recovery and updater hashes, package member name, variant
board name, kind, byte length, and firmware hash. It deliberately omits local
file paths. The actual recovery images and extracted firmware remain in
ignored local `images/` directories. The index can be regenerated with:

```powershell
.venv-tools/Scripts/python.exe tools/index_recovery_firmware.py `
  logs/all-board-recovery-firmware.json `
  --output docs/all-board-recovery-firmware-index.json
```

## Current CrOS-Box profile examples

| Recovery catalog board | Firmware variant | Kind | Bytes | SHA-256 |
| --- | --- | --- | ---: | --- |
| Eve | eve | AP | 16,777,216 | `c0b59a24a80ea6c2b7eb387632fd80f959ffe9bbbbc8a50e48375d648fda2e32` |
| Link | link | AP | 8,388,608 | `3867f2efe74abf5b252885955cc8f62e877085bc07d65f7545e4872cf3c05c90` |
| Link | link | EC | 260,096 | `0fea2ea546fefcb00ff5ee016ece09da8861a16086c3da7371dc50928d4c435a` |
| Hatch | hatch | AP | 33,554,432 | `f256edae02e71454d4a976c18c8f75a353453ad8ef1de0d37eb1fc56c5b501fd` |
| Zork | gumboz | AP | 16,777,216 | `84af3e24d8220155ff398c5227f5fea9f934060f314df8c8210b5574fa5186ec` |
| Grunt | grunt | AP | 16,777,216 | `12bb51df969ac05853ec70e5793ca1cb7b67a1b4a9228c845fb55f37d8738ec4` |
| Guybrush | guybrush | AP | 16,777,216 | `484bab1d547e91b9cc148979845d0689d64564b0b300f7ef4e0e874f4b79ac54` |

These hashes identify bytes from those updater packages; they do not establish
that the extracted images are directly flashable, compatible with CrOS-Box's
current firmware model, or sufficient to reproduce board security. Do not
combine firmware variants across board names based only on shared platform
families. Firmware execution, reset behavior, security state, and matching
hardware revisions remain separate validation tasks.

The extraction tool (`tools/extract_recovery_firmware.py`) reads recovery
filesystem members without executing updater code or modifying the recovery
image. The indexer validates hashes and record uniqueness, and does not read or
publish firmware payload bytes.

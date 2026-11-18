# Original firmware stage inventory

Implement a read-only, pinned-image FMAP/CBFS inventory, inline under existing
boot/firmware priority. This is evidence for eventual original handoff, not a
replacement stage loader. No CPU/device/guest changes.

Use pinned e6103af7ae serialized CBFS headers and prog_loaders.c. Validate
FMAP region bounds, unique structural map, bounded CBFS file metadata and
stage lengths. Record stored-byte hashes, load/entry fields, compression and
memory sizes for COREBOOT/FW_MAIN_A/FW_MAIN_B. Include malformed synthetic
inputs and untouched original-ROM regression coverage. Add to Windows suite,
review, run full suite and preserve the generated inventory in evidence.

Do not infer firmware selection, decompression, relocation or signature checks
from inventory. Existing original firmware still stops at ASF01.

Completed inventory and malformed-input coverage. Static review found no
blocking parser defects; retained historical SMBus suite log as requested.
Full Windows suite passed: logs/native-suite-firmware-stage-inventory.log.
This completes the inventory task only; original firmware boot is incomplete.

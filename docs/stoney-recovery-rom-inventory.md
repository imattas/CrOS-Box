# Recovery AP option-ROM inventory for Stoney

The preserved recovery updater bundles include AP firmware for the Grunt
family's individual products. `tools/extract_recovery_amd_roms.py` checks each
AP dump against `images/recovery-firmware/manifest.json`, walks its PCI option
ROM headers, validates the PCIR record, image bounds, ROM length, and ROM byte
checksum, then extracts unmodified AMD option ROMs under the ignored
`images/recovery-firmware/<board>/` directory. The JSON inventory is written to
the ignored `logs/recovery-amd-rom-inventory.json` file.

The current scan checked 544 AP firmware dumps and extracted 45 board/hash
groups. It found AMD PCIR IDs `1002:15d8` (17 board dumps), `1002:15dd` (17),
and `1002:98e0` (11). It found no `1002:98e4` PCIR option ROM. In particular,
the official Grunt AP dump contains three byte-identical 65,024-byte copies of
ROM SHA-256
`4653b8bda2ba66be226043d392c99ce598303fe612d112254f118fd65e5a5dcc`; the
official Liara AP dump contains three copies of a different 65,024-byte ROM,
SHA-256 `395935110663d4608b84806f3d0adde946a61b6da7bf68efb71b73aeb8d171f3`.
Both ROMs identify internally as `1002:98e0`.

## What the ID difference means

The internal PCIR device ID is not the same field as the device ID in a VFCT
image record. Coreboot's public `pci_rom.c` populates the VFCT record's
`VendorID` and `DeviceID` from the enumerated PCI device, and copies the option
ROM bytes as a separate payload. Thus a ROM whose PCIR header says `98e0` can
be carried by a VFCT record keyed to a PCI endpoint that reports `98e4`; the
PCIR mismatch alone does not disqualify the ROM. The same source sets the
record's bus/device/function from the PCI topology.

A public Linux hardware report identifies a Google Liara rev6 system with
Stoney `1002:98e4` at `00:01.0`. Combined with the Liara AP dump, this makes its
unmodified ROM a **candidate** for a Liara-shaped VFCT record. It does not
recover the original machine's VFCT bytes or establish every firmware version
and board revision. The extraction and source code support constructing a
source-shaped test table; they do not prove that the table is byte-identical to
physical firmware.

## Remaining guest boundary

The pinned Grunt kernel's AMDGPU PCI table matches Stoney `1002:98e4`, not
`1002:98e0`. The virtual Grunt probe still stops earlier, at the raw
`ATI_REV_ID_FUSE_MACRO` read (`0xc0014044`, bits 12:9). A VFCT record cannot
resolve that access because the guest requests the fuse value before BIOS
loading. No register value is inferred here.

CrOS-Box now has an opt-in VFCT builder using the published coreboot layout,
the reported Liara PCI BDF/ID, and a caller-supplied, unmodified option ROM.
It validates the ROM image size, PCIR structure, vendor, and checksum, writes a
generated VFCT table at `0xE0000`, and adds it to the existing ACPI RSDT. The
API and RSDT append path have regression tests for malformed and boundary
inputs. This is a source-shaped generated table, not a recovered physical
VFCT. The guest effect remains unclaimed: Grunt still reaches the preceding
fuse boundary before it requests VBIOS data.

## Reproduction

```powershell
.venv-tools/Scripts/python.exe tools/extract_recovery_amd_roms.py
```

The broader [cros.download recovery catalog](https://cros.download/recovery)
lists board-specific recovery versions and links to Google-hosted downloads.
The catalog is unofficial; downloaded image bytes are treated as inputs and
are not committed to the repository.

## MrChromebox Stoney RW_LEGACY payload check

The current MrChromebox `sources.sh` names `rwl_altfw_stoney` as
`rwl_altfw-str-mrchromebox_20260927.bin` under its RW_LEGACY download root.
The downloaded 7,733,248-byte artifact had SHA-256
`437ecc0e0494b604a855b30fa8715a06a1ba695c2a3bc950e2fa4b24bf7cad09`.
Its CBFS listing contains `altfw/edk2` and an `altfw/list` manifest whose
entries identify only the EDK2 UEFI bootloader. A read-only scan of the full
artifact found no structurally valid, checksum-valid PCI option ROM. This
does not establish whether the EDK2 payload has any UEFI graphics support; it
only means this RW_LEGACY file did not provide a legacy VBIOS candidate for
the Grunt VFCT experiment. It is a third-party alternative-boot payload, not
Grunt's original Google firmware.

The script source and filename are published in [MrChromebox `sources.sh`](https://raw.githubusercontent.com/MrChromebox/scripts/main/sources.sh).
The source declares a separate Stoney RW_LEGACY file and separate
HSW/BDW-only headless VBIOS filename. Do not treat the latter as Stoney GPU
evidence. The binary remains a local, ignored research input and is not
committed.

The tool writes only ignored extraction artifacts and refuses AP firmware whose
hash differs from the recovery manifest. It does not run firmware or modify
ChromeOS partitions.

Sources:

* [Coreboot VFCT image structure](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e38441355c294085084231d469b1026456f16333/src/include/acpi/acpi.h)
* [Coreboot VFCT creation from the PCI endpoint and option ROM](https://github.com/coreboot/coreboot/blob/main/src/device/pci_rom.c)
* [Public Liara rev6 hardware report](https://forums.linuxmint.com/viewtopic.php?t=375953)
* [Board and recovery-image catalog](https://cros.download/recovery)
* Pinned guest PCI table: `downloads/zork-kernel-amdgpu_drv.c`

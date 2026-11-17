# Gumboz firmware contract and evidence

This is partial firmware-interface compatibility on native Windows WHP. The
current boot path directly loads a kernel; it does not execute Chromebook
firmware, enforce Verified Boot signatures, or provide a TPM.

## Board-specific derivation

The untouched zork 16805.36.0 recovery image includes a firmware updater ZIP.
Its `images/ap-gumboz.ro-13434-771-0.rw-13434-771-0.bin` contains three matching
CBFS `config` records identifying `CONFIG_BOARD_GOOGLE_GUMBOZ=y` and coreboot
revision `e6103af7ae`. The extracted AP SHA-256 is
`84af3e24d8220155ff398c5227f5fea9f934060f314df8c8210b5574fa5186ec`.
The corresponding EC SHA-256 is
`b17c272bf0c90c99fa9a557012add76b66e5c55edf35cee68081852168bac431`.
These are package components, not a claim that a complete personalized flash
image has been assembled or successfully booted.

At that exact revision:

- [Zork Kconfig](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/mainboard/google/zork/Kconfig)
  selects the Cr50 I2C TPM and sets `VBOOT_VBNV_OFFSET=0x2a`.
- [Picasso Kconfig](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/picasso/Kconfig)
  selects CMOS-backed VBNV with flash backup.
- [VBNV layout](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/security/vboot/vbnv_layout.h)
  defines a 16-byte block. Linux `/dev/nvram` excludes the first 14 RTC bytes,
  so this corresponds to physical CMOS bytes 56 through 71.

The VM now exposes ACPI VBNV with that offset and length, plus a VDAT package
containing the legacy vboot shared-data header. VDAT sets the developer switch
flag and leaves kernel-key verification clear; it does not claim successful
firmware selection, TPM versions, or executed vboot2 firmware. This synthesized
header is an interface compatibility scaffold, not output from actual vboot.
Flash backup and CMOS power-loss recovery remain unimplemented.

## Persistence and TPM semantics

`--nvram FILE` exclusively opens a versioned 144-byte host-side state file:
16-byte `CrOSBox-NVRAM-1` header followed by 128 CMOS bytes. Invalid existing
files are rejected without modification. Guest writes to writable CMOS bytes
are persisted before the I/O completes. RTC century byte 0x32 remains separate.
Without this option CMOS is volatile. Persistence is byte-level, not a
transaction across an entire guest vboot block; interrupted writes can leave a
bad guest CRC, which must be handled by real vboot initialization.

`python vmm/tests/test_nvram_guest.py` runs Google's original `crossystem`:

1. Set `clear_tpm_owner_request=1` and verify success/readback.
2. End that VM and launch a fresh VM with the same state file.
3. Read `clear_tpm_owner_request=1` and `clear_tpm_owner_done=0`.

This proves persistent request storage through a VM power cycle. It is **not**
a firmware reboot processing the request. There is no TPM device yet; no clear
is performed and the VM never fabricates the completion bit. TPM implementation
must retain ownership, authorization and NV state and actually execute the clear
before firmware consumes the request and signals completion.

## Installation and security claims

The installer uses the unchanged recovery kernel and original installer/tools
in a read-only source chroot. The separate target and its `.nvram` file are
writable. `/run/lock` must exist for the original crossystem lock file.
`--target_bios secure` alone did not satisfy this image's postinst binary.
The experimental recovery command line also supplies `cros_secure=1`, the native
ChromeOS BIOS-path selector used by postinst. This is an explicitly supplied
compatibility parameter; it is **not evidence of signature verification**.
VDAT does not mark the kernel key as verified.

The final attempt completes OS copying and dm-verity setup, then fails real SPI
flash discovery in the firmware updater; postinst rolls back the GPT settings.
Diagnostic direct boot of the installed KERN-A nevertheless mounts the original
verity root and runs `/sbin/init`, then stops at missing TPM support. See
`platform-evidence.md`. No failed firmware operation has been replaced with a
success response.

Keep these claims independent:

| Claim | Current evidence |
| --- | --- |
| Firmware-interface compatibility | Partial: original crosid and crossystem tests |
| Persistent TPM-clear request | Tested across separate VM launches |
| TPM clear lifecycle | Not implemented |
| Firmware reset-vector boot | Not implemented |
| Verified Boot signature enforcement | Not implemented |
| Hardware-backed TPM security/attestation | Not provided |

## Remaining priorities

P0 installation: implement the board's persistent SPI flash and chipset discovery
so the original firmware updater can inspect/write real virtual flash; retain
the updater's actual errors and GPT rollback behavior. Also correct recovery
runtime STATE writability without altering the source image. The upstream
[flashrom chipset code](https://chromium.googlesource.com/chromiumos/third_party/flashrom/+/HEAD/sb600spi.c)
discovers AMD LPC 1022:790e and SMBus 1022:790b, then chooses a controller protocol
from the SMBus revision. Matching the actual Gumboz revision and SPI model is
required before implementation; presenting IDs alone would be insufficient.

P0 boot: preserve installed KERN-A/ROOT-A and their dm-verity configuration;
implement slot selection and consistent boot-mode/selected-kernel interfaces.
The existing direct-loader diagnostic does not satisfy that full requirement.

P1 startup: the first demonstrated fatal userspace failure is absent TPM support
for encrypted state. Cr50/I2C compatibility needs persistent TPM operations and
clear lifecycle, followed by graphics/input/display, networking and EC/power
behavior. No AMD GPU emulation or passthrough is currently provided.

P2 stock-equivalent boot: execute firmware verification with trust anchors and
rollback state, then validate updates, suspend/resume and recovery. Software TPM
functionality must remain distinct from physical-chip host-resistance claims.

## Reproduction

Build with `powershell -File vmm/build-windows.ps1`, run
`python vmm/tests/test_nvram_guest.py`, and inspect `logs/nvram-write.log` and
`logs/nvram-read.log`. Extract board artifacts with
`.venv-tools/Scripts/python.exe vmm/tools/extract_board_firmware.py`.
That helper requires dissect.extfs/dissect.util and never runs the updater.
Run `python vmm/tools/record_evidence.py` after experiments to hash source image,
kernels, firmware artifacts, executable, AML and logs into
`logs/reproducibility.json`, with board/version, boot arguments and device map.
This manifest describes the working tree, including uncommitted changes; retain
the corresponding source checkout with the report.

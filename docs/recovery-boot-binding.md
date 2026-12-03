# Recovery kernel and ROOT-A binding audit

## What the source says

The original recovery flow does not require the recovery KERN-A command line to
contain the full `dm=` table. ChromiumOS `recovery/init` locates ROOT-A using
the booted recovery kernel's `kern_guid`, reads KERN-B from GPT entry 4,
checks its full-partition hash against KERN-A's `kern_b_hash`, and extracts the
`dm=` table from KERN-B. It substitutes the recovery
KERN-A GUID for `%U`, then creates the dm-verity root. The source explicitly
selects ROOT-A during recovery. See Google's [`recovery/init`](https://chromium.googlesource.com/chromiumos/platform/initramfs/+/refs/heads/master/recovery/init)
and [`recovery/recovery_init.sh`](https://chromium.googlesource.com/chromiumos/platform/initramfs/+/refs/heads/main/recovery/recovery_init.sh).

The current signing script selects SHA-1 when the existing `kern_b_hash` is
shorter than 64 hexadecimal characters, and SHA-256 otherwise. This matches
the observed Link recovery image's 40-character SHA-1 digest and the newer
images' 64-character SHA-256 hashes; see ChromiumOS
[`sign_official_build.sh`](https://chromium.googlesource.com/chromiumos/platform/vboot_reference/+/HEAD/scripts/image_signing/sign_official_build.sh).

This corrects the earlier assessment that KERN-A's missing inline `dm=` made
the recovery root mapping unknown. It is still a blocker for a standalone
direct-kernel loader that expects all root parameters on the loaded KERN-A
command line. The source-backed recovery path gets them from KERN-B.

## Read-only implementation

`tools/inspect_recovery_boot_binding.py` validates both GPT copies and audits
the source-defined chain without modifying the image. It checks:

* KERN-A's `kern_b_hash` against the complete KERN-B partition (SHA-1 for the
  legacy Link image and SHA-256 for the newer images).
* KERN-B's `dm=` table format, digest size, salt, relative
  `PARTUUID=%U/PARTNROFF=1` references, and that the payload count and
  hash-tree start fall within ROOT-A.
* The reference resolution from recovery KERN-A to the immediately following
  ROOT-A partition.
* Any `cros_part_hash` values present in KERN-A.

The audit passed for all 12 preserved raw recovery images listed below. The
table records metadata consistency only; it does not verify the vboot
signature, calculate the complete hashtree extent, recompute a dm-verity tree,
execute recovery firmware, run the installer, or establish a successful guest
boot.

| Board/profile | Image | KERN-A → KERN-B hash | dm-verity hash | Payload sectors | ROOT-A sectors | Extra KERN-A partition-hash entries |
| --- | --- | --- | --- | ---: | ---: | ---: |
| Link | `chromeos_10895.78.0_link_recovery_stable-channel_mp-v5.bin` | SHA-1 | SHA-1 | 2,539,520 | 2,641,920 | 0 |
| Coral | `chromeos_15886.44.0_coral_recovery_stable-channel_mp-v23.bin` | SHA-256 | SHA-256 | 4,077,568 | 4,194,304 | 0 |
| Eve | `chromeos_15886.44.0_eve_recovery_stable-channel_mp-v5.bin` | SHA-256 | SHA-256 | 5,324,800 | 8,388,608 | 0 |
| Soraka | `chromeos_16463.45.0_soraka_recovery_beta-channel_SorakaMPKeys-v7.bin` | SHA-256 | BLAKE2b-256 | 6,144,000 | 8,388,608 | 0 |
| Coral | `chromeos_16700.70.0_coral_recovery_lts-channel_CoralMPKeys-v28.bin` | SHA-256 | SHA-256 | 4,077,568 | 4,194,304 | 0 |
| Gumboz/Zork | `chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin` | SHA-256 | SHA-256 | 6,144,000 | 8,388,608 | 0 |
| Brya | `chromeos_16836.32.0_brya_recovery_stable-channel_BryaMPKeys-v23.bin` | SHA-256 | SHA-256 | 6,963,200 | 7,577,600 | 2 |
| Hatch | `chromeos_16836.33.0_hatch_recovery_stable-channel_HatchMPKeys-v14.bin` | SHA-256 | BLAKE2b-256 | 6,144,000 | 8,388,608 | 0 |
| Brask | `chromeos_16883.10.0_brask_recovery_beta-channel_BraskMPKeys-v37.bin` | SHA-256 | SHA-256 | 6,963,200 | 7,577,600 | 2 |
| Coral | `chromeos_16883.10.0_coral_recovery_beta-channel_CoralMPKeys-v28.bin` | SHA-256 | SHA-256 | 4,077,568 | 4,194,304 | 0 |
| Grunt | `chromeos_16883.10.0_grunt_recovery_beta-channel_GruntMPKeys-v14.bin` | SHA-256 | BLAKE2b-256 | 5,324,800 | 8,388,608 | 0 |
| Rammus | `chromeos_16883.10.0_rammus_recovery_beta-channel_RammusMPKeys-v10.bin` | SHA-256 | BLAKE2b-256 | 5,324,800 | 8,388,608 | 0 |

The audit does not mean all twelve board profiles are guest-compatible. It
only establishes that the recovery image contains a ROOT-A verity mapping
whose payload count and hashtree start fall within ROOT-A, with the
KERN-A-to-KERN-B hash binding intact. KERN-B metadata is
part of the signed KERN-A contract only when the separate KERN-A signature
check succeeds under the matching AP recovery key. The full hashtree extent
remains unverified.
For example, it does not resolve Gumboz STRAP0, Hatch DFSM, board-specific
firmware behavior, early display-driver availability, or renderer support.

Run the focused audit and regression with:

```powershell
.venv-tools/Scripts/python.exe tests/test_recovery_boot_binding.py
.venv-tools/Scripts/python.exe tools/inspect_recovery_boot_binding.py images/<recovery-image>.bin
```

Do not use a recovery image as an ordinary installed-system boot target. Its
recovery userspace runs installer and TPM lifecycle operations; the metadata
audit is intentionally read-only.

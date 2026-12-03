# Reven recovery UEFI chain audit

## Result

The official Reven 16868.29.0 recovery image contains a UEFI boot path that
is materially different from CrOS-Box's direct-kernel boot. Its EFI System
Partition contains CrdyShim, a signed CrdyBoot next stage, and a CrdyBoot
kernel verification key. The pinned ChromiumOS source implements a firmware
SecureBoot-variable check, ECDSA verification of CrdyBoot, SBAT checks, and
vboot kernel selection/validation. This gives CrOS-Box a concrete firmware
research target. It does **not** show that CrOS-Box has executed this path or
entered ChromeOS normal mode.

## Image and artifact identity

Image: `chromeos_16868.29.0_reven_recovery_stable-channel_RevenMPKeys-v11.bin`

| Artifact | SHA-256 |
| --- | --- |
| Recovery image | `0bc99ccb10a94f4ce877228d2aa7088b5770ab356ca405285284dff3470db89d` |
| KERN-A partition | `dde121ba09e6e9316b13213aa7b8d9665b7d3c676f51a9f77f557aaf5c383f74` |
| ROOT-A partition | `bf01d7ad8cc65f51de0b16bf706af75f4899e93f26cb876a6dfd9ff3a076c0a5` |
| CrdyShim x64 (`EFI/BOOT/BOOTX64.EFI`) | `695d768119e1757284ab156c43205e1bded13db18d11f59c128888bb34733a8c` |
| CrdyBoot x64 (`EFI/BOOT/CRDYBOOTX64.EFI`) | `f880af0496e014f80ff9fe962fb67730c2792505f22d1ee874de007c24422932` |
| CrdyBoot x64 signature | `8891d02610245e8c86aa369a06eba462159cf8e6fb1902431c0e19ebc6472d33` |
| CrdyBoot embedded `.vbpubk` | 1536 bytes; extracted from the signed EFI image |
| EFI GRUB configuration | `4d1c251b5116b0a7dacc8cae81a05c41c32a936e4472b810453117ca27ca331c` |

The EFI System Partition has x64 and IA32 boot files, paired CrdyBoot
signatures, and `EFI/BOOT/GRUB.CFG`. The GRUB configuration has local A/B
entries and verified A/B entries. The verified entries include the read-only
dm-verity table, ROOT-A-relative partition references, SHA-256 root digest,
and salt. It chooses an A/B default from GPT priority fields. This is static
configuration evidence only; it is not proof that CrdyBoot invokes GRUB or
that these GRUB entries are the active boot path. The original ChromeOS Flex
CrdyBoot source describes CrdyBoot itself as the vboot-based selector and
Linux EFI-stub loader.

## Source and checks

Source was cloned from the public ChromiumOS CrdyBoot repository at
`0484fa5b0c994a0077ef89703a833df9be52f8ad` (2026-10-30):

- [ChromiumOS CrdyBoot repository](https://chromium.googlesource.com/chromiumos/platform/crdyboot/)
- [CrdyBoot README at the pinned revision](https://chromium.googlesource.com/chromiumos/platform/crdyboot/+/0484fa5b0c994a0077ef89703a833df9be52f8ad/README.md)
- [CrdyShim implementation at the pinned revision](https://chromium.googlesource.com/chromiumos/platform/crdyboot/+/0484fa5b0c994a0077ef89703a833df9be52f8ad/crdyshim/src/main.rs)
- [CrdyBoot vboot loader at the pinned revision](https://chromium.googlesource.com/chromiumos/platform/crdyboot/+/0484fa5b0c994a0077ef89703a833df9be52f8ad/crdyboot/src/linux.rs)

CrdyShim reads the global UEFI `SecureBoot` variable. A one-byte value of 1
enables mandatory signature handling; 0 disables it. The source treats missing,
unexpected-length, or invalid values as Secure Boot off. When enabled, it
checks the next-stage signature and SBAT state before launch. In this image,
the embedded official Reven P-256 key verified the DER ECDSA/SHA-256
signature over the raw CrdyBoot x64 PE bytes. The check passed.

CrdyBoot embeds `.vbpubk`; its source calls the vboot kernel loader to select
and validate a kernel partition and launch it through the Linux EFI stub. The
extracted key was passed to CrOS-Box's existing native Windows
`build/vboot-chain-verify.exe` against the extracted KERN-A. Kernel keyblock,
preamble, and body verification passed. This is offline signature evidence;
it did not execute CrdyBoot, inspect live UEFI variables, test A/B selection or
rollback, validate the whole ROOT-A dm-verity tree, or boot ChromeOS.

The existing `tools/inspect_recovery_boot_binding.py` was also tried on this
image and rejected it because this Flex KERN-A lacks the recovery-specific
`kern_b_hash` argument. That tool is not applicable to this image's UEFI/vboot
contract; the rejection is not a kernel-signature failure. The GRUB config's
verity digest is recorded above but the ROOT-A tree was not independently
recomputed in this pass.

## What is and is not established

| Claim | Evidence status |
| --- | --- |
| Signed CrdyShim-to-CrdyBoot link | Host-side ECDSA check passed |
| CrdyBoot embedded key authenticates KERN-A | Existing vboot verifier passed |
| Secure Boot state is actually enabled in a VM | Not tested; no UEFI variable store was exercised |
| CrdyShim and CrdyBoot execute under CrOS-Box | Not tested |
| Correct A/B selection, rollback, and recovery | Not tested |
| Normal-mode Verified Boot handoff | Not demonstrated |
| Original ChromeOS login or Google account sign-in | Not demonstrated |

Reven is labeled ChromeOS Flex. Its packaging is useful for an independently
verifiable UEFI/vboot experiment, but it is not being promoted as a Chromebook
board profile or as evidence that this image meets the original non-Flex
ChromeOS objective.

## Next engineering step

Audit the current Windows CPU/memory/device interfaces against the requirements
in the pinned CrdyBoot source, then implement an isolated UEFI application
loader path capable of invoking the unmodified EFI applications from the
original image. Keep Secure Boot variables, signature enforcement, vboot
selection, rollback, and dm-verity as separately observable gates. Begin with
CrdyShim and the signed CrdyBoot handoff; do not label a boot as normal mode
until those checks execute and ChromeOS itself reports the expected state.

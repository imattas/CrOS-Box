# All-board packaged platform-driver inventory

The same 144 official recovery images were scanned read-only for ROOT-A
`modules.builtin` and `modules.dep`. The complete, metadata-only per-image
result is [all-board-platform-modules.json](all-board-platform-modules.json).
No driver was loaded and no guest was booted by this scan.

The inventory found these commonly relevant driver entries:

| Driver path | Built into ROOT-A kernels | Available as ROOT-A module |
| --- | ---: | ---: |
| `ahci.ko` | 105 | 0 |
| `nvme.ko` | 92 | 0 |
| `virtio_blk.ko` | 0 | 77 |
| `virtio_net.ko` | 0 | 77 |
| `i915.ko` | 103 | 1 |
| `virtio-gpu.ko` | 1 | 55 |
| `amdgpu.ko` | 4 | 1 |
| `tpm_tis.ko` | 133 | 0 |
| `tpm_tis_i2c_cr50.ko` | 28 | 0 |
| `cros_ec_spi.ko` | 119 | 0 |
| `i8042.ko` | 108 | 0 |
| `xhci-pci.ko` | 104 | 0 |

The list describes files declared built-in or packaged as loadable modules in
ROOT-A. It does not show whether a module is in the recovery initramfs, whether
firmware files are available at probe time, whether the guest loads it, or
whether CrOS-Box's device model satisfies the driver. In particular, a
generic TPM or input driver in the image does not identify the board's actual
TPM or controller.

## Profile implications

| Profile/image | Packaged platform evidence | Current interpretation |
| --- | --- | --- |
| Eve 15886.44.0 | Built-in i915, AHCI, NVMe, i8042, TPM-TIS SPI and CrOS EC SPI; VirtIO GPU is modular | Existing Eve guest path is a useful i915 profile, but its independent KBL `ioremap` failure remains. This image is not an early VirtIO-GPU path based on ROOT-A packaging alone. |
| Link 10718.88.2 | Built-in i915, AHCI and i8042; VirtIO block/SCSI are modules | Matches the independent Intel/AHCI track; original Link disk discovery remains unproven. |
| Hatch 16868.29.0 | Built-in i915, AHCI, NVMe, i8042, TPM-TIS Cr50 I2C/SPI and CrOS EC SPI | Confirms driver packaging only; the guest still stops at board-specific DFSM. |
| Soraka 15886.44.0 | Built-in i915, AHCI, NVMe, i8042, TPM-TIS SPI, CrOS EC SPI and ROOT-A Iris renderer | Original guest reaches GVT-g probe, then explicit `GEN8_FUSE2` stop at `0x9120`; ROOT-B mount and renderer use remain unproven. |
| Zork 16868.29.0 | Built-in AMDGPU, NVMe, i8042, TPM-TIS Cr50 I2C/SPI and CrOS EC SPI | Keep Gumboz/Zork separate from other AMD boards; STRAP0 and firmware evidence remain unresolved. |
| Grunt 16667.62.0 | Built-in AMDGPU, NVMe, i8042, TPM-TIS SPI and CrOS EC SPI | A separate AMD candidate with packaged AMDGPU; firmware and exact board identity still need correlation. |
| Reven 16868.29.0 | Built-in VirtIO GPU, AHCI, NVMe, i8042, TPM-TIS SPI and CrOS EC SPI | Strongest static VirtIO match; the image is ChromeOS Flex, and only older Reven has demonstrated display scanout. No login or account sign-in is proven. |
| Nissa / Volteer / Octopus / Dedede 16868.29.0 | Built-in i915, AHCI, NVMe, i8042, TPM-TIS Cr50 and CrOS EC SPI | Useful independent Intel candidates, but topology, renderer matching, firmware and guest behavior remain board-specific. |

The best non-Flex Intel GPU package matches from the graphics scan remain the
older Eve, Kalista-CFM, Nautilus and Soraka images, which package i915 with an
Iris renderer. This does not mean those boards share a compatible GPU
topology. See [the all-board graphics scan](all-board-graphics-scan.md).

## Device-model work order

This audit changes prioritization, not emulated behavior:

1. Preserve the working Zork serial-login baseline and its explicit GPU and
   firmware stops.
2. Keep Link as the AHCI/Intel CPU research profile; its disk driver exists in
   the guest image, but guest enumeration is still pending.
3. Continue Eve/KBL only with exact kernel evidence for its `ioremap` failure.
4. Treat Grunt and each newer Intel board as separate profiles, starting with
   matching PCI identity, firmware, and CPU/platform evidence before reusing
   device models.
5. Keep Reven's successful VirtIO scanout as a Flex-only research result until
   a non-Flex guest with a matching driver, renderer, and normal boot path is
   demonstrated.

The inventory does not establish CPU ISA or CPUID compatibility. ROOT-A
module names such as `kvm-intel` or `kvm-amd` are not a substitute for the
target board's processor identity, microcode, or MSR contract.

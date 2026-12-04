# Guybrush and Skyrim Beta 16883.23 graphics candidates

Read-only scans of the official Google Beta 16883.23.0 recovery images found
two additional AMD graphics candidates. Neither image was booted, and no guest
partition or file was modified. These are static package results, not board
compatibility or GPU-initialization evidence.

| Board | Recovery ZIP SHA-256 | Raw recovery SHA-256 | KERN-A SHA-256 | ROOT-A SHA-256 | Kernel SHA-256 |
| --- | --- | --- | --- | --- | --- |
| Guybrush | `68360a2d53e534533dfed6fc3d4b6b41828adc9778fc9e5e5974e3b8604450cb` | `f0c9ea2cb8f3ff753b26ad4411ee840078d9c976e902e29bac827b1d9ed05242` | `ed01bd9524f755438275db1628359b8b16eb402ffb510825cd0d57e59d04dc20` | `882187ebd297e45abb23c3cc105e3bbd89e3142e2f60c8380eb4920468ee76ea` | `d54051536de5f4e11a20e59d77d3d3b8588f6b60fed89f01a6477721550e2079` |
| Skyrim | `03911b2715d7894bd81c6d64de4c53e3fb841e9388a02e0e7fb7244bb83d8baf` | `c06bf44e77139f11d54cec7990dc2851dcd16590071d49c728da3bac297f4052` | `20636226a543146d744b534b43cabdde379ec22c3337442c5cfb3532a1d16b14` | `481b7fc1cca0a7dafe5c90b670ee0bb8cf946556b247cf64cc28499087163ac0` | `f943f833e7856107daa245f07d98bdefe07a012db9e43afce90f32b0cee7417a` |

Both kernel releases are `6.6.147-09792-gc3031f3e2ec6`. The original
`modules.builtin` metadata lists AMDGPU and UDL, while EVDI is modular. ROOT-A
contains RadeonSI (`radeonsi_dri.so`), Mesa EGL/GLES/GBM, Chrome ANGLE and
Vulkan Radeon libraries. The initramfs scans found no GPU module or GPU
firmware payload (4,827 Guybrush entries; 4,831 Skyrim entries).

The exact 16883.23 kernel ELFs were inspected for their `.builtin_fw` records
using the layout in the matching public kernel source. This is stronger than
inferring firmware from the current overlay profile: the record descriptors
and referenced firmware payload bytes are present in each original kernel.

| Board | Matching firmware records | Referenced firmware bytes | Payload SHA-256 |
| --- | --- | ---: | --- |
| Guybrush | 23 AMDGPU records (Renoir + Green Sardine) | 2,827,848 | `bf7344a6c4baf99fe26a1467ce44329155390f0bfdc5d32612167a5726233df1` |
| Skyrim | 23 AMDGPU records (Yellow Carp + GC 10.3.7) | 4,814,400 | `6111b32dc6bab526e801cec7772e20df091bdbe4bdc0e05e56f51acff6081f39` |

Each image also has one AMD CPU microcode record. Guybrush's matching updater
AP variants contain CBFS option ROM `1002:1638`; Skyrim's contain
`1002:1506`. For all 42 AP CBFS slots across the 14 named variants, the ROM
filename, embedded `CONFIG_VGA_BIOS_ID`, and binary PCIR vendor/device fields
agree. The Guybrush ROM payload is 55,296 bytes (SHA-256
`09433f7d643209f6f98eca68c6b8193f180137a452b04e337b7df9f266981053`); the
Skyrim payload is 44,544 bytes (SHA-256
`c7f67fdae0c47d2ad73322c37e4ee2fdbd6df5aa90e7da27820f68ed7fdef93d`). The
ROMs identify VBIOS target IDs, not a runtime PCI configuration-space
observation. The generic ATOM headers and coreboot defaults do not establish
the retail subsystem ID or silicon revision; those remain unknown.

The package scan's 525 generic AMDGPU firmware requirement strings and zero
exact ROOT-A matches are not ASIC-scoped. The firmware table proves which
payloads the kernel can supply, not which exact GPU PCI identity the running
kernel will enumerate. Built-in driver metadata is still not a recovered
`CONFIG_DRM_AMDGPU` setting. No VM GPU profile was changed and neither guest
was booted. The full logs are under `logs/guybrush-16883.23-current-*`,
`logs/skyrim-16883.23-current-*`, and `logs/guybrush-skyrim-current-*`.

Next gate: establish the exact runtime GPU PCI identity and whether the
original 16883.23 kernel actually binds AMDGPU under the matching AP profile.
The ROM target IDs and embedded firmware table are useful inputs, but are not
runtime enumeration evidence. Only then configure an original-kernel GPU probe
and preserve its first unsupported MMIO access. No `/dev/dri`, frecon, login,
or Google account result is established by this inventory.

Public source references: the [matching kernel's built-in firmware record layout](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/c3031f3e2ec6/drivers/base/firmware_loader/builtin/Makefile), [ATOM firmware header](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/c3031f3e2ec6/drivers/gpu/drm/amd/include/atomfirmware.h), [Guybrush pinned board tree](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/4eb7620365/src/mainboard/google/guybrush/variants/baseboard/devicetree.cb), and [Skyrim pinned board tree](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/5a38bc8283/src/mainboard/google/skyrim/variants/baseboard/devicetree.cb).

The images were downloaded from Google's recovery server:

* [Guybrush Beta 16883.23.0](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.23.0_guybrush_recovery_beta-channel_GuybrushMPKeys-v12.bin.zip)
* [Skyrim Beta 16883.23.0](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.23.0_skyrim_recovery_beta-channel_SkyrimMPKeys-v13.bin.zip)

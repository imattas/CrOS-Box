# Guybrush and Skyrim Beta GPU candidate screen

## Evidence reviewed

This read-only screen uses the local official ChromeOS Beta `16883.23.0`
recovery images and their generated graphics/initramfs inventories. It does
not execute recovery firmware or modify either guest.

| Board image | Recovery SHA-256 | Extracted KERN-A SHA-256 | ROOT-A graphics evidence |
| --- | --- | --- | --- |
| Guybrush | `f0c9ea2cb8f3ff753b26ad4411ee840078d9c976e902e29bac827b1d9ed05242` | `d54051536de5f4e11a20e59d77d3d3b8588f6b60fed89f01a6477721550e2079` | AMDGPU listed in `modules.builtin`; `radeonsi_dri.so` present |
| Skyrim | `c06bf44e77139f11d54cec7990dc2851dcd16590071d49c728da3bac297f4052` | `f943f833e7856107daa245f07d98bdefe07a012db9e43afce90f32b0cee7417` | AMDGPU listed in `modules.builtin`; `radeonsi_dri.so` present |

Inventory records are in `logs/guybrush-16883.23-current-graphics.json`,
`logs/guybrush-16883.23-current-initramfs.json`,
`logs/guybrush-16883.23-current-amdgpu-firmware.json`, and the matching
`skyrim-16883.23-current-*.json` files. They report no GPU module or firmware
paths in the extracted initramfs. Separately, ELF inspection of these exact
KERN-A images found 23 embedded `.builtin_fw` AMDGPU payload records: 2,827,848
bytes for Guybrush and 4,814,400 bytes for Skyrim. The 525 strings in the
firmware audit are generic driver requirements, and zero of those strings
match ROOT-A firmware paths. They are not evidence that the kernel lacks
firmware: some payloads are embedded in KERN-A. The embedded records also do
not establish which payload a particular GPU requests or that every required
component is present for a specific runtime device.

Google's public device list associates Guybrush with the Cezanne/Barcelo
platform and Skyrim with Mendocino. Those names establish different platform
families, not the exact PCI ID, revision, fuse configuration, or display
topology of a given board SKU. Each recovery family also packages multiple AP
firmware variants. The local AP variants are from `16868.29.0`, not a
matching `16883.23.0` AP build, so they are not treated as paired Beta
firmware evidence.

Source: [ChromiumOS device developer information](https://www.chromium.org/chromium-os/developer-information-for-chrome-os-devices/).

## Profile decision

Neither image currently supports a safe guest-visible AMD GPU identity
contract. The built-in AMDGPU driver and Mesa RadeonSI renderer make both
useful **userspace compatibility candidates**, but no reviewed source
or physical trace establishes the PCI vendor/device/revision tuple for the
targeted SKU. The broad `radeonsi` file and the presence of generic AMDGPU
firmware requirements cannot identify the hardware. Do not derive an ID from
the ROM, AP image, or driver support table alone.

The embedded firmware inventory does not establish the exact runtime GPU
identity or which subset of payloads is required for initialization. As a
result, no PCI model or guest probe should be enabled for either board by
assigning a plausible AMD ID. A direct-boot attempt could be considered only
as an observation run with no synthetic AMD GPU attached; it would not
validate GPU initialization.

## Next evidence needed

For either board, first obtain an authoritative board/SKU-to-PCI identity
mapping or a reproducible read-only PCI trace from matching hardware. Then
establish the exact firmware requests and whether those blobs are available
from the unmodified guest's supported early/root paths. Only after those are
known should a narrowly scoped PCI identity profile and guest-integration
test be added.

This screen demonstrates package contents and identifies the remaining
evidence boundary. It does not demonstrate AMDGPU probe, DRM/KMS availability,
frecon monitor detection, renderer operation, or graphical login.

# Soraka unchanged-kernel i915 probe

## Result

The original Soraka 15886.44.0 KERN-B reached the original i915 probe under
WHP. The guest identified CrOS-Box's virtual `8086:591e` device as an Intel
GVT-g virtual GPU, then attempted a read of `GEN8_FUSE2` at BAR0+`0x9120`.
CrOS-Box rejected that access explicitly. No value was returned, no NVMe
command was issued, and ROOT-B did not mount.

This is guest integration evidence for the Kaby Lake i915 path, not a complete
Soraka platform result. The emulator still publishes Gumboz SMBIOS identity,
and the advertised GPU is the experimental GVT-g profile rather than a
validated physical Soraka GPU. Soraka is listed by ChromiumOS as the HP
Chromebook x2, board `soraka`, baseboard `poppy`, platform `Kabylake-Y`.
See the [official ChromeOS device list](https://www.chromium.org/chromium-os/developer-information-for-chrome-os-devices/).

## Image and package evidence

The scanned stable image is distinct from the 16463.45.0 beta image discussed
in the older downloaded-board report. This stable image has built-in i915 and
contains `/usr/lib64/dri/iris_dri.so` in ROOT-A. The earlier “no standalone DRI
renderer” result applies to the beta image only.

| Artifact | SHA-256 |
| --- | --- |
| Recovery image 15886.44.0 | `fbcd9343d3052852796647c414458e302c67339aaf5d8687f69c458ca9e45f5b` |
| Soraka AP updater firmware | `8b2b087be8b7696260b541c24906bf1fcf1f8579aee6e17cfd7bb8f9e320694f` |
| KERN-A partition | `28be3b58168ad5f0a4e27203f21fa4014bfb8cc9f7eb482187ae72fc4c4e6989` |
| KERN-B partition | `6fadf0bd94d90efbee12919e27bb9f3bd89c0ac2bacab3c8837b300393a814f6` |
| Extracted KERN-B kernel | `add421866df8c50263ddbd3370d24d482ffb11097373970cc5087f27955fd02e` |
| Explicit-stop guest log | `165097e33868d92145690a8c6c6d9fab1a977ea496547d5667bb4d76f18ea534` |

The matching firmware updater's GBB root key authenticated `VBLOCK_A`,
`FW_MAIN_A`, and the Soraka KERN-B partition in the native vboot verifier.
The KERN-A recovery partition also passed the AP GBB recovery-key check, and
KERN-A's signed `kern_b_hash` matches the full KERN-B partition hash. These are
offline signature and binding checks. The extracted AP firmware was not
authenticated by a hardware root, and no firmware executed.

## Guest run

KERN-B's original command line was extracted from the signed kernel and its
`%U` placeholder was replaced with the KERN-B GPT GUID. The only additional
arguments enabled serial capture and stable diagnostics: `console=ttyS0,115200`,
`earlyprintk=serial,ttyS0,115200,keep`, `nokaslr`, `noapic`, and `pci=conf1`.
The recovery image was attached read-only; no writable target was supplied.

The guest reported Linux `5.4.275-22664-gca5ac6161115`, enumerated the GPU,
and logged:

```text
i915 0000:00:02.0: [drm] Virtual GPU for Intel GVT-g detected.
KBL GPU MMIO read GPA=0xd0009120 size=4 value=0x0 unsupported
MMIO emulation failed at GPA 0xd0009120
NVMe: 0 commands, 0 reads
```

The `--kbl-gpu-probe` profile preserved the stop. A separate exploratory run
used `--kbl-gpu-eve-inferred`, which supplies Eve-inferred topology values.
Those values are not established for Soraka; that run is excluded from this
result and must not be used to claim Soraka initialization progress.

## Next Soraka boundary

The exact Soraka Kaby Lake fuse/topology value needed for `GEN8_FUSE2` at
`0x9120` is still unknown. Keep the stop until Soraka- or Poppy-matched source
or hardware evidence establishes it. The run did not reach root mounting, a
usable DRM device, `frecon`, scanout, or login. The bundled Iris renderer is
promising package evidence, not proof that it can render with the experimental
GVT-g device.

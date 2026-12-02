# Eve 16883.10.0 graphics candidate audit

This audit uses the original Google Eve recovery image listed by
[cros.download](https://cros.download/recovery/eve). That site is an unofficial
catalogue; its recovery links point to Google's download servers. The downloaded
archive was:

`chromeos_16883.10.0_eve_recovery_beta-channel_EveMPKeys-v11.bin.zip`

Direct Google URL:

`https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.10.0_eve_recovery_beta-channel_EveMPKeys-v11.bin.zip`

| Artifact | SHA-256 |
| --- | --- |
| Recovery ZIP | `493d80f436cd4c6b03de69f1ac1bb770bbc11de4706eae76d6e7350ebca1c5e0` |
| Unpacked recovery image | `aa62df211b5f8b6bcd9aa6cd6d96b0d7a17cfb6ec41fa79d70af1c2332223913` |
| Extracted KERN-B kernel | `f4ea3f88f33452e6614a29aa32c95682275ebad658529bd79e7c3733649e4a7f` |
| Guest trace | `e1e7c7f8154d62ac1e902fbd2b61ac4aba2791a45e2192af88fd00e5f5000dea` |

## Static image findings

The matching KERN-B command line contains the original dm-verity root
parameters. ROOT-A's `/lib/modules/6.6.147-09792-gc3031f3e2ec6/modules.builtin`
and embedded kernel config show `CONFIG_DRM_I915=y` and `CONFIG_DRM_UDL=y`;
`CONFIG_DRM_VIRTIO_GPU`, `CONFIG_DRM_SIMPLEDRM`, and `CONFIG_DRM_FBDEV_EMULATION`
are disabled. The module indexes contain no `virtio_gpu` driver payload.

ROOT-A has the matching Intel userspace renderer: `/usr/lib64/libgallium_dri.so`
exports `__driDriverGetExtensions_iris`. It also includes Skylake i915 firmware
files, including `skl_guc_69.0.3.bin` and `skl_dmc_ver1_23.bin`. These are
coherent Eve/Kaby Lake software components; they do not prove that CrOS-Box
implements the GPU contract.

This image is therefore not a better VirtIO candidate. Its useful route is
original i915 with the matching Iris renderer. The local `tools/inspect_virtio_image.py`
can reproduce the kernel/module inventory after extracting the ZIP's single
`.bin` member. The ROOT-A path/export scan used for the Mesa result was read-only.

## Original guest trace

The original KERN-B kernel and matching ROOT-A image were run with the existing
opt-in inferred Eve/Kaby Lake PCI profile. No guest files were changed. i915
discovered `00:02.0` as `8086:591e`, enabled its memory BAR, and then attempted
a 32-bit read at BAR0+`0xA188`. CrOS-Box stopped explicitly there, before DRM
registration. No `/dev/dri`, frecon monitor, rendering, or graphical-login
result is established by this run.

The i915 register header identifies `0xA188` as `FORCEWAKE_MT`; Intel's Gen9
forcewake table pairs the request with acknowledgement at `0x130044`. The table
documents writing the request and polling the acknowledgement, but does not by
itself establish the value returned by this guest's initial read. The explicit
stop remains until read semantics and their applicable Kaby Lake behavior are
verified. See the existing [forcewake evidence](gen9-forcewake-contract.md).

The full native Windows suite passed on 2026-12-02, including both preserved
ChromeOS serial-login paths and the existing Eve/KBL GPU checks. Those baseline
tests do not exercise the newer 16883 image or promote this trace into an i915
initialization result.

## Download and firmware-script distinction

The repository's `tools/extract_recovery_firmware.py` extracts AP/EC payloads
from preserved Google recovery images without running the updater;
`tools/extract_recovery_amd_roms.py` scans manifested AP payloads for checked
AMD PCI option ROMs. The MrChromebox repository's
[`download-fullrom.sh`](https://github.com/MrChromebox/scripts/blob/main/download-fullrom.sh)
downloads MrChromebox Full ROM firmware from its own CDN. Those replacement
firmware images are distinct from Google's recovery images and are not needed
for this stock-guest graphics investigation. Its
[`update_db_from_recovery.py`](https://github.com/MrChromebox/scripts/blob/main/update_db_from_recovery.py)
downloads recovery configuration metadata for the device database; it is not a
ChromeOS recovery-image or GPU-ROM extractor.

## Next dependency

Establish the documented 32-bit read behavior for `FORCEWAKE_MT` on the matching
Kaby Lake generation, then add a focused component test before connecting any
read response to the guest path. Preserve the current stop if authoritative
evidence does not settle the read value. Even after that boundary is resolved,
the existing Kaby Lake topology, reset, GGTT, display, rendering, and desktop
gates remain separate.

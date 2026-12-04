# Coral Beta 16883.10 graphics package audit

This is a read-only package audit of the official Google recovery image
`chromeos_16883.10.0_coral_recovery_beta-channel_CoralMPKeys-v28.bin`.
It does not boot the guest or claim a usable graphics profile.

## Verified artifact contents

`tools/inventory_online_graphics.py` reported:

| Item | Result |
| --- | --- |
| Recovery image SHA-256 | `08bf9e46905f30fd7066e4c34e47a923d395ac6dd043fc14b189bd69646e4da6` |
| Kernel release | `5.10.262-26501-g1588f1800042` |
| Extracted kernel SHA-256 | `0833f6c29959470f0832463befc5d31b3ac43189bb7e815e621fb5870213711b` |
| ROOT-A SHA-256 | `6985dbf22c2739523d590340ed49d577fed11c77a21b1b43130e6f9a1e8884e2` |
| i915 | Listed as built into the kernel in ROOT-A `modules.builtin` |
| Early DRM | Not proven; embedded-initramfs inventory is a separate check |
| ROOT-A Mesa DRI renderer | No matching `i965_dri.so`, `iris_dri.so`, `crocus_dri.so`, or `virtio_gpu_dri.so` found |
| Other graphics userspace | Chrome EGL/GLES, minigbm/libgbm, and `libvirglrenderer.so` found |
| GPU command line | `drm.trace=0x106`, `i915.modeset=1` |

The complete generated JSON is `logs/coral-16883.10-current-graphics-inventory.json`
and is ignored as a local artifact. This scan confirms the package contents at
the searched paths; it does not prove which renderer Chrome selects or whether
an alternative backend is available elsewhere in the image.

## Candidate comparison and decision

The older Coral Stable 15886.44.0 scan records built-in i915, the `i965_dri.so`
renderer, and BXT-named i915 firmware in ROOT-A. Its KERN-A signature and
KERN-A/KERN-B/ROOT-A binding have separate audits. However, Coral recovery
images cover several hardware profiles. The Santa identity audit does not
establish the exact CPU SKU, PCI device/subsystem IDs, or matching board
topology, and has `profile_eligible: false`; no Santa guest boot was attempted.

The newer Coral Beta 16883.10.0 has the newer kernel but no matched DRI renderer
in the recorded scan. Therefore it does not currently meet the combined
requirement of a newer original image, a proven matching i915 profile, and a
packaged i915 renderer. Do not invent a PCI identity or start guest integration
until a product-specific identity is sourced.

Reven 16868.29.0 remains the strongest observed original guest display path:
its image contains built-in VirtIO GPU and `virtio_gpu_dri.so`, and its original
kernel/frecon already produced host scanout. It is ChromeOS Flex, and the
existing run did not reach login. Keep it separate from non-Flex Chromebook
profiles and from normal-mode Verified Boot claims.

## Next evidence step

For a non-Flex path, first establish a concrete Coral product/profile identity
from authoritative product-specific evidence, then inspect the exact kernel
driver matching and complete userspace renderer closure for that same image.
Until both match, keep Coral at static-audit status. For the near-term desktop
investigation, continue the already observed Reven userspace/renderer and
firmware-mode analysis without claiming Chromebook support.

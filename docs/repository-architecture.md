# CrOS-Box repository architecture

CrOS-Box supports several Chromebook board profiles and multiple execution
backends. Board manifests under `boards/` describe board-specific composition;
device directories under `devices/` describe reusable model ownership; and
`firmware/` separates the interpreter, vboot state, and Verified Boot work.

## Compatibility build root

The current native Windows build is intentionally kept under `vmm/`. Its
`src/`, `include/`, and `tests/` paths are referenced by many explicit Clang
commands and are the reproducible compatibility root. The new ownership
directories index those implementations rather than duplicating or moving them
without a per-device build migration. A source family may move only when its
focused test command and the full Windows suite both pass.

## Evidence statuses

Manifests use `implemented`, `component-tested`, `guest-integrated`,
`evidence-blocked`, or `unsupported`. A component-tested device is not a
claim of guest initialization, and guest integration is not a claim of a
graphical desktop.

Generated images, downloaded firmware, temporary logs, and build outputs stay
in their existing ignored locations and are not owned by source directories.

For Eve specifically, the board manifest records the independently verified
packaging boundary: `CONFIG_DRM_VIRTIO_GPU=m`, no VirtIO GPU module in the
recovery initramfs, and the module present in ROOT-A. This explains why a
pre-frecon VirtIO load cannot be claimed from the current unmodified image.

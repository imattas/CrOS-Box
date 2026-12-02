# CrOS-Box repository architecture

CrOS-Box supports several Chromebook board profiles and multiple execution
backends. Board manifests under `boards/` describe board-specific composition;
device directories under `devices/` describe reusable model ownership; and
`firmware/` separates the interpreter, vboot state, and Verified Boot work.

## Compatibility build root

The current native Windows build is intentionally kept under `vmm/`. Its
explicit `src/` and `include/` paths remain reproducible compatibility wrappers;
the implementations now live in the ownership directories and are included by
those wrappers. This lets the whole tree move in one pass without silently
changing the existing compiler command graph.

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

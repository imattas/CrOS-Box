# Board profiles

Each board directory contains a machine-readable `board.json`. Board-specific
identities, firmware, ACPI/VBT/VPD provenance, and unsupported contracts belong
here; reusable device behavior belongs under `devices/`.

The ROOT-A identity inventory across the downloaded recovery set is documented
in [all-board-identity.md](../docs/all-board-identity.md). It records stock
FRID/SKU config variants but does not make those values runtime hardware facts.

These manifests are evidence ledgers, not a claim that every listed board is a
bootable or complete profile. In particular, [Nautilus](nautilus/board.json)
records its original kernel reaching the GVT-g probe and stopping at the
unresolved Poppy `GEN8_FUSE2` value; it does not advertise a functional GPU.
[Nami](nami/board.json) records the original kernel's read-only ROOT-A mount
and synthetic VirtIO-net driver bind, while leaving packet delivery and physical
hardware identity unresolved.

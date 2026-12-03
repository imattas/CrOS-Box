# Board profiles

Each board directory contains a machine-readable `board.json`. Board-specific
identities, firmware, ACPI/VBT/VPD provenance, and unsupported contracts belong
here; reusable device behavior belongs under `devices/`.

These manifests are evidence ledgers, not a claim that every listed board is a
bootable or complete profile. In particular, [Nautilus](nautilus/board.json)
records its original kernel reaching the GVT-g probe and stopping at the
unresolved Poppy `GEN8_FUSE2` value; it does not advertise a functional GPU.

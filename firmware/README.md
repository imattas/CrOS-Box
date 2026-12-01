# Firmware layers

`interpreter/` covers CPU/platform execution, `vboot/` covers shared firmware
state and NVRAM contracts, and `verified_boot/` covers signature, rollback, and
kernel-selection work. Unsupported firmware accesses remain explicit stops.

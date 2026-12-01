# Eve EC `FLASH_PROTECT` state contract

The pinned Eve EC source exposes host command `0x0015`, versions 0 and 1. Its
response reports current flags, valid flags, and flags that can still change.
The model in `ec_flash_protect.c` implements only the physical flags returned by
Eve's `flash_physical_get_valid_flags`: `RO_AT_BOOT`, `RO_NOW`, and `ALL_NOW`,
plus GPIO and error reporting. RW and rollback flags are rejected explicitly.

The write-protect input is an explicit constructor argument. The model does not
guess a board's GPIO level from an EC image. `ALL_NOW` can be requested only
when the GPIO is asserted and remains set until the modeled EC reset. The
at-boot RO flag persists across that reset. Unsupported masks and attempts to
change a locked flag fail without changing state.

This matches the source-level writable policy: RO-at-boot is writable while RO
is not currently locked, and all-now is writable only while it is clear and the
write-protect GPIO is asserted. It is a protection-state component, not an EC
firmware emulator, SPI controller, or successful installer path.

## Validation

`test_ec_flash_protect.c` covers GPIO gating, at-boot persistence, all-now
latching, reset clearing, and unsupported flags. The command-level test routes
the model through `ec_read_commands` for versions 0 and 1 and verifies that a
locked all-now request is rejected without publishing a fake response. These
tests use no Google guest modifications or firmware responses.

The model is not yet attached to the Eve LPC instance because the initial GPIO
level and NPCX UMA status-register transaction remain unresolved. Consequently
the original updater still cannot be claimed successful. The next integration
dependency is an evidence-backed EC GPIO/UMA controller state model, followed by
real persistent EC flash writes and reset behavior.

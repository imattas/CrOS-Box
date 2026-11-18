# Firmware S3 platform implementation plan

> Execute inline with superpowers:executing-plans; review the finished change with a fresh-context reviewer.

**Goal:** Execute the original bootblock's S3-resume capture write with observable save/restore effects, then identify the next original-firmware stop.

**Architecture:** A firmware platform composes the existing CPU, memory/cache, PM1, and resume snapshot models. Generic PM1 and memory code remain independent. Capture implements the pinned coreboot write-once contract for currently modeled CPU state; internal storage is not the physical AMD CC6 layout. Unsupported CPU state, reset, PSP, other devices, and power transitions remain explicit limitations.

**Tech stack:** Native C17, Windows, existing Python integration tests.

- [x] Add `vmm/tests/test_firmware_platform.c` first. Test guest WRMSR capture, repeated-write rejection, guest PM1 S3 write, cache flush, parked CPU, restored registers/mappings/RAM retention, and unsupported transitions.
- [x] Add `vmm/include/firmware_platform.h` and `vmm/src/firmware_platform.c`. Compose existing models, route MSRs and memory, stop stepping while suspended, and expose an explicit host wake operation. No implicit resets or fake success.
- [x] Integrate `vmm/tools/firmware_cpu.c` with the platform. Retain logs/state reports. Add a clearly labeled host-triggered S3 test mode that uses PM1 after a successful original capture, wakes through the platform, and executes the original resume entry. It is not a complete guest suspend test.
- [x] Extend the native build and original-firmware regression. Record the newly observed cold/resume stops without equating them with handoff.
- [x] Update evidence/docs, run the full Windows suite, review, and commit only the scoped files.

Source contract: coreboot `e6103af7ae`, `src/soc/amd/common/block/cpu/noncar/write_resume_eip.c` and `pre_c.S`. Write once, save CPU state, restore at registered entry on S3 wake. Reads, physical save-area format, and warm-reset retention are not established and are not invented here.

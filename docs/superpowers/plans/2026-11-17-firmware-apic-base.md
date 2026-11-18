# Firmware APIC-base implementation plan

> Execute inline using test-driven-development; review before committing.

**Goal:** Execute original firmware's bootstrap-core check using a modeled AMD APIC base register and a limited, correctly gated register window.

**Sources:** AMD OSRR 56255 rev3.03 pp36–42,77. The original bytes at 0x0203163e read MSR1b, shift by8, and mask bit0. AMD specifies hardware-disabled reset; bootstrap flag and ID are selected for the diagnostic single CPU.

**Architecture:** Independent `amd_lapic` holds base/BSC/enable, ID, TPR and software-disabled SVR state. Enable gates a UC-only 4KiB MMIO window. Software activation, timers, IPIs, version/LVT capabilities and interrupt delivery reject until modeled. Platform mapping changes reject overlap with RAM, PM1 and PCI configuration. S3 capture restores the APIC MSR only and requires the local APIC disabled with initial configuration, so unimplemented device suspend behavior is not silently assumed.

- [x] Add failing APIC tests for reset, base/BSC/enable, mapping/relocation, supported register behavior, invalid widths/reserved values and failure atomicity.
- [x] Implement the APIC model and platform mux/collision/S3 integration with tests; update build and stop-state evidence.
- [x] Original firmware next reaches LFENCE at 0x0203440c. Add an explicit load-fence bus contract with synchronous-platform implementation; test prior-load/fence/RDTSC order, preserved registers/flags, and no cache flush.
- [x] Run original cold/resume firmware, verify next stop, and update documentation with precise limits.
- [x] Run full Windows suite, independent review, and commit scoped work.

Validation: full Windows suite passed in `logs/native-suite-firmware-apic.log`; original cold/resume paths stop at ADC EDI, EDX after 723/1229 steps. Independent static review found no blocking defects. Suggested MFENCE/SFENCE rejection tests were added and passed separately after the suite had already built the original fence test. No implementation changed during the suite.

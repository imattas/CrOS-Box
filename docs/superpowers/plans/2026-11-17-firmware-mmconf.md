# Firmware PCI MMIO mapping implementation plan

> Execute inline with superpowers:executing-plans and test-driven-development. Review before committing.

**Goal:** Connect original firmware's MMIO configuration MSR to a tested PCI configuration address decoder and continue original bootblock execution.

**Architecture:** Independent `amd_mmconf` model stores the documented register and translates UC memory accesses into bus/device/function/offset callbacks. The firmware platform multiplexes PM1 and configuration MMIO, rejects RAM/address/device conflicts, and captures/restores the configuration register with its existing S3 lifecycle. The decoder invents no PCI devices; missing callbacks reject.

**Sources:** AMD OSRR 56255 revision 3.03 printed pages 27 and 128–129; coreboot e6103af7ae `amd_pci_mmconf.c`. Native C17/Windows and existing Python regressions.

- [x] Write failing decoder tests covering register validation, enable/disable, all bus-range encodings, BDF/offset/width routing, high addresses, rejected backend accesses and unchanged outputs.
- [x] Implement `vmm/include/amd_mmconf.h`, `vmm/src/amd_mmconf.c`; diagnostic initialization selects zero for unspecified base. Reject unsupported reserved encodings, unaligned windows/accesses rather than inventing fault behavior.
- [x] Extend platform tests and integration: UC routing, collision rejection, relocation, S3 register restoration. Add native build targets and retain PM1 logging through the composed bus.
- [x] Run original cold/resume firmware; pin observed next stops and evidence. Update documentation without claiming a complete PCI topology or firmware handoff.
- [x] Run full Windows suite, independent review, and commit the scoped changes.

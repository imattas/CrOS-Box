# Custom ChromeOS VMM implementation plan

> Execute inline with superpowers:executing-plans and test-driven-development. User authorized autonomous technical choices. This supersedes the QEMU deployment task.

**Goal:** Build an independent VMM aimed at stock ChromeOS, with explicit hardware fidelity and real guest boot evidence.
**Architecture:** Linux KVM runs the CPU; our C17 process owns guest memory, Linux boot protocol, serial I/O, PCI configuration and storage device emulation. WSL2 remains the execution host. QEMU is not a runtime dependency. Direct kernel boot is the initial development route; original recovery firmware boot is a later milestone.
**Tech Stack:** C17, Linux KVM UAPI, Make, Python integration checks.
**Spec:** User requests a custom VM specifically for Google ChromeOS, simulating real hardware. Preserve original Google artifacts and document adaptations.

## Constraints
- No physical host disks, PCI passthrough, partition changes or host reboot.
- No claim to reproduce Google security-chip secrets, attestation or a physical Chromebook identity.
- Guest-controlled addresses, lengths, queues and file access are untrusted.
- Initial image access is read-only; reject writes rather than silently changing the recovery image.
- Do not present a kernel boot as a working ChromeOS desktop.

## Review focus
- Boot inputs truncated, invalid or exceeding guest RAM must fail cleanly.
- DMA cannot escape guest RAM even through integer overflow.
- Guest I/O sizes and repetitions cannot overrun KVM shared buffers.
- Storage reads outside the image and writes to read-only media must report errors.
- VMM must remain stoppable when guest loops or waits for absent devices.

## Tasks
- [ ] Boot/memory unit tests: malformed bzImage, command line limits, guest address range boundaries.
- [ ] Implement vmm/include and vmm/src boot loader, memory access and serial/PCI device bus.
- [ ] Implement KVM execution and a real guest instruction smoke test; prove serial output comes from guest instructions.
- [ ] Boot the original Google kernel; capture progress and unsupported hardware accesses.
- [ ] Add a read-only NVMe controller with PCI discovery, admin and I/O queues, PRP DMA and interrupts; unit-test adversarial queue and DMA cases.
- [ ] Boot original kernel with original recovery filesystem and inspect remaining platform/GPU requirements.
- [ ] Package build/run/inspect commands, architecture notes, capability matrix and reproducible tests; independent review.

## Milestones beyond initial bring-up
Firmware/ACPI ChromeOS platform model, writable installed disk with overlays, network/input,
and a display path. Full AMD/Intel GPU emulation is a substantial separate implementation;
do not replace it with ID spoofing. Evaluate documented device models and reusable renderer
libraries based on the exact stock driver protocol. Original recovery UI and full ChromeOS
desktop remain the end target, not assumed consequences of the first milestone.

## Ledger
- New source tree vmm/ isolates custom VMM work from preserved QEMU experiments. No existing git repository.
- Chose C17 because the host already has a compiler and KVM UAPI headers; no additional runtime dependencies.
- Original zork kernel needs NVMe rather than SATA and lacks VirtIO GPU. This guides the device roadmap.

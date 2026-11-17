# CrOS-Box native Windows port

User requirement: run directly on Windows, without a Linux host or WSL.
The existing authorization to proceed covers implementation choices.

Architecture: retain the C device models and untouched Google image. Replace
KVM with Windows Hypervisor Platform (WHP) and its instruction emulator.
WHP supplies CPU virtualization, not a complete Chromebook chipset. Guest
interrupt controllers, timers, firmware and graphics remain our responsibility.

## Implementation sequence

- [x] Build and test a native Windows executable that probes WHP and executes
  real x86 guest instructions, captures serial output, and exits on HLT.
  Include bounded cancellation and invalid CLI tests.
- [x] Make the bzImage boot loader independent of Linux host headers; verify
  its generated boot parameters and existing malformed-image tests on Windows.
- [x] Connect the genuine recovery kernel and shared device models, with
  native file I/O. Add the missing Windows-side interrupt/timer machinery.
- [x] Verify actual ChromeOS userspace execution on Windows.
- [ ] Continue firmware, writable installed storage and graphics milestones.

## Evidence and implementation rulings

2026-11-17: four native C test groups and four Windows integration tests pass.
The stock kernel mounts ROOT-A and runs ChromeOS startup services. Execution
then reports self_repair because recovery STATE is not an installed writable disk.
WHP local APIC requires ExtInt pending events, explicit HLT wakeup, and interrupt
delivery-window notifications for the userspace PIC. Polling IF alone starved
storage interrupts; the full root mount/userspace test caught this failure.
The original image remains read-only and no guest binaries were patched.

Independent Windows review: no critical/important issue found in this milestone.
Deferred minor findings: PIT count latch and reload staging share storage (a
count-latch command between low/high reload writes is not correctly supported);
the integration test assumes the ignored logs directory already exists; static
WHP DLL imports mean a missing system DLL fails before the friendly probe.
These do not prevent the verified boot on this PC. Address the PIT latch before
expanding hardware compatibility. A clean setup must provision logs and images.

Additional verification: a synthetic CLI/infinite-loop bzImage is canceled at
one second, bounded by a five-second external timeout. The PowerShell launcher
also ran directly on Windows and exited successfully at its one-second limit.

Build: LLVM-MinGW clang already installed. Runtime: Windows system WHP DLLs.
Do not reboot the host or change firmware settings automatically. Report a
missing host feature precisely. Keep the old KVM backend as reference only.

Review focus: cancellation while a vCPU runs indefinitely; partial setup cleanup;
host DLL absence; unhandled guest instructions; guest DMA bounds. Neither CPU
smoke success nor a kernel banner constitutes a complete ChromeOS boot.

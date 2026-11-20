# Link execution strategy: independent software-CPU research

## Current decision

The user confirmed no Intel Windows machine is available and selected Gumboz /
WHP as the primary CrOS-Box platform. Link now targets an independent software
CPU research track. Intel-host qualification below is retained as a reproducible
alternative, not a prerequisite or active plan. No Intel report was obtained.

The existing software interpreter is not yet an OS-capable Link CPU. Start from
the documented Intel 06_3Ah target and test architectural state transitions,
instruction behavior, exceptions and paging independently before full guest
boot. Keep cold-reset state distinct from explicitly configured direct-kernel
entry state. Do not copy the AMD WHP identity or supply an invented microcode
revision to make the original Intel initialization continue.

Share virtual hardware where its contract is actually common: memory and DMA,
PCI/interrupt transport, storage backends and lifecycle. Retain board-specific
chipset, firmware and device owners. Original Link FLEX_RATIO and DPR research
remains unresolved; the unsupported stops are preserved. The eventual Link
integration milestone remains original-kernel AHCI discovery and verified-root
boot, separate from the primary Gumboz graphics milestone.

## Earlier Intel-host qualification assessment

The 2026-11-20 inventory identifies the available PC as an AMD Ryzen 7 7800X3D,
Windows build 26200. The fresh WHP query reports AuthenticAMD. No Intel-host
measurement was available in this workspace. Intel-hosted WHP was proposed as
the next candidate to evaluate, not an established solution or a hardware purchase
recommendation. The AMD-hosted Link run remains a diagnostic, not the default
Intel compatibility path. Gumboz remains the demonstrated guest baseline.

| Approach | What can be reused | What must still be established |
| --- | --- | --- |
| AMD-hosted WHP | Existing Windows execution/device infrastructure | Coherent Intel instructions, CPUID, MSR state and effects; known native failures persist |
| Software CPU | Existing original-firmware interpreter and shared devices | OS-capable execution, exceptions, paging, concurrency and performance; current interpreter is insufficient |
| Intel-hosted WHP | Windows backend on Intel hardware | Actual exposed virtual CPU/MSR behavior; vendor alone does not establish Ivy Bridge/Link compatibility |

Microsoft documents [WHP feature availability](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/hypervisor-platform)
as dependent on the hypervisor, API implementation and physical processor.
[WHvGetCapability](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvgetcapability)
reports available capabilities; it does not certify the original Link kernel's
requirements. In particular, native Intel hardware does not imply WHP exposes
every Intel MSR or executes a guest-requested microcode update.

## Portable measurement

Copy these four files together to an Intel Windows machine with Python 3,
clang, Windows SDK headers/import library and working Windows Hypervisor Platform:

- `vmm/tools/collect_link_host.py`
- `vmm/tools/whp_cpuid_probe.c`
- `vmm/tools/whp_msr_behavior_probe.c`
- `vmm/tools/whp_intel_msr_actions_probe.c`

Run `python collect_link_host.py host-results` from that directory. The output
directory must be new. No Google images, installation disks or production VM
state are used. Synthetic MSR reads/writes execute in disposable WHP partitions,
not through host MSR access. Each executable has a 30-second timeout.

The collector retains host CPU/Windows versions, compiler version, source and
executable hashes, logs and each exit status. Exit 1 is expected when a capability
probe fails; it is not converted into a pass. `collection_finished` means only
that collection finished. `qualified_for_link` remains false on every host.

Local validation: all three tools compiled. CPUID and behavior classification
exited 0; the action probe exited 1 because 1A0h and 8Bh action-list configurations
were rejected at partition setup with C0350006h. The native 1A0h read still
faulted, and 8Bh returned 00000000:FFFFFFFFh. Records are in
`logs/link-host-qualification-20261120`. This confirms collection on AMD, not
portability already tested on Intel. No production model changed; no full-suite
rerun was performed.

## Decision gates

1. Obtain an actual Intel-host report and check physical and VP vendor,
   family/model/features, Windows build and relevant instruction outcomes.
2. Interpret MISC_ENABLE and signature-register behavior against that CPU's
   contract. A completed write, trapped read, or nonzero revision alone is
   insufficient. Rejected action-list interception can coexist with usable
   native semantics and is not, alone, disqualification.
3. Distinguish an Intel-host compatibility target from a faithful Link CPU.
   A newer host must not be labeled i5-3427U by changing CPUID alone.
4. Validate the original Intel initialization path and an explicit consistent
   platform configuration, then attach AHCI and test actual disk discovery.

Original firmware dependencies (FLEX_RATIO, DPR, ASF01) and graphics remain
separate. This decision does not reopen them by substituting register constants.

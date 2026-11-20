# Link APMC delivery: documented contract and backend gap

The original U-Boot payload issues command CBh through port B2 before its
kernel jump; see [the original payload audit](link-memory-map.md). Accepting
that write is not equivalent to executing coreboot's SMM finalizers.

## PCH contract

Evidence: Intel 7 Series/C216 PCH datasheet 326776-003, local preserved PDF
`downloads/intel-326776-003.pdf`, SHA-256
558cbf7e82b9f5ae2dfd366ce9e26b1edb646bc93e3a102be4a6d3799e60fded.
The selected pages are preserved in `downloads/intel-326776-003-apm-smi.txt`.

| Interface | Documented behavior | Section / page |
| --- | --- | --- |
| APM_CNT B2 | Byte R/W command, reset 0; writes generate an SMI with APMC_EN set | 13.8.2.1 / 534 |
| APM_STS B3 | Byte R/W scratchpad, reset 0; distinct from SMI_STS.APM_STS | 13.8.2.2 / 534 |
| ACPI_CNTL | ACPI_EN gates PMBASE decoding; B2/B3 remain enabled independently | 13.1.14 / 473 |
| SMI_EN PMBASE+30h | 32-bit, reset 00000002h; APMC_EN bit 5, EOS bit 1, GBL_SMI_EN bit 0 | 13.8.3.7 / 545–546 |
| SMI_STS PMBASE+34h | Reset 0; APM status bit 5 is write-one-to-clear | 13.8.3.8 / 547–549 |
| GEN_PMCON_1 D31:F0 A0h | SMI_LOCK bit 4 locks GBL_SMI_EN; lock clears on PLTRST# | 13.8.1.1 / 526 |

Section 13.8.2's introductory APMDEC_EN reference does not establish a
separate implemented decode bit. Preserve that documentation discrepancy;
do not invent a register or gate B2/B3 with ACPI_EN.

EOS clears when the PCH asserts SMI. Rearming permits another pending event;
the document specifies four PCI clocks of deassertion and a first-SMI-after-
reset exception to EOS gating. These require lifecycle and arbitration state,
not just a stored enable value. The exact pending-event behavior must be
resolved before implementing cases with global delivery disabled.

Section 5.13.4 (page 173) specifies a Virtual Legacy Wire SMI message that
causes CPU SMM entry. It is not an ordinary fixed interrupt. Published PCH
handler source reads and clears status before dispatch and rearms EOS with
a byte access. Its pinned revision differs from the original firmware, as
recorded in the existing reserved-memory audit.

## Windows backend observation

Build and run the read-only probe:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror vmm/tools/whp_smi_capability_probe.c -lwinhvplatform -o vmm/build/whp-smi-capability-probe.exe
& vmm/build/whp-smi-capability-probe.exe
```

On this host the query returned extended VM exits 0x7fff and
`apic_smi_exit_advertised: true`. It creates no partition or virtual CPU and
does not test SMI injection or SMM execution. Those fields remain explicitly
false. Results are host-specific observations, not a portable expectation.

SDK 10.0.26100.0 exposes X64ApicSmiExitTrap and an APIC ICR exit context.
Its WHV_INTERRUPT_TYPE enum contains no named SMI injection type. This is
not proof that every possible WHP delivery mechanism is unavailable. See
[WHvGetCapability](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvgetcapability)
and [WHvRequestInterrupt](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvrequestinterrupt).

The current software interpreter has no SMM entry/save-state/RSM path.
Chipset event production, CPU SMM entry, relocated handler execution and
RSM must each be implemented and verified before claiming finalization.
Neither backend currently demonstrates this chain.

## Validation and storage boundary

The capability probe compiled with warnings as errors and returned success.
The focused original Link kernel MSR diagnostic passed both tests: the guest
still stops at RDMSR C0010015h, RIP FFFFFFFF8154D8ABh, before storage discovery.
That diagnostic attaches no disk. It proves neither AHCI transactions nor
controller binding, disk discovery, GPT reads or root mounting.

No device behavior changed in this update, and the full native device suite
was not rerun. This work does not advance the L1/L2/L3 guest acceptance gates.

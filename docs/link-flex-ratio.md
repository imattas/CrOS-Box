# Link configurable-TDP and reset contract

The original bootblock currently stops at FFFFFB38h, reading MSR 194h.
`link-flex-ratio-contract.json` pins the image, source files, extracted Intel
sections and static instruction trace. A fresh original-firmware regression
reproduced this stop without modifying the guest or runtime device model.

The [published Link CPU header](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/4bef46f6aa2be4e5ede97541673685ff6e1c3795/src/cpu/intel/model_206ax/model_206ax.h)
identifies 194h as MSR_FLEX_RATIO, enable bit 16 and lock bit 20.
The pinned bootblock source extracts the ratio from bits 15:8. It checks
configurable-TDP support in MSR CEh bits 34:33, reads the nominal ratio from
MSR 648h, and compares it to the flex ratio. If they differ, it writes the
nominal ratio and lock, updates the chipset soft-reset data, selects that data,
then writes CF9h with 0 followed by 6 and halts. These statements establish
the firmware's access contract, not the initial value or complete hardware
semantics of every MSR field.

Intel 326776-003 sections 22.1.29–31 establish the chipset registers:

| Register | RCBA offset | Fields used | Documented reset condition |
| --- | --- | --- | --- |
| SRDL | 38F0h | Lock bit 0 | CF9 resets clear the lock |
| SRDC | 38F4h | Select bit 0 | RSMRST or resume-well power loss |
| SRD | 38F8h | Data bits 13:0 | RSMRST or resume-well power loss |

All three register defaults are zero. SRDL locks itself, SRDC and SRD.
The SRDL prose repeats F4h for the SRD address; section 22.1.31 explicitly
places SRD at SPIBAR+F8h, matching the pinned firmware header. Keep the source
discrepancy visible rather than treating the repeated address as another alias.

The firmware updates SRD bits 11:6 with the nominal ratio's low six bits.
The manual's register description calls the full field strap-message data;
that description alone does not establish how the processor applies every
bit, when a new ratio becomes effective, or which CPU state survives reset.

Section 13.7.5 describes CF9=6 after zero as RST_CPU rising with SYS_RST=1
and FULL_RST=0: a hard reset asserting PLTRST and SUS_STAT, rather than the
INIT-only path used when SYS_RST=0. The bootblock's comment calls its reset
CPU-only because of the soft-reset data. That interaction remains unresolved.
Do not implement it by restarting the interpreter while retaining arbitrary
chipset/CPU state, or by clearing all soft-reset registers together.

The same-CPU Dell runtime report contains 194h=0000000000110000h. This is
post-firmware state on another machine, not a Link cold-reset value. The
available Intel LGA-2011 documentation is for a different processor family;
its reset table is not evidence for mobile 06_3A. Neither source justifies
returning zero to take the firmware's early-return branch.

The next implementation needs applicable MSR reset/read/write/lock semantics
and the ratio-to-reset interaction, with distinct cold, CF9, and resume-well
reset behavior. The explicit unsupported read remains in place. This audit
changed no runtime devices; the full Windows suite was not rerun. Firmware
handoff, original Link storage discovery and graphical login remain unproven.

## Introduction history changes the clock interpretation

The [2012 introduction commit](https://github.com/coreboot/coreboot/commit/22935e1f43c2b0873dfa9b5f176df5616ce7a041)
explains that configurable-TDP CPUs initially use the maximum-TDP non-turbo
ratio for the TSC. This firmware sequence programs the nominal ratio and
resets so the TSC subsequently uses the nominal-TDP rate. Its author reports
an example changing approximately 2.3 GHz to 1.8 GHz on a 1.8 GHz system.
The added function matches the pinned Link function after whitespace
normalization. The original commit JSON and history query are hash-pinned in
the contract inventory.

This is direct evidence of why the reset sequence exists, but its example
does not name the machine or supply Link's cold-entry MSR values. It does
not resolve every CPU/chipset reset domain. In particular, a later kernel's
1.8 GHz calibration cannot establish the earlier cold-entry TSC rate.

The fixture's current ratio 18 remains a nominal diagnostic setting, not a
validated cold-boot clock profile. Its arithmetic/scratchpad tests still prove
the configured counter's behavior, not that the selected rate matches that
firmware phase. `link-tsc-inventory.json` and the target-profile limitations
now record this distinction explicitly. Implementing flex-ratio reset must
couple the clock phase, MSR state and chipset reset state; independently
hardcoding the post-reset rate before initialization would lose that contract.
No cold-entry ratio, MSR value, or CPU-only reset behavior was selected here.

## Soft-reset register component

`intel_soft_reset.h` models the documented DWORD register subset at SPIBAR
F0h/F4h/F8h. Configuration defaults to zero. Setting SSL locks all three
registers; supported writes while locked have no effect. Reserved-field writes,
other offsets and other widths stop as unsupported, not as invented hardware
exceptions. The CF9-event helper clears the lock while retaining selector and
data. It does not itself request or execute a reset.

A separate field-level operation clears only SRDC and SRD's resume fields.
It is deliberately not a complete RSMRST handler: the caller must establish
the reset behavior of the lock and other domains before exposing that event.
The strap-data resolver chooses stored data when selected, otherwise requires
an explicitly known processor-default value. An unknown default rejects
without returning invented zero. It neither delivers a Set_Strap message nor
changes a clock ratio.

The component test failed before implementation and passed afterward. It
checks all 14 data bits, independent selection, sticky locks, ignored writes,
CF9 retention/unlocking, resume-field clearing and unchanged state/output on
unsupported inputs. The fixture routes the three registers through its RCBA
decoder. The original guest still stops before these registers at MSR 194h;
its unchanged checkpoint test passed. This is component evidence, not proof
that the original firmware used the registers or completed a reset. CF9 guest
writes remain unsupported until the complete reset interaction is established.

Independent review found no correctness blockers. The full Windows suite
completed with exit 0 and its final success marker in
`logs/native-suite-intel-soft-reset.log`; the adjacent `.exit` records the
terminal result. This does not prove a completed firmware reset or handoff.

## Published MSR example: provenance and arithmetic check

The [U-Boot MSR command documentation](https://docs.u-boot.org/en/latest/usage/cmd/msr.html)
contains an example reading 194h. Its introduction is pinned at U-Boot commit
`c4e582654a94fc085196464ebe409ce7f89739f6`; source and decoded fields are in
`link-flex-published-candidate.json`. The example shows 0000000000011200h:
ratio bits 15:8 are 18, bit 16 is set, and bit 20 is clear. The accompanying
comment says both enable and lock are set, so the number and comment disagree.

Neither the example nor the introduction commit message identifies a board,
CPU stepping or reset phase. The displayed number may be an actual runtime
observation; the mismatch does not prove it invalid. It nevertheless cannot
establish Link's cold-entry register value or a set lock bit. No emulator state
is initialized from it. This candidate closes neither the reset-value question
nor the complete write/lock/reset contract.

The focused original-firmware checkpoint regression passed again at the
existing unsupported read. This was an evidence audit only, with no runtime
code changes and no new full-suite run.

# Published same-CPU reference for Link research

[HWSW's preserved AIDA64 report](https://www.hwsw.hu/kepek/hirek/2012/12/xps/report.htm)
records a Dell XPS 9Q23 with i5-3427U, signature 306A9h, BIOS X24, on
2012-11-12. It contains four logical-CPU CPUID sections and an MSR section.
This is a same-CPU observation, **not** Link firmware state or a complete VM
profile. The report's “Virtual” labels are retained without interpreting them
as evidence of a hypervisor.

The CPU matches the model/signature in the separately pinned physical Link
[board evidence](link-pci-evidence.json), but the machine, firmware and microcode
context differ. The Dell observation of 8Bh is `0000001300000000`; the physical
Link log records revision 1Bh. Neither should be presented as emulator microcode.

`link-cpu-reference.json` preserves 28 rows per CPU. Repeated leaves have an
occurrence number and **null input ECX**: report order does not establish subleaf
indices. Missing terminators and unprinted subleaves must not be invented.

The reported 1A0h value is `0000000000850089`, including bit 3. Intel
335592-072US table 2-20 marks that position reserved. This discrepancy does not
establish writable bit-3 semantics or justify importing the Dell value into Link.
The current `intel_misc_init` rejects this snapshot under its zero-reserved-field
policy. That is a limit of the partial component, not proof this hardware report
is invalid or that every physical reserved bit must read zero.

## Reproduction and next implementation decision

The original HTML is preserved at
`downloads/link-cpu-reference-dell-xps-report.html`, SHA-256
`11601d27206c088235a1b3424cc8132a3b29726759ec06fe010d0446f9ca760c`.
Run `python vmm/tools/inspect_link_cpu_reference.py` to regenerate the JSON.
The importer verifies the exact source hash, CPU brand/signature and row counts.
It exports only CPU fields, not the report's unrelated system inventory.

Before runtime attachment, resolve three separate questions:

1. Establish the missing input-ECX mapping from documented leaf formats or an
   explicitly indexed capture, recording inference separately from observation.
2. Define which features the virtual CPU implements and which it masks. Initial
   WHP output is not a complete capability ceiling: OSXSAVE, for example, is
   state-dependent. Cache/topology, XSAVE state, address width, and MSR behavior
   must agree with the selected profile.
3. Use the explicit bit-3 preservation API only with retained provenance and a
   deliberate profile snapshot. It does not assign undocumented transitions or
   select the Dell value for Link. Other opaque bits still require evidence.

No guest identity, MSR state, or device implementation changed during this
evidence import. The latest full native-suite result remains the decoder run;
this evidence-only change does not establish an additional boot milestone.

## Leaf-1 audit after RTC integration

At `3080eb5`, the original software bootblock reaches CPUID at FFFFFB23h.
The pinned instruction sequence supplies EAX=1; the preserved trace has
ECX=1Bh. Intel's leaf-1 definition is not ECX-indexed, so the missing input-ECX
capture in the reference does not prevent interpretation of this leaf. It
still matters for the indexed leaves and does not authorize assigning subleaf
indices to the other rows.

`python vmm/tools/audit_link_leaf1.py` verifies the original report and pinned
Intel manual, audits the current interpreter revision, and writes
`link-leaf1-audit.json`. This is an offline report, not a runtime profile.
All four observations have OSXSAVE set in ECX. Intel's
[CPUID table 3-19](https://cdrdv2-public.intel.com/835757/325383-sdm-vol-2abcd.pdf)
defines that bit as live CR4.OSXSAVE state. The interpreter resets CR4 to zero
and only accepts bits in mask 204h, excluding OSXSAVE. Copying the observed
ECX values into this fixture would therefore contradict its actual state.
Clearing that bit alone would not implement XSAVE/XRSTOR, XCR0 or AVX.

The same observations encode initial APIC IDs 0–3, a 64-byte CLFLUSH line,
and an EBX logical-ID capacity field of 16. That capacity is not a count of
active processors; replacing it with the four report rows or the single
fixture CPU would be an unsupported reinterpretation. Cache/topology leaves
still need to agree with the intended platform and implemented APIC behavior.

This resolves the leaf-1 input-ECX question and establishes a specific
state-dependent snapshot mismatch. It does not establish Link cold-reset
CPUID, MSR defaults, or an executable Intel profile. The next implementation
must derive dynamic output from CPU state and separately describe target
capabilities and the interpreter's supported operations. It must not advertise
completed execution support merely because a source-backed bit value is known.
No runtime CPU/device code changed for this audit; the RTC full-suite result
remains the latest device regression result.

## Native Windows dynamic-state probe

`whp_cpuid_state_probe.c` executes synthetic 32-bit guest MOV CR4 and CPUID
instructions, without CPUID overrides. It uses one VP with x87/SSE/AVX state
and clears CET feature exposure, as the existing restricted-XSAVE test does.
Without the matching feature-bank configuration, WHvSetupPartition rejected
the initial probe with C0350005h; that failed setup was not a CPUID observation.

With the consistent configuration, guest CR4 transitions 600h → 40600h → 600h
produced CPUID.1 ECX values 76D82203h → 7ED82203h → 76D82203h. The probe checks
that only bit 27 changes, that XSAVE remains exposed, and that actual CR4
readback agrees with the executed write. It compares all four guest output
registers with WHvGetVirtualProcessorCpuidOutput queried in the same state.
All three samples agreed, including input ECX=1Bh, matching the firmware's
current input. These are native AMD-backed WHP observations (EAX=00A60F12h),
not Intel values to copy into Link.

Reproduce from the repository root:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror vmm/tools/whp_cpuid_state_probe.c -lwinhvplatform -o vmm/build/whp-cpuid-state-probe.exe
if ($LASTEXITCODE -ne 0) { throw 'CPUID state probe build failed' }
python -c "import subprocess; subprocess.run(['vmm/build/whp-cpuid-state-probe.exe'],check=True,timeout=15)"
```

`logs/whp-cpuid-state-probe.json` preserves all samples, arguments, timestamp,
source/executable/output hashes and exit status. Exit zero verifies the guest
state transitions; API agreement is a separately recorded observation, not a
condition hidden by substituting API values for actual guest results. Exceptions
are intercepted and treated as failure; no RIP skip or fabricated CPUID output
is used. Partition teardown occurs on both success and failure.

This establishes a dynamic-state mechanism for a future WHP profile. It does
not change the software firmware interpreter, solve Intel MSR state ownership,
or advance the original Link bootblock. No production device code changed and
the full Windows device suite was not rerun for this isolated diagnostic.

## OSXSAVE output policy

`cpuid_osxsave.h` separates leaf-1 ECX capability input from live CR4 state.
It rejects a raw snapshot with OSXSAVE already set, rather than silently treating
that state bit as a capability. It also rejects a state with CR4.OSXSAVE enabled
but no XSAVE capability. Rejection leaves the caller's output unchanged.
For valid input it derives bit 27 from CR4 bit 18 and preserves other ECX bits.

The caller still owns other state-dependent fields, capability provenance,
CR4 validation, exception behavior, and execution of advertised instructions.
This helper does not implement XSAVE, XCR0, AVX, or Intel reset state, and is
not attached to the original Link firmware fixture. Its purpose is to prevent
stale OSXSAVE snapshot bits when a future profile composes CPUID output.

The component test first failed because the helper was absent, then passed
synthetic capability patterns, both OSXSAVE states, transitions back to disabled,
and unchanged-output rejection. The native WHP probe now compares the helper
against actual guest ECX after all three CR4 transitions. Its baseline comes
from that probe's actual disabled-state guest result, not the Dell snapshot.
`test_cpuid_osxsave_native.py` checks the three observations and preserves
source, helper, executable and log hashes. Both tests are in the permanent
Windows regression suite. Independent review found no actionable defects.
The full suite finished with exit 0 and its final success marker in
`logs/native-suite-cpuid-osxsave.log`; the adjacent `.exit` records the result.
This is component and native-backend evidence, not original Link CPU-profile
integration or a firmware handoff.

## Subsequent bounded firmware target profile

The later `link_target_cpuid.h` fixture integration uses an explicitly inferred
matching-SKU target leaf 1 with reset-state restrictions and this OSXSAVE helper.
See `link-target-cpuid-inventory.json` and `link-reset-entry.md` for provenance,
limits and the new MSR stop. The earlier audit and unattached-helper descriptions
above describe their respective checkpoints; they are not the current fixture
status. A bounded target-hardware description remains distinct from full
instruction execution support or measured Link cold-reset equivalence.

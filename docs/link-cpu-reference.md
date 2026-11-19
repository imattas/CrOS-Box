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

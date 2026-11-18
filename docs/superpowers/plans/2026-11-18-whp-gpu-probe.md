# WHP partial GPU probe plan

Goal: run the unmodified installed driver against the implemented apertures and
capture its first unsupported access. This diagnostic is not a fitted Gumboz GPU.
Use AMD 1002:15d8 to select the documented stock driver; PCI revision zero denotes
this experimental device revision, not an inferred physical stepping. No MSI,
interrupt pin, ROM or engine readiness is advertised. NBIO strap is unknown and
must reject reads, never return the synthetic unit-test strap.

- [x] Test PCI sizing, command decoding, bounded address placement and unknown strap.
- [x] Add an opt-in --gpu-probe CLI with PCI function 00:03.0 and isolated memory
  apertures in c0000000..dfffffff. Restrict to diagnostic kernel boot; reset rejects.
- [x] Run installed original kernel without changing boot arguments; retain the
  exact command and failure log. Add the demonstrated boundary to regression.
- [x] Review and run the full Windows suite before reporting compatibility.

Virtual allocation choices (not physical Gumboz evidence): 16-MiB zeroed backing,
16-MiB BAR0, 8-KiB BAR2, 512-KiB BAR5. No original GPU ROM is selected or modified.
These choices cannot establish a complete or stock-equivalent device profile.

Observed stock AMDGPU initialization at 00:03.0, BAR5 d1000000/524288 bytes, then
explicit failure at d10034bc before root mount. Two guest regression tests pass.
Review found a possible NVMe relocation collision; resolved by reserving the
entire probe window regardless of MSE and rejecting conflicting NVMe relocation.
Follow-up review found no remaining issues. Full Windows suite exited 0 with
its passing marker in logs/native-suite-whp-gpu-probe.log.

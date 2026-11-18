# Published GPU ROM selection implementation plan

Goal: prevent confusing the Gumboz CBFS ROM identity with the physical GPU ID.
Architecture: a read-only Python resolver consumes explicit CPUID and optional
FSP silicon-ID evidence, applies the pinned coreboot selection rule, and verifies
the chosen original ROM hash. It does not configure the VM or select a board GPU.
Spec: docs/desktop-milestone.md; pinned coreboot graphics.c and soc_util.c.

- [x] Add failing cases for ordinary Picasso, native Raven2, Raven2 masquerading
  as Picasso, unresolved/malformed inputs and altered ROM bytes.
- [x] Implement vmm/tools/resolve_gpu_rom.py without writing guest artifacts.
- [x] Run focused tests, add them to the permanent Windows suite, document the
  ROM identity distinction and run the full suite before reporting results.

Validation: four focused tests pass; source review found no actionable issues;
full native Windows suite exited 0, with its final all-regressions-passed marker
in logs/native-suite-gpu-rom-selection.log. No GPU runtime behavior was added.

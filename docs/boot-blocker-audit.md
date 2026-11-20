# Boot execution blocker audit — 2026-11-20

Follow-up after the user resumed work: the
[same-VP CPU identity investigation](link-cpu-identity.md) confirms that the
Link kernel's HWCR access is caused by the default AMD-backed diagnostic
machine. The priority is a coherent Intel execution profile; AMD HWCR
implementation is not a prerequisite for that profile. The audit below
records the earlier stopping decision, not the current goal status.

The complete Windows ChromeOS VM goal is not achieved. Recent register models,
layout checks and isolated original-instruction probes are useful components,
but do not establish normal Link boot or original firmware-to-kernel handoff.

Fresh executions at revision aa4e53e reproduced these boundaries:

| Path | Verified boundary | Evidence |
| --- | --- | --- |
| Original Link kernel under WHP | Unhandled RDMSR C0010015h at FFFFFFFF8154D8ABh, before storage discovery | `python vmm/tests/test_link_msr_stop.py`: 2 tests passed; `logs/link-msr-stop.json` |
| Original Link bootblock interpreter | Unsupported RDMSR 194h at FFFFFB38h | `python vmm/tests/test_link_firmware_tsc.py`: 1 test passed; `logs/link-firmware-tsc.json` |
| Original Gumboz bootblock interpreter | Unsupported ASF01 access at FED80901h | `python vmm/tests/test_firmware_cpu.py`: 3 tests passed; firmware-stop logs |
| Isolated original Link northbridge finalizer | GGC lock executes; next read at F000005Ch remains unsupported | `python vmm/tests/test_link_ggc_finalizer.py`: rebuilt and passed; `logs/link-ggc-finalizer.json` |

Passing these checks means the expected diagnostic behavior was reproduced.
It does not mean any blocked access succeeded. The Link kernel diagnostic
attaches no disk. The finalizer probe uses a synthetic protected-mode entry,
not SMM delivery or a cold boot.

The DPR blocker persisted through three consecutive goal turns: the initial
datasheet/source conflict audit, the TXT-guide and published-test-history
audit, and this execution revalidation. New provenance narrowed the research
problem but did not establish the missing lifecycle behavior. Merely recording
more references or adding another isolated component would not remove the
current execution barriers.

Evidence needed to advance the current paths remains:

- DPR: resolve target applicability of the conflicting register definitions,
  lock/reset state and EPM/PRS behavior; enforce actual post-translation
  DMA/GMADR protection before claiming success. See `link-dpr-evidence.json`.
- Link cold boot: applicable FLEX_RATIO/configurable-TDP state and its coupled
  clock and CF9/reset behavior. See `link-flex-ratio.md`.
- Link kernel: coherent HWCR behavior for the exposed CPU/backend, beyond
  returning a constant or ignoring writes. See `link-loader-probe.md`.
- Gumboz firmware: applicable published ASF01 semantics. The explicit stop
  remains required rather than substituting a convenient acknowledgement.

Under the existing requirement to use published evidence and preserve hardware
semantics, these boot milestones are blocked. Resuming requires new applicable
evidence or an explicitly revised execution/profile strategy. No outreach,
guest modification, register bypass or fabricated successful response was made.
This is not a claim that the project is impossible or that unrelated engineering
work cannot exist; it is a stop on the current autonomous boot effort at its
unresolved hardware contracts.

This audit changed no runtime behavior. The focused checks above ran fresh;
the full native suite was not rerun for this documentation update. Its latest
completed result remains `logs/native-suite-link-ggc-execution.log`, with the
final hardened GGC probe separately rebuilt and verified afterward.

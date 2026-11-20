# Boot execution blocker audit — 2026-11-20

## Current audit after CPU-identity investigation

The resumed boot effort remains incomplete. Fresh checks after aa689be
reproduced the following results; no production device behavior changed:

- `test_link_msr_stop.py`: 2 passed; the joined CPU-identity audit verifies
  original KERN-B and the native AMD-backed dispatch to HWCR. This is not an
  Intel Link CPU and is not fixed by implementing an AMD MSR in an Intel profile.
- `probe_link_signature.py`: rebuilt successfully; the original Intel callback
  entry reaches native #GP(0) at 1A0h RDMSR, FFFFFFFF8154D1CCh. Its separate
  signature-write slice stops before 8Bh WRMSR with zero operands. Neither
  check completes the callback or supplies an MSR result.
- `test_link_firmware_tsc.py`: 1 passed, preserving the FLEX_RATIO stop.
- `test_firmware_cpu.py`: 3 passed, preserving the Gumboz ASF01 stop.
- `test_link_ggc_finalizer.py`: rebuilt and passed; DPR remains unsupported
  after the original GGC lock operation.

The new firmware MISC_ENABLE audit establishes an original read-modify-write
request setting bits 0, 3 and 16. It cannot establish initial preserved bits,
bit 3 hardware semantics, or that the path executed. The existing component
supports CPUID-limit transitions from explicit state; it is not a complete
register owner. Native WHP signature-register writes are not observed through
the available read hook. Address-specific debug breakpoints are diagnostic
tools, not transparent ownership of guest debug registers or an Intel
microcode state implementation.

The same unresolved Intel state/behavior contract persisted across the resumed
signature-boundary probe, callback-entry probe, original-firmware write audit,
and this revalidation. Those turns produced bounded evidence but no justified
runtime implementation that removes the boot barrier. The current autonomous
boot effort is therefore blocked under the published-evidence/no-fabricated-
response constraints. This is not a conclusion that the project is impossible.

Unblocking requires applicable state/lifecycle evidence or a concrete backend
strategy that owns the required Intel semantics, including signature reporting,
without claiming an Intel microcode update ran on the AMD backend. A revised
declared virtual CPU profile could be considered separately; it must not be
silently substituted for the faithful Link target. Original firmware also
retains the independent FLEX_RATIO/DPR and ASF01 dependencies described below.
No new outreach, guest patch, hardware-check bypass, or invented register
completion was performed. The full suite was not rerun: these are fresh focused
diagnostics, not a new production compatibility claim. Its latest completed
result remains `logs/native-suite-link-live-cpuid.log` (exit 0).

## Historical audit before the CPU-identity investigation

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

## Subsequent independent graphics validation (2026-11-20)

The historical boot blockers above were not relaxed by the
[SDMA comparison-wait work](graphics-independent-progress.md). Its full native
Windows suite completed with exit 0; local results are
`logs/native-suite-sdma-comparisons.log` and `.exit`. Both preserved original
ChromeOS installed-system paths reached serial login. The original AMDGPU probe
still stops at the four-byte STRAP0 read at `0xD10034BC`, before root mount and
DRM registration. New ordered/not-equal polling has component evidence only;
there is no new original-driver integration or graphical-login claim. The
ASF01 firmware stop is preserved.

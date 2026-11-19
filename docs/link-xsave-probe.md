# Link CPU backend: XSAVE configuration experiment

2026-11-19. This is a standalone WHP API experiment, not original Link kernel
execution. It neither changes the production CPU profile nor attaches storage.

Microsoft documents the [XSAVE capability fields](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvgetcapability)
and the [ProcessorXsaveFeatures partition property](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvpartitionpropertydatatypes).
The probe sets this property before partition setup, without CPUID overrides.
Each configuration uses a fresh partition and VP; all are deleted afterward.

## Reproduction

From the repository root in PowerShell:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror vmm/tools/whp_xsave_probe.c -lwinhvplatform -o vmm/build/whp-xsave-probe.exe
& vmm/build/whp-xsave-probe.exe *> logs/whp-xsave-dependency.log
$probeExit = $LASTEXITCODE
Set-Content logs/whp-xsave-dependency.exit $probeExit
```

The observed exit is **1**: three of the current seven configurations fail. This is
not a passing regression test. The tool deliberately retains unsuccessful API
outcomes, continues independent configurations, and exits nonzero on any error.
No guest instructions execute; CR4 and XCR0 changes are host register API calls.
Run with `--isolate` to reproduce the individual feature-removal experiment;
its aggregate exit is also 1. Run the permanent instruction test through
`powershell -NoProfile -ExecutionPolicy Bypass -File vmm/test-windows.ps1`.

## Initial observed results on this host

The capability mask is `0000000000ffffdf`.

| Configuration | Requested feature mask | Result |
| --- | --- | --- |
| Default, property omitted | n/a | Setup and inventory succeed |
| Explicit full capability | `ffffdf` | Setup and inventory succeed |
| XSAVE + XSAVEOPT + AVX | `7` | Set property succeeds; setup fails `c0350005` |
| Above + AVX2 + FMA | `1f` | Set property succeeds; setup fails `c0350005` |

The accepted configurations produce identical selected CPUID outputs. Initially,
CR4=0 and XCR0=1. CPUID.D.0 reports state mask `e7`, current size `240h`, maximum
size `980h`. After host-setting CR4.OSXSAVE and XCR0=7, current size becomes
`340h` and CPUID.1.OSXSAVE becomes set. The supported state mask and maximum size
remain unchanged. Subleaves D.5/D.6/D.7 still enumerate AVX-512 state.

This confirms that active state size is dynamic; setting XCR0=7 does not remove
the additional supported state. The [published i5-3427U observation](link-cpu-reference.md)
has mask 7 and maximum size 340h, so these accepted backend configurations do
not reproduce its enumeration.

These initial failures did **not** establish that WHP cannot restrict XSAVE.
The initial probe changed only ProcessorXsaveFeatures, leaving other CPU
properties at their defaults. The follow-up below isolates that dependency.

## Follow-up: CET dependency and guest instructions

The current probe also supports `--isolate`, removing each advertised XSAVE
feature individually from the accepted full mask. On this host, removing bits
0, 2, 6, 11, or 12 causes setup failure; removing each of the other 18 advertised
bits permits setup. These are controlled configuration experiments, not proof
that each failed feature is universally mandatory. Removing a parent feature
while retaining dependent features can create an inconsistent request.

Adding XSAVEC and XSAVES support to the legacy request (`1807h`) permits setup,
produces XCR0 supported mask 7, and removes AVX-512 state enumeration. However,
CPUID.D.1 still advertises supervisor components `1800h`. Intel documents CET
state components 11 and 12 in its [software developer manual](https://cdrdv2-public.intel.com/671200/325462-sdm-vol-1-2abcd-3abcd.pdf).
That suggested a controlled comparison through WHP processor feature banks:

| XSAVE mask | Processor feature banks | Setup result |
| --- | --- | --- |
| `7` | Explicit full reported banks | Fails `c0350005` |
| `7` | Same banks with CetSsSupport and CetIbtSupport cleared | Succeeds |

The reported banks are `06037fcb67f39fbf` / `04000000e00001ef`.
The latter becomes `04000000e00000ef`: CET IBT was already absent, so the only
changed bit in this experiment is CET shadow-stack support. This establishes
the relevant configuration dependency on this host without guessing register
responses or overriding CPUID outputs.

The accepted configuration reports CPUID.D.0 mask 7, maximum size 340h;
CPUID.D.1 EAX=1 and ECX=EDX=0; D.5/D.6/D.7 all zero. After enabling XCR0=7,
the current save size is 340h. The raw failure/success comparisons are retained
in `logs/whp-xsave-isolate.log` and `logs/whp-xsave-dependency.log`, with exit 1
because each experiment includes rejected configurations. The earlier four-case
log remains unchanged as historical evidence; the current default probe runs
seven cases rather than four.

`vmm/tests/test_whp_xsave.c` separately exercises actual synthetic protected-mode
guest instructions in the accepted configuration:

- XSETBV sets XCR0=7; XGETBV returns it and CPUID reports the corresponding size.
- VMOVDQU loads a nonzero YMM0 pattern. XSAVE writes the lower and upper halves
  to their standard offsets, marks SSE/AVX state present, and leaves a guard
  beyond the 832-byte area untouched.
- VZEROALL precedes XRSTOR; the subsequent YMM0 store matches the original.
- XSETBV requesting AVX-512 state (`e7h`) produces hardware #GP(0), with XCR0
  retained at 7.

This test is part of the permanent Windows suite with a ten-second process
deadline. It is not an Intel identity/profile test, a complete XSAVE instruction
conformance test, or an original Link kernel boot. The production runtime is
unchanged. The accepted configuration can now inform the remaining CPU-profile
integration instead of treating XSAVE restriction as unavailable.

## Validation boundary

The probe and guest test compile with warnings as errors. The focused synthetic
instruction test passes. The full native Windows suite completed with exit 0
on 2026-11-19, including the new instruction test; see
`logs/native-suite-xsave.log` and `.exit`. Read-only review found no blocking
defects. No new L1/L2/L3 storage milestone has been established, and XSAVEOPT
execution is not covered by this test.

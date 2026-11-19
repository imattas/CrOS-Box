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
& vmm/build/whp-xsave-probe.exe *> logs/whp-xsave-probe.log
$probeExit = $LASTEXITCODE
Set-Content logs/whp-xsave-probe.exit $probeExit
```

The observed exit is **1**, because two requested configurations fail. This is
not a passing regression test. The tool deliberately retains unsuccessful API
outcomes, continues independent configurations, and exits nonzero on any error.
No guest instructions execute; CR4 and XCR0 changes are host register API calls.

## Observed results on this host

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

The failures do **not** establish that WHP cannot restrict XSAVE. Dependencies
with other partition feature properties have not been isolated. In particular,
the probe changes only ProcessorXsaveFeatures, leaving other CPU properties at
their defaults. Next investigate a consistent combined feature configuration
and actual guest XSETBV/XSAVE behavior before adopting a runtime profile.

## Validation boundary

The probe compiled with warnings as errors and ran all four configurations;
the captured failure result is intentional evidence, not a success assertion.
No emulator device-model source or build/test runner changed. The previous full
Windows suite at `70f2705` remains the production regression evidence; this
experiment does not claim another suite pass or any L1/L2/L3 storage milestone.

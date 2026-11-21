# Eve CPU contract: OSVW advertisement versus WHP MSRs

Eve's original VirtIO GPU payload is present, but its previous original-kernel
probe stopped before storage discovery. This follow-up tests the CPU/backend
contract in small native WHP guests without changing production CrOS-Box or
Google software.

## Native observations

On this AMD host, two diagnostic partitions used one VP, emulated xAPIC,
unhandled-MSR exits and intercepted #GP. Actual guest instructions produced:

| Observation | Default partition | OSVW-only mask |
| --- | --- | --- |
| Vendor | AuthenticAMD | Unchanged |
| Leaf 1 EAX | `00a60f12` | Unchanged |
| Leaf `80000001` ECX | `004003f3` | `004001f3` |
| Leaf `80000007` EDX | `00000100` | Unchanged |
| RDMSR `c0010140` | Unhandled stop, RIP 0 | Same |
| RDMSR `c0010141` | Unhandled stop, RIP 0 | Same |
| RDMSR `c0010015` | Unhandled stop, RIP 0 | Same |

The masked partition used `WHvPartitionPropertyCodeCpuidResultList2` with
only leaf `80000001` ECX bit 9 selected and an output value of zero. All other
bits of the four tested leaves (0, 1, `80000001`, `80000007`) matched. This
demonstrates this host's WHP ability to suppress that advertisement; it is
not a complete CPUID consistency audit or an implemented production policy.

The probe never substitutes an MSR value. Every MSR test begins independently
at RIP 0; unsupported operations are recorded rather than completed. Guest
CPUID results are read from VP registers after actual execution, not inferred
from host CPUID or solely from the WHP query API. These are synthetic diagnostic
guests, not Google's kernel running under a modified CPU profile.

An initial xAPIC variant timed out because HLT did not provide the intended
host observation boundary. The final probe uses an OUT instruction at RIP 2,
which preserves CPUID/RDMSR result registers and exits to the VMM. The final
strict-warning build and bounded run passed. The timeout is not treated as
successful execution or proof of a CPU-feature failure.

## Original kernel interpretation

Pinned Eve source at `ca5ac6161115` defines OSVW as capability word 6 bit 9 in
[cpufeatures.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/arch/x86/include/asm/cpufeatures.h).
In [amd.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/arch/x86/kernel/cpu/amd.c),
`cpu_has_amd_erratum` reads OSVW ID length only when OSVW is advertised.
When it is unavailable, the original kernel uses family/model/stepping erratum
ranges instead. An availability mask therefore has a defined original-driver
fallback; it need not manufacture an OSVW status or claim that all errata are
absent. Source hashes are recorded in the evidence JSON.

A separate dependency remains: `early_init_amd` derives CONSTANT_TSC and
NONSTOP_TSC from leaf `80000007` EDX bit 8. In `bsp_init_amd`, the constant-TSC
path for family greater than `0x10` reads HWCR and checks bit 24. The current
native observations satisfy those source conditions, but **no new original
Eve guest run demonstrated that later instruction**. Its expected reachability
is a source-based inference. Clearing OSVW alone must not be reported as
solving Eve boot.

AMD's [CPUID specification](https://www.cs.northwestern.edu/~pdinda/icsclass/doc/AMD_ARCH_MANUALS/CPUID_Specification.pdf)
identifies extended ECX bit 9 as OSVW support. Microsoft's
[WHP property declarations](https://github.com/MicrosoftDocs/Virtualization-Documentation/blob/main/virtualization/api/hypervisor-platform/funcs/WHvPartitionPropertyDataTypes.md)
and the installed Windows SDK define the CPUID-result property used here.
The observed bit-filter result is experimental evidence on this host, not
a claim about every WHP version or AMD model.

## Reproduction and consequence

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror vmm/tools/whp_amd_contract_probe.c -lwinhvplatform -o vmm/build/whp-amd-contract-probe.exe
python -c "import subprocess; subprocess.run(['vmm/build/whp-amd-contract-probe.exe'], check=True, timeout=10)"
```

[Evidence](eve-cpu-contract-evidence.json) records the final output and hashes.
The existing runtime and its unknown-MSR stops are unchanged, so the complete
Windows suite was not repeated for this standalone diagnostic. Its latest
full passing run remains `logs/native-suite-cml-graphics-mmio.log`, including
both preserved original Gumboz serial-login paths.

Next audit the remaining feature-gated dependencies and choose a coherent
virtual CPU capability policy before resuming the original Eve kernel. Do not
clear arbitrary feature bits simply until a boot succeeds, invent full HWCR
contents from one known bit, or present a capability probe as guest boot.
The VirtIO device implementation and original graphics-userspace integration
remain separate work; no DRM node or graphical login is demonstrated here.

Subsequent work: [the opt-in capability policy](eve-conservative-cpu.md) uses
two explicit CPUID masks and preserves architectural MSR faults. It establishes
original recovery storage/init execution, with remaining NB_CFG and clocksource
warnings. The probe now includes additional reduced-capability/default-fault
variants; the evidence file above preserves the earlier two-partition audit.

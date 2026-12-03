# Original Eve recovery under a reduced AMD CPU capability profile

`--amd-conservative-cpu` is an opt-in kernel-boot profile for the existing
native Windows backend. It retains `AuthenticAMD` and the underlying CPU
signature. It clears only:

| CPUID field | Removed advertisement | Original Eve source behavior |
| --- | --- | --- |
| `80000001.ECX[9]` | OSVW register interface | Uses family/model/stepping erratum fallback |
| `80000007.EDX[8]` | Invariant TSC guarantee | Does not derive CONSTANT_TSC/NONSTOP_TSC from that flag |

These are explicitly reduced virtual capabilities, not an assertion that the
physical Ryzen lacks those capabilities. The earlier [native contract probe](eve-cpu-contract.md)
established that WHP exposes the advertisements but leaves the OSVW/HWCR
interfaces unhandled. Eve's original `bsp_init_amd` uses CONSTANT_TSC to gate
its HWCR frequency check. This profile advertises no invariant-clock guarantee;
it does not implement HWCR, change the TSC counter, change its rate, or spoof
an Intel CPU. No further bits are automatically removed when execution fails.

The shared helper programs two `WHV_X64_CPUID_RESULT2` masks. The native probe
executes CPUID and checks all other bits of four relevant leaves against an
unmodified partition. The VM rejects this profile unless its created VP reports
AuthenticAMD, and rejects the option for firmware, self-test, or probe modes.
Unsupported WHP property configuration fails instead of falling back to an
unreported CPU identity. Existing invocations without the option are unchanged.

## Diagnostic stops versus architectural faults

`--trap-unhandled-msrs` remains available and unchanged in purpose. With the
new CPU profile it stops the original Eve kernel at TSEG-address RDMSR
`c0010112`, RIP `ffffffff8109c550`. The original `bsp_init_amd` uses
`rdmsrl_safe` for this access. A stop before the instruction is handled does
not prove that the kernel cannot handle the architectural exception.

The native synthetic probe verifies that default WHP behavior, without MSR
exit interception, raises #GP for OSVW length/status, HWCR, and TSEG-address
reads. No successful zero response is supplied by CrOS-Box. Consequently the
new CPU profile does not force MSR interception: normal execution lets the
unchanged kernel handle architectural faults. An explicit diagnostic request
still stops before the fault is delivered. STRAP0 and ASF01 stop behavior is
unaffected.

## Original-guest result

With the original Eve KERN-A, original recovery arguments plus existing serial
diagnostics, a read-only source image, and the new CPU profile:

- Original NVMe discovers the disk and all twelve partitions.
- The original kernel executes recovery `/init`.
- Original frecon starts and reports no monitor, running headless.
- The bounded run reaches its host deadline without a kernel panic.

The source-image and kernel hashes match before and after execution. No writable
target, TPM state, or GPU is attached. This is **recovery boot**, not installation,
normal installed ROOT-A/dm-verity boot, serial login, DRM initialization, or a
graphical desktop. No boot-time feature overrides or custom initramfs were
added to Google's kernel arguments; the change is in virtual CPU configuration.

The first normal-fault run reports unchecked RDMSR/WRMSR faults at NB_CFG
`c001001f`. Original
[amd_bus.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/arch/x86/pci/amd_bus.c)
reads it and attempts to enable extended CF8 configuration. Its SHA-256 is
`a7cd975e1ac7560594cbc68d9701d8695873f1056a636d27d0661222a3f96a7b`.
The faults remain visible; successful extended CF8 operation is not established.
The kernel also fails PIT-based TSC calibration, uses PM timer calibration,
and later marks TSC unstable before switching to `acpi_pm`. These are real
remaining platform/timing limitations, not a clean CPU compatibility result.

## Regression and reproduction

`tests/test_eve_cpu_policy.py` checks option restrictions, runs the native
CPUID/fault probe, and tests three original recovery configurations:

1. Default CPU plus diagnostic stop: OSVW length remains the first stop.
2. Reduced CPU plus diagnostic stop: TSEG address becomes the first stop.
3. Reduced CPU with architectural faults: NVMe partitions, `/init`, and headless
   frecon are observed, with no invented MSR completion.

The native probe has default, OSVW-only, reduced-capability, and reduced/default-
fault variants. The TSC-mask assertion first failed when the second mask was
absent, then passed with the complete two-field policy. Default-fault tests
expect #GP rather than successful reads for all four unsupported MSRs.

The original command, source hashes, executable/log hashes, and results are
recorded by the regression in `logs/eve-policy-regression.json` and retained
in [the validation evidence](eve-conservative-evidence.json). The test is
included in `scripts/test-windows.ps1`. The complete suite passed with process
status 0, exit-file value 0, and the final success marker in
`logs/native-suite-eve-cpu-policy.log`. Both preserved original Gumboz installed
boots reached TPM readiness and serial login. STRAP0 and ASF01 checks passed.
The Link MSR-stop test now expects the additional extended-feature CPUID leaf
and verifies that the default profile still advertises OSVW and invariant TSC.

Next inspect the original VirtIO graphics userspace requirements and implement
the matching virtual PCI/virtqueue/GPU contract. Recovery boot removes the
initial CPU barrier for that investigation; it does not resolve installed
platform identity, TPM transport, timers, graphics, or authentic firmware boot.

# Original Picasso x86 bootblock execution

CrOS-Box can now execute the unmodified Gumboz x86 bootblock from its documented
DRAM reset entry. It reaches POST codes `01`, `10`, `A0`, `A2`, reads AMD `TOP_MEM`
as `0x20000000` (512 MiB), then faults on an AMD fixed-MTRR write at `0x02035a64`.
It has not reached romstage, depthcharge, or a kernel through this path.

## Board-specific entry contract

The [Family 17h documentation at the bundled coreboot revision](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/Documentation/soc/amd/family17h.md)
describes PSP initialization before the x86 core starts: DRAM training, firmware
selection, BIOS-image decompression, APOB/shared-memory preparation, then release
of x86 reset with a redirected CS shadow base. Starting the raw SPI image at the
conventional `0xfffffff0` would not reproduce this board's bootblock entry.

The original AP image's BIOS directories contain:

| Field | Value |
|---|---|
| Directory offsets | `0x105000`, `0x405000`, `0xf26000` |
| Reset image type | `0x62` |
| Entry flags | `0x000b0062` (reset, copy, compressed) |
| Compressed source addresses | `0xff131300`, `0xff431300`, `0xfff52300` |
| Destination | `0x02030000` |
| Decompressed size | `0x10000` |
| CS shadow base / limit | `0x02030000` / `0xffff` |
| Initial CS:IP | `0xf000:0xfff0` |
| Physical reset entry | `0x0203fff0` |

The three bootblocks decompress to identical 65,536-byte images with SHA-256
`39ec8f63fb484c7fa8e14269670ec9d81a187cd68d01bbe869e58289235d6369`.
`extract_picasso_bootblock.py` validates the pinned AP hash, each BIOS directory's
Fletcher-32 checksum, the board-specific fields, and bounded zlib decompression.
It refuses to overwrite a differing output file. Layout and compression are
derived from the matching `amdfwtool.c` and `amdcompress.c` source, not a universal
Chromebook firmware layout.

## Reproduction

```powershell
python vmm/tools/extract_picasso_bootblock.py
vmm/build/cros-box.exe --picasso-bootblock images/gumboz-stock-bootblock.bin --flash-readonly images/gumboz-stock-ap.bin --run-seconds 3
```

The current run returns 1 on #GP at `WRMSR`, with `RCX=0x250` and
`EDX:EAX=0x1e1e1e1e1e1e1e1e`. This agrees with `set_caching()` in the matching
Picasso `bootblock.c`: after reading TOP_MEM it programs fixed MTRRs using
write-back memory type plus AMD RdDram/WrDram bits. That value is not accepted by
WHP's current virtual processor. Dropping the routing bits or ignoring the write
would not implement those semantics; this dependency remains unfinished.

### Fixed-MTRR decoder groundwork

`vmm/src/amd_mtrr.c` now models the eleven fixed-range register banks and the
two fixed-range SYSCFG controls and low-DRAM enable, using the
[AMD Family 17h Models 00h-2Fh OSRR, revision 3.03](https://www.amd.com/content/dam/amd/en/documents/processor-tech-docs/programmer-references/56255_OSRR.pdf).
It preserves hidden RdDram/WrDram bits when modification is disabled, masks them
on reads, rejects writes of one to those fields while disabled, and decodes
independent read/write attributes across the fixed ranges. Reserved fields and
invalid memory types reject the entire write without changing state. Reset
chooses zero for the fixed-bank contents whose hardware reset values are unspecified.

This is a standalone decoder with permanent native tests, **not yet connected
to WHP MSR interception or guest memory mappings**. Its route result is only the
fixed-range extension attribute, not a complete physical-memory routing decision.
The destination helper applies both MTRRdefType enable gates and TOP_MEM when
SYSCFG bit 20 is enabled, for a profile with disabled IORRs and no RAM above 4 GiB.
With fixed MTRRs applicable but SYSCFG fixed extensions disabled, it selects
MMIO, as specified in section 7.9.1 of the
[AMD architecture manual, volume 2](https://www.sra.uni-hannover.de/Lehre/SS24/V_BSB/doc/amd64_manual_vol2.pdf).
Other SYSCFG controls are rejected until implemented. Integration still requires
the remaining variable DRAM/IORR rules and independent
read/write routing to RAM versus platform MMIO. The original firmware therefore
still stops at the same WRMSR; this change does not establish further boot progress.

### WHP memory-routing prerequisites

`vmm/tests/test_whp_memory.c` executes real guest loads, stores, and instruction
fetches against a page whose permissions change while retaining the same virtual
CPU. It checks the access result, exit address/type, backing bytes, and permission
revocation. The full Windows suite runs it with a ten-second process timeout.

On this host, WHP accepts read-only and read/write mappings but rejects write-only
mapping flags with `E_INVALIDARG`. A zero-access mapping was also rejected during
the initial probe; the permanent test uses explicit `WHvUnmapGpaRange` instead.
Explicit unmapping reliably traps all three access types. The write-only test
also permits hosts which support that flag, but then requires actual guest read
denial and write success; it does not infer support from an accepted API call.

Consequently, the future RdDram=0/WrDram=1 integration must support an unmapped
page with direction-sensitive emulation. It must route reads to platform MMIO
and writes to the DRAM backing, not grant read permission merely to permit writes.
Execution from MMIO also needs an explicit device/unsupported-access policy.
This test establishes the WHP primitives only; it does not yet test the AMD
register-to-mapping connection or a complete memory-routing implementation.

The current `windows.c` emulator memory callback falls back to `guest_ptr` for
addresses inside allocated RAM. Before enabling these MSR writes, that callback
must consult routing before the RAM fallback, including accesses spanning routing
boundaries. Otherwise a correctly trapped MMIO-routed access would incorrectly
read or write RAM. Fixed-range applicability also depends on both enable bits in
MTRRdefType (`0x2ff`, bits 11 and 10), per the OSRR fixed-MTRR descriptions; the
destination helper now resolves those two enable gates, but remains disconnected
from the running VM.

### WHP MSR interception limitation

An attempted integration failed before guest execution: setting
`WHvPartitionPropertyCodeMsrActionList` succeeded, but `WHvSetupPartition`
returned `0xc0350006` when the list included fixed MTRRs, MTRRdefType, or SYS_CFG.
The attempted runtime integration was removed; the existing diagnostic entry
still runs and reports the original fixed-MTRR #GP.

`vmm/tests/test_whp_msr_actions.c` isolates each requested register in a fresh
partition. On this host, all eleven fixed MTRRs, MTRRdefType (`0x2ff`), and
SYS_CFG (`0xc0010010`) reject interception at setup: thirteen unavailable
registers. IORRs (`0xc0010016` through `0xc0010019`), TOP_MEM, and an unknown
control register permit it. For accepted registers, the probe actually executes
both RDMSR and WRMSR and requires an MSR exit with the correct index/direction.
The capability test can pass while reporting unavailable registers; it does
**not** assert that this CPU backend can run the board's firmware contract.

This changes the next implementation decision: direct WHP MSR interception is
not sufficient here. Handling only the fixed-MTRR write's #GP would leave
SYS_CFG and fixed-register reads controlled by WHP, inconsistent with a separate
AMD model. A faithful solution needs a CPU execution path that can control all
these instructions (for example, interpreting the original firmware instructions
with an explicit CPU state), or another Windows CPU backend with the necessary
interception support. Guest instruction patching and fake successful writes are
not substitutes. A [native partial interpreter](native-firmware-cpu.md) now
executes the original reset sequence through the protected-mode transition; it
does not yet reach or implement those MSR instructions.

## Partial AMD MSR support

Only the Picasso diagnostic path enables [WHP MSR exits](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/msraccess)
for registers the hypervisor does not handle. CrOS-Box implements the read side of
TOP_MEM (`0xc001001a`) from the actual allocated and mapped RAM size, requiring
8 MiB alignment and at most 4 GiB of low RAM. The RDMSR result is written to
zero-extended EDX:EAX; execution advances by the instruction length WHP reports.
This is the memory boundary expected after the omitted PSP initialization, not
an assertion that PSP firmware configured it.

The real register is writable, but DRAM remapping writes are **not implemented**;
they stop this diagnostic VM with an explicit error. Other unhandled MSRs also
stop it rather than receiving a fabricated successful zero. Hypervisor-handled
MSRs are not all intercepted or proven board-compatible.

The diagnostic path also intercepts #GP to report its vector, error code, RIP,
RAX, RCX, and RDX before the early firmware's absent exception handler turns it
into a triple fault. It stops on that exception; it is not a full guest exception
delivery implementation. The direct-kernel path retains its existing behavior.

This mode loads the original bytes into guest RAM and initializes a real-mode
entry. It does not call the Linux loader or inject its synthetic ACPI tables.
POST writes to port `0x80` are logged. The firmware contains no serial-console
support in its extracted configuration, so UART silence alone is not a failure
indicator. No firmware instructions, kernel, or guest root files are patched.

The loader reproduces only the x86 entry after decompression. **It does not execute
the PSP, fabricate a successful PSP verification, or provide valid APOB/vboot
shared state.** It also does not enforce the offline signature checks on this
entry path. Required MSR/platform semantics and the earlier PSP security chain
remain unfinished. The new option is explicitly diagnostic, not a complete
Chromebook firmware boot mode.

## Regression evidence

`windows_integration.py` tests a synthetic 64 KiB fixture for real-mode IP wrapping,
UART execution, repeated hardware reset, invalid lengths, and bounded runtime.
The fast-reset test exposed timer-thread starvation; the main execution loop now
also checks the original absolute deadline. This prevents immediate reset loops
from extending execution indefinitely.

A separate test extracts and executes the original image, requiring the four POST
milestones and the successful TOP_MEM read. A synthetic guest additionally checks
both halves of the RDMSR result and verifies that unknown reads and unimplemented
writes stop before a success marker. The original-image test permits the currently
reported firmware failure; it proves
only execution to this checkpoint. The normal kernel, TPM, flash, signature, and
installed-root tests remain enabled in the full Windows suite.

Recorded evidence: `logs/picasso-bootblock-inputs.json`,
`logs/picasso-bootblock.log`, `logs/native-suite-picasso.log`, and
`logs/native-suite-topmem.log`.

# Why the Link kernel reads AMD HWCR

The current WHP loader diagnostic boots Google's original Link kernel on the
default AMD-backed virtual CPU. It does not attach an Intel Link machine
profile. The observed HWCR read is consistent with the identity exposed by
that diagnostic machine; it is not a requirement to emulate AMD HWCR in an
Intel Link profile.

The opt-in `--trap-unhandled-msrs` path now queries CPUID on the same partition
and VP immediately after the unhandled MSR exit, before cleanup. It does not
modify CPUID, service the MSR, advance RIP or resume execution. Four raw leaves
are logged, including vendor, signature, feature flags and invariant-TSC
information. Query failure remains explicit and makes the diagnostic test fail.

| Same-VP observation | Value |
| --- | --- |
| Vendor | AuthenticAMD |
| Leaf 1 signature | 00A60F12h |
| Family/model/stepping | 19h / 61h / 2 |
| Leaf 80000007h EDX | 00000100h (invariant TSC) |
| MSR read | C0010015h |
| Stopped RIP | FFFFFFFF8154D8ABh |

The pinned kernel's `common.c` reads the vendor string and selects its CPU
callbacks. Its AMD descriptor matches `AuthenticAMD`; `bsp_init_amd` reads
HWCR when constant-TSC and family/model conditions apply. This virtual CPU
satisfies those conditions. The matching source revision is
4e8877d9fb53d62ccb8f1be73f3d11452f6fb495; source hashes are checked by the audit.
This source correlation accompanies the original instruction bytes, rather
than relying on a guessed symbol name in the stripped ELF.

`python vmm/tools/audit_link_cpu_identity.py` verifies the recovery-image hash,
validates its primary GPT, re-extracts KERN-B and compares it byte-for-byte
with the booted file. It decompresses the pinned original ELF and maps the
fault address through its load segments. Bytes `b9150001c00f32` encode
`mov ecx, 0xc0010015; rdmsr`. It also checks diagnostic log/executable hashes
so an older run cannot be silently paired with a rebuilt executable.

The kernel hash remains
c774d88b666f65c9bb4e3076069eaddea70438cfaa1aee87c57cd5e67169e105.
The diagnostic command and complete queried feature words are recorded in
`logs/link-msr-stop.json`; joined provenance is in
`logs/link-cpu-identity-audit.json`. These are current-host observations, not
portable Link CPUID defaults. Four leaves do not establish complete feature,
instruction, MSR or topology consistency.

## Consequence for implementation

The next Link CPU step is a deliberate Intel execution profile whose advertised
features, privileged-register behavior and execution backend agree. Merely
changing the vendor string or clearing constant-TSC to avoid this branch would
not establish that profile. The bounded `link_target_cpuid.h` provider belongs
to the separate firmware interpreter and is not attached to `windows.c`.
It explicitly must not be reused as a WHP capability ceiling.

Earlier investigations of AMD HWCR characterize the native diagnostic CPU;
they are not prerequisites for a genuine Intel Link profile. The existing
Intel-init/MSR capability findings in `link-loader-probe.md` remain relevant
to implementing that profile. AHCI discovery, disk reads and root mounting
still require a complete platform attachment after CPU initialization works.

Validation: the expanded diagnostic failed against the old executable because
no CPUID samples were logged, then passed both tests after rebuilding. Review
found no blocking issues. The checks retain the original stopped RIP, failure
exit and absence of emulated MSR completion.

The full native Windows suite completed with exit 0 and its final success
marker in `logs/native-suite-link-live-cpuid.log` (status in the adjacent
`.exit`). The joined provenance audit then passed against the suite's final
executable and fresh diagnostic output. This establishes the attribution,
not a working Intel profile, Link storage integration or root mount.

## Original Intel dispatch and compiled requirements

`python vmm/tools/audit_link_cpu_dispatch.py` locates both vendor descriptors
and their registration pointers in the original stripped kernel. It derives
the 64-bit structure offsets from the pinned kernel `cpu.h` layout and checks
the descriptor strings, vendor IDs and callback addresses. This supplies
binary attribution without assuming a symbol table exists.

| Original descriptor | Intel | AMD |
| --- | --- | --- |
| Address | FFFFFFFF817EEFC0h | FFFFFFFF817F00C0h |
| Early callback | FFFFFFFF8154D1B0h | FFFFFFFF8154D902h |
| BSP callback | Null | FFFFFFFF8154D885h |
| Registration pointer | FFFFFFFF81967440h | FFFFFFFF81967448h |

The observed HWCR instruction at FFFFFFFF8154D8ABh lies in the AMD BSP
callback. Its original prefix tests constant-TSC and family/model before
loading C0010015h into ECX and executing RDMSR. The Intel descriptor does not
select that callback.

The original Intel early callback independently establishes these operations:

| Requirement | Original instruction address |
| --- | --- |
| Read IA32_MISC_ENABLE (1A0h) | FFFFFFFF8154D1CCh |
| Conditionally clear its CPUID-limit bit and refresh capabilities | WRMSR at FFFFFFFF8154D1EEh; CPUID at FFFFFFFF8154D1F4h |
| Write zero to IA32_BIOS_SIGN_ID (8Bh) | FFFFFFFF8154D246h |
| Execute CPUID leaf 1 | FFFFFFFF8154D24Ah |
| Read BIOS-signature result and store EDX as microcode revision | FFFFFFFF8154D24Eh / FFFFFFFF8154D250h |
| Read MISC_ENABLE again and test fast-string bit 0 | FFFFFFFF8154D31Fh / FFFFFFFF8154D321h |

The existing `intel_misc` component implements only CPUID-limit transitions
from an explicitly supplied snapshot. It is not a complete MISC_ENABLE owner,
and no BIOS-signature lifecycle owner is currently attached to the WHP kernel
path. A successful write acknowledgement at 8Bh alone would not satisfy the
compiled write/CPUID/read sequence. A borrowed microcode revision also would
not prove the backend implements that CPU's behavior.

`link-cpu-dispatch-evidence.json` records the checked original bytes and source
hashes. The focused audit passed. This update changes no runtime behavior and
does not execute the Intel callback; the full suite was not rerun. The next
profile implementation must account for these operations and its advertised
features together, before attempting original-kernel AHCI discovery.

## BIOS-signature contract and remaining backend requirement

Intel SDM volume 4, revision 335592-072US, table 2-2 labels 8Bh read-only,
but also recommends clearing its upper field before CPUID. Its lower 32 bits
are reserved; the upper 32 bits report the update signature. Intel's
[SDM documentation changes](https://cdrdv2-public.intel.com/671294/252046-sdm-change-document.pdf)
describe the register as R/W and retain the zero-preload sequence. Thus the
older RO label alone is not evidence that the original kernel's zero write
should fault.

The [Intel initialization description, section 9.11.7](https://www.intel.com/content/dam/support/us/en/documents/processors/pentium4/sb/25366821.pdf)
explains that CPUID deposits the loaded update's signature; without an update,
the register remains unchanged. Clearing this reporting register does not
unload microcode. This older description corroborates the sequence, but does
not establish Link-specific reset state or all supported writes.

A future implementation must distinguish the reporting latch from the
backend's update state. A synthetic revision, borrowed hardware revision, or
zero interpreted as an established no-update state would not characterize the
current AMD WHP backend. No revision or reset value is selected here, and no
microcode-update operation is acknowledged. The original Intel instruction
sequence remains a requirement, not an executed integration result.

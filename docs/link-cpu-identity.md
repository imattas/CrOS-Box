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

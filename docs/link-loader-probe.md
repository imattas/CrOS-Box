# Original Link kernel: loader probe, not AHCI integration

On 2026-11-18, ran the preserved KERN-B kernel on the existing Gumboz development
harness, with no disk, target, flash or TPM state attached. This is deliberately
not a Link hardware profile. The original command line was retained except for
serial/early-console output; its `%U` placeholder remains unresolved.

Kernel SHA-256:
`c774d88b666f65c9bb4e3076069eaddea70438cfaa1aee87c57cd5e67169e105`.
Exact command and scope: `logs/link-existing-harness-probe.json`.

Before the fix, execution stopped at `0x100010` after one VM exit. The preserved
kernel bytes there are `8e d8` (load DS); the preceding instruction loads selector
`0x18` into EAX. The Windows loader supplied cached segments with different
selectors and no corresponding guest GDT. Log: `logs/link-existing-harness-probe.log`.

The [Linux 32-bit boot protocol](https://www.kernel.org/doc/html/latest/arch/x86/boot.html#bit-boot-protocol)
requires flat code/data descriptors at selectors `0x10`/`0x18`, a loaded GDT,
matching segments, interrupts disabled and zeroed EBP/EDI/EBX. The fix installs
the GDT at `0x30000`, immediately beyond the bounded command-line area, and sets
the Windows virtual processor's GDTR and entry registers accordingly. It does
not set KEEP_SEGMENTS to avoid the reload and does not patch guest bytes.

Repeating the same command now prints decompression, ELF parsing, relocation
completion and `Booting the kernel.` It then reaches the 12-second deadline.
Log and executable hash: `logs/link-gdt-probe.log` and `.json`.
No PCI enumeration, AHCI binding, disk discovery or root mount was observed.

The permanent `test_link_loader.py` checks this exact original-kernel entry path,
with a bounded run and no writable attachments. Component tests check the guest
GDT bytes. These are loader evidence only. Next work is early kernel execution
and a separately identified AHCI attachment capable of recording real guest
transactions; fabricating a controller response would not satisfy that gate.

Validation: full native Windows suite exited 0 on 2026-11-18, including the
original Link loader test and existing Gumboz installed-system regressions.
Log: `logs/native-suite-link-gdt.log`. The GDT component assertion failed before
the fix, and the original Link probe reproduced the pre-fix segment-load stop.

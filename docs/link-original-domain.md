# Original Link domain constraints

The original stage contains a domain operations table at 11F3D0h with
read-resources target 10E3CCh and set-resources target 101635h. The read routine
matches the published `pci_domain_read_resources` algorithm. Its unchanged
instructions create two resource records through the original allocator:

| Index | Limit | Flags | Base / size |
| --- | --- | --- | --- |
| 10000000h | FFFFh | 40040100h: I/O, subtractive, assigned | 0 / 0 |
| 10000100h | FFFFFFFFh | 40040200h: memory, subtractive, assigned | 0 / 0 |

These are broad domain constraints. The assigned flag on these domain records
does not assign child BARs, reserve fixed platform ranges, establish RAM layout,
or make every address within the limits available. In particular, the earlier
SATA discovery records remain a separate, unassigned result.

`whp_link_domain_probe.c` executes this routine under WHP with the original
domain pointer 13EF14h. It supplies no hardware responses and rejects any exit
other than the expected return HLT. The original code creates the linked list
at 156000h. The host checks its two records, limits, flags, indexes, zero
base/size, links and zero alignment/granularity.

The original stage is mapped unchanged in zero-filled RAM. A synthetic external
stack and return sentinel isolate the callback. Only guest-written changes to
the allocator cursor at 11F80Ch and domain resource pointer at 13EF48h are
permitted within the initialized stage; all other initialized bytes must remain
unchanged. The stack and EBX/ESI/EDI/EBP must be restored.

`test_link_domain_callback.py` verifies the original image/stage hashes and
entry disassembly, enforces a ten-second timeout, invalidates old success,
and records source, executable and output hashes. The Windows build compiles
the probe before running it. Detailed evidence is in
`logs/whp-link-domain-probe.json` and `.log`.

The later original set-resources routine begins by reading configuration
offsets ACh, A8h, BCh, A4h and A0h through the original config-read helper.
Static disassembly at 101635h corroborates the published TOUUD, TOLUD and TOM
read sequence. That is static evidence, not executed register readback. The
published northbridge code additionally uses ME, graphics, TSEG and PCIe
configuration reservations. Those inputs must agree with the virtual memory
map before a complete original allocator/programming sequence can be claimed.

Reproduce the focused callback with
`python vmm/tests/test_link_domain_callback.py` after the Windows build.
Source context is the pinned original AP/stage used by the other Link callback
probes and the published coreboot revision
`4bef46f6aa2be4e5ede97541673685ff6e1c3795`. The latter differs from the embedded
firmware revision; no exact-source equivalence is assumed.

This is isolated original callback execution. Original resource assignment,
firmware boot, Verified Boot handoff, Link kernel storage discovery and desktop
remain unproven.

Validation: full Windows suite passed with exit 0 and final success marker in
`logs/native-suite-link-domain.log`; the adjacent `.exit` file records status
and its wrapper was confirmed terminal. After a comment-only clarification of
the mutation scope, the focused probe was rebuilt and passed again, refreshing
its current source/executable evidence. No execution logic changed.

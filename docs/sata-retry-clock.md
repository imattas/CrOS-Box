# Explicit host wait entry and SATA retry timing

The handshake now tracks a separately supplied host wait-entry event for
COMINIT or COMWAKE. `sata_handshake_retry_begin` records the current modeled
time and generation; `sata_handshake_retry_status` observes elapsed time without
changing any state. The interval must meet SATA 3.0 section 8.4.1's lower bound
of 10 ms (30,000,000 existing one-third-nanosecond ticks). This lower bound is
not a measured Intel ORM interval and is not selected automatically.

The event belongs to the host-state owner. The serialized paired exchange is
not a complete host PHY state machine and cannot infer HP2/HP5 entry from its
transmitter phases. In particular, Table 51 HP1 note 3 permits COMRESET
transmission to overlap departure from HP1. Reset-request negation can precede
the end of the train. An initial implementation inferred entry at the end of
that train; source review identified the error, and it was corrected before
commit. A regression explicitly releases held reset, starts the wait event,
finishes the missing-peer train, and checks the deadline from the earlier event.

No future or backdated timestamp is accepted. Duplicate same-wait events keep
the original timestamp. The owner must deliver the first event at the actual
state transition; the helper cannot recover an event the owner delivered late.
Actual COMINIT/COMWAKE qualification cancels the missing-signal timer before
negation. Reset assertion and restart also cancel it. Waiting through a failed
exchange uses the explicit idle-clock API; reading timer status never advances
time. Elapsed-time subtraction avoids overflow from adding an interval to an
absolute timestamp. Stale generations and intervals shorter than 10 ms reject.

DUE is an observation, not a synthesized reset or response. The owner still
needs a correct retry policy, coordinated ATA/receiver/PHY state changes and
cancellation of stale work. The paired model does not implement low-power
resume: Table 51 distinguishes ResumePending=1, which must not be converted
into the cold-initialization COMRESET action. No PCS ORM support or production
runtime attachment is added here. Unsupported paths remain explicit.

Source: preserved SATA 3.0 Gold specification, PDF pages 321–322, extracted in
`downloads/sata-retry-clock-source.txt`. Tests in
`vmm/tests/test_sata_handshake.c` cover all four failed paired-exchange phases,
explicit wait origin, repeated events, deadline boundaries, longer intervals,
qualification cancellation, held reset, reset release, restart generations and
maximum representable time. These run in the full Windows suite. Passing them
is component evidence, not original firmware execution or Link disk discovery.

Subsequent optional PCI ORM integration is documented in `ahci-pci-retry.md`.
Its modeled failed-train support does not remove the broader recovery limits
described above.

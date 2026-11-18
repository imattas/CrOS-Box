# Original firmware SMBus initialization

Continue inline under existing authorization. PM00 provides shared indexed/MMIO
state, with bits15:8 and bit4 routing SMBus/ASF I/O independently of PM04 MMIO.
Keep controller behavior in amd_smbus, separate from LPC/PM decode registers.
Use pinned e6103af7ae early initializer, smbus.h and acpimmio_map.h. AMD55072
corroborates common FCH status and timing semantics, not Picasso reset values.

- Add byte-only host-status W1C, SMBus slave-status W1C/initialize and timing.
- ASF host status has its own mask; ASF01 is undocumented in this reference,
  so reject until its board-specific contract can be established.
- No transaction, IRQ, slave addressing or physical timing claims; unknown
  accesses reject. Initial idle state and timing B0 are diagnostic choices.
- Test real alias routing, relocation, independent decode gates, W1C/RO state,
  invalid accesses and no mutation, and limited S3 boundary.
- Run original cold/resume bytes, record actual next stop, review, full suite.

Implemented and validated: separate controller, PM00 aliases/routing, PM04
independence, status semantics and strict unsupported access handling.
Original cold/resume stop: ASF01 write at FED80901, IP020351E9,1326/1832 steps.
Static review found no actionable defects. Full native Windows suite passed
in logs/native-suite-firmware-smbus.log. ASF01 semantics remain unresolved.

# Original firmware ROM prefetch control

Execute inline. Pinned e6103af7ae lpc_util.c sets D14F3xB8 bits24 (host) and23
(USB). Implement only those controls and preserve failure atomicity. Initial
prefetch-disabled state is diagnostic, not a physical reset claim.

- [x] Add immutable-ROM read-ahead model with independent host/USB requesters,
  disabled bypass, configuration invalidation, and bounds/data-preservation tests.
  Its 64-byte buffers are internal software policy, not measured Picasso cache
  geometry or timing. No USB controller or actual USB traffic is claimed.
- [x] Connect B8 and host ROM reads to the model; test partial register accesses,
  rejection, decode/range gating and S3 restrictions after configuration changes.
- [x] Execute original cold/resume firmware, inspect next stop, update evidence.
- [x] Run full Windows suite, review and commit.

Original execution also required reverse CMP, SETcc and byte INC/DEC. Added
1,176 CMP, 4,704 SETcc and 2,048 byte INC/DEC native-oracle cases. The final
checkpoint is IN CD7 with PM index07 at IP02034270:1191 cold/1697 resume steps.
Pinned mmio_util.c confirms this is the high byte of the PM04 decode word;
original code next sets bit1 for ACPI-MMIO decode. Independent static review
found no actionable defects. No USB-controller or original ROM-read claim.

Full Windows suite passed: `logs/native-suite-firmware-prefetch.log`.

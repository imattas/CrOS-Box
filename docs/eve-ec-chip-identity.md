# Eve EC identity evidence and next independent flash work

The original flashrom diagnostic remains stopped at GET_CHIP_INFO (`0x0005`).
This investigation adds evidence and an original-code characterization test;
it does not add a native identity response or claim successful identification.

## New published part evidence

ChromiumOS EC commit
[`af4b1bd93dff07af0bfaf83f089d3a44c002f16b`](https://chromium.googlesource.com/chromiumos/platform/ec/+/af4b1bd93dff07af0bfaf83f089d3a44c002f16b)
identifies an NPCX586G in its description of an Eve watchdog problem. The immutable
commit metadata was fetched directly from Gitiles, rather than relying on a
search excerpt or mutable branch head. Its downloaded JSON SHA-256 is
`a1ad7b6ae40a88700c44e93677c705f393269de1de4f56283b2cf509a7500855`.

This is useful board/part evidence. It does not disclose the mask-ROM revision
byte, provide a raw register trace, identify the physical board revision used,
or establish an exact hardware/firmware pairing with our older recovery image.
The newer watchdog change is not applied to Google's original firmware.

The pinned original [NPCX system source](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/chip/npcx/system.c)
maps vendor code `0x20` to Nuvoton and device code `0x16` to NPCX586G. Combining
that mapping with the new part evidence supports a candidate vendor/device
identity; it is not a measured readout of either register on matching hardware.
The revision byte at `0x00007ffc` remains unestablished. The external firmware
image and its build version cannot substitute for this internal-ROM byte.

## Original executable contract

Run `python vmm/tests/test_ec_chip_info_original.py` from the repository root.
The test verifies the preserved EC member provenance, locates command 5 in both
original command tables, and executes each unmodified Thumb handler with code
and identity fixtures mapped read-only. It supplies synthetic vendor/device
inputs `0x20`/`0x16` and sweeps all 256 possible revision bytes under two retained
reply-buffer patterns, for **1024 passing cases**.

Every case requires exactly these external byte reads, in order:

| Address | Width | Meaning |
| --- | --- | --- |
| `0x400c1020` | 1 | Vendor ID |
| `0x400c1022` | 1 | Device ID |
| `0x00007ffc` | 1 | Internal ROM revision |

The result is 96 bytes with three 32-byte string fields. For these fixtures they
contain the vendor, NPCX586G, and `A.xx` using lowercase hex. Copying stops at the
terminator; field tails and reply backing bytes after byte 95 remain unchanged.
No helper function or firmware instruction is replaced. Code remains unchanged.

Two negative controls omit the revision-ROM mapping. Each faults on exactly the
one-byte read at `0x00007ffc` and does not return a completed command. This proves
the tested handler requires that input; it does not discover its physical value.
All revision sweep values are fixtures, not candidate hardware measurements.

## Independent original-tool route

A separate diagnostic boot executes the original
`ectool --interface=dev flashprotect` without modification flags. It reaches
GET_CMD_VERSIONS version 1 for FLASH_PROTECT (`0x0015`) without requesting chip
identification first. The native model stops explicitly at that unimplemented
version query; no protection reply or state change is claimed. Flashrom later
in the diagnostic script is not reached. Source kernel/image/AP/EC hashes remain
unchanged, and host exit is 1 at the stop.

The original RO table has FLASH_PROTECT handler `0x10092401`, the RW table
`0x100932f5`; both advertise version mask `0x3`. This table inspection identifies
the next contract to test, not an implemented protection state machine.

This route permits independent progress toward installation while chip identity
remains unresolved. Next, characterize the original protection handler and NPCX
flash-protection implementation: WP input, volatile lock state, persistent
at-boot policy, reset transitions, valid/writable flags, and actual backing-store
enforcement. Do not simply advertise mask 3 and return a convenient zero flag set.
Programming/erasing and firmware updates still need real state transitions.

The subsequent [flash-array foundation](eve-ec-flash-array.md) implements staged
backing-memory effects and protection enforcement as a separate component. It
does not yet complete the native protection query or supply missing chip identity.

## Validation limits

The new original-handler test passed, as did the 36-case geometry comparison and
the existing original-userspace regression, which preserves flashrom's chip-info
stop. The read-only protection diagnostic supplies new guest evidence of an
independent discovery path, not a successful protection command.

No production device code changed. The complete Windows suite was not rerun;
the previously passing suite at `913ed3a` remains the latest full-suite result.
Exact source and log hashes and the diagnostic command are retained in
[the evidence manifest](eve-ec-chip-identity-evidence.json). Graphical login,
installer completion, EC firmware execution and authentic firmware boot remain
unachieved. STRAP0 and ASF01 behavior is unchanged.

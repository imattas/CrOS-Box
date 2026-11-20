# Original Link resource-discovery callback

The isolated WHP harness now executes the original callback at 10E3A6h,
referenced by the original SATA driver's read-resources operation. The callback
calls 10E229h for six BARs, then tail-calls 10DEDDh with configuration offset
30h. It uses the original allocator and resource-list routines; the host does
not supply completed resource records or replace guest functions.

The first run reached all six BARs, then stopped at the unsupported ROM-field
read at 30h. That exposed a missing documented configuration-space behavior.
Intel 326776-003 section 14.1 marks unlisted addresses reserved; its register
map omits 30h–33h. PCI Local Bus 2.3 section 6.1, printed page 194 / PDF page
208, requires reserved registers to read zero and ignore writes. The code now
applies that rule to this range only, behind the existing capability binding.
This does not authorize zero values for unknown fields of implemented registers,
such as AF capability byte B3h.

Source URLs, hashes, and derivation are recorded in
[pci-reserved-rom-evidence.json](pci-reserved-rom-evidence.json). The PCI-SIG
specification copy comes from a public mirror; its revision/date agrees with
the publisher's catalogue. The source rule is independently inspectable in
`downloads/pci23-reserved-config.txt`. Unit coverage includes aligned byte,
word and DWORD accesses, ignored writes, malformed accesses, and neighboring
unsupported fields.

After that change, the unchanged original callback completes in the harness.
It issues 49 configuration-data transactions through the actual AHCI adapter:
an initial read and six probing/restoration operations for each of six BARs
and the ROM field. Unexpected addresses, directions, widths, values or model
errors fail the test. The callback creates this linked resource list:

| Index | Size | Limit | Type | Alignment/granularity (log2) |
| --- | --- | --- | --- | --- |
| 10h | 8 | FFFFh | I/O | 3 |
| 14h | 4 | FFFFh | I/O | 2 |
| 18h | 8 | FFFFh | I/O | 3 |
| 1Ch | 4 | FFFFh | I/O | 2 |
| 20h | 32 | FFFFh | I/O | 5 |
| 24h | 4096 | FFFFFFFFh | Memory | 12 |

The linked list ends after BAR5, with no ROM resource. Base fields remain zero
because this is discovery, not resource assignment. BAR register values are
restored. The component fixture uses a 4 KiB ABAR, not a measured Link aperture.

The original initialized stage is copied unchanged. Guest code updates two
initialized data fields: its allocator cursor at 11F80Ch and the device's
resource pointer at 13F020h. The harness checks that all other initialized
stage bytes remain unchanged. Guest-generated resource records reside in
initially zero-filled RAM at 156000h; every field, next pointer and list length
is checked against the expected component resources. The published resource
structure layout is corroborating evidence from a different source revision,
not a claim that the embedded firmware's full source is available.

The harness also requires the return sentinel, restored stack, preserved
EBX/ESI/EDI/EBP, exactly 49 transactions, and restored configuration. The
Python wrapper pins the original image and stage, checks entry disassembly,
imposes a ten-second timeout and invalidates stale success before each run.
Run `python vmm/tests/test_link_resources_callback.py` after the Windows build.
The full Windows suite builds and runs it automatically. Detailed traces and
hashes are in `logs/whp-link-resources-probe.log` and `.json`.

`logs/link-resources-build-context.json` records the compile command from the
suite script and the helper, linked model sources, headers, executable and
build-script hashes observed after that compile/run block. This is build
context, not an independent attestation that any matching binary was produced
by a particular compiler. The suite orders a checked compile before the probe.

This is a single original callback operating on a partial virtual controller,
with a synthetic external stack, return sentinel and initialized RAM. It is
not a PCI bus scan, resource assignment, execution from reset, kernel-driver
binding, disk discovery or firmware-to-kernel handoff. Those milestones remain
unproven, including the original Link kernel's earlier HWCR stop.

Validation: focused tests passed, followed by the full native Windows suite
with exit 0 and its final success marker in `logs/native-suite-link-resources.log`.
The adjacent `.exit` file records status; the suite wrapper was confirmed terminal.

## Assignment is a separate original-firmware operation

`python vmm/tools/audit_link_resource_assignment.py` checks the hash-pinned
original set-resources operation at 10D932h. Its instructions test resource
flags against 40000000h at 10D94Dh; unassigned resources take an error-reporting
path that skips programming. The six records in the discovery trace contain
only I/O or memory type flags, so none meets that precondition.

The published `dev_configure` path first reads domain/child resources, computes
requirements, avoids fixed resources, selects memory-window bases, then runs
the allocator before calling the register-programming callbacks. Northbridge
resource handling also depends on chipset memory-map registers. The matching
published source revision is not the embedded firmware's exact revision; the
assignment guard itself is independently corroborated in the original binary.

The next useful step is to establish coherent domain windows and reservations
for original allocator execution. Writing addresses or ASSIGNED flags into
guest records from the host would skip that step and would not demonstrate
firmware allocation. The audit records source URLs/hashes, original guard
instructions and discovery-witness hashes in
`docs/link-resource-assignment-audit.json`.

This audit changes no device or guest behavior. Its reproduction passed; the
previous full-suite result remains the latest device validation, rather than
a newly claimed suite run.

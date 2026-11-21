# Configured Comet Lake graphics memory

`cml_igd_memory` owns a validated configured-memory snapshot. It supplies
consistent host/GPU views required by the original Hatch discovery path without
reusing Link's incompatible size fields. It does not emulate firmware execution,
physical register reset defaults, or live guest configuration writes.

## Evidence-backed scope

The published coreboot reference revision
`f9e2befdbe719d212ef5d174ea2bcdcd01370dad` includes Intel's Comet Lake FSP header:

- `IgdDvmt50PreAlloc`: 0/1/2 select 0/32/64 MiB.
- `GttSize`: 1/2/3 select 2/4/8 MiB.

The Cannon Lake/Comet Lake shared platform initializer sets preallocation to 2,
with an explicit 64 MiB comment. A later mainboard callback can alter the FSP
configuration. These files are a published reference, not proof of the exact
Google AP firmware build or physical Helios initialized register values.

The implementation accepts enabled 32/64 MiB DSM layouts and 2/4/8 MiB GSM
layouts. Other sizes, including disabled profiles, remain unsupported. It does
not infer hardware validity from all 256 outputs of the original kernel's
size decoder. Sources and hashes are in `cml-igd-memory-evidence.json`.
The pinned kernel and matching Intel datasheet independently establish the
field placement and contiguous geometry; see
[the discovery contract](hatch-stolen-memory-contract.md).

## Behavior

Configuration takes GGC, TOLUD, BDSM, BGSM and installed RAM size. It requires
nonzero MiB-aligned bases, zero reserved GGC bits, a supported size combination,
TOLUD within installed RAM, `BDSM = TOLUD - DSM_size`, and
`BGSM = BDSM - GSM_size`. Failed configuration leaves the old snapshot intact.
These are supported-profile constraints, not claims that every rejected
combination is impossible on physical hardware.

Reads expose host GGC/BDSM/BGSM/TOLUD at 0x50/0xb0/0xb4/0xbc and GPU GGC/BDSM
at 0x50/0x5c. Byte lanes, widths and whole-register containment are validated.
Unknown offsets, malformed snapshots and invalid accesses fail without changing
the output. Boundary addresses are supplied without lock bits; the chosen
snapshot reports those flags zero. GGC's known low flags are preserved. No
write or reset handler is advertised. All host calls require serialization.

This owner does not reserve guest RAM, configure TSEG, protect DMA, establish
TXT/SMRAM policy or set the GPU ready. The eventual platform must install the
same reservations in its firmware memory map and enforce access policy before
enabling the bus. The snapshot is not yet attached to WHP PCI enumeration.

## Validation

Focused C tests cover all six size combinations, host/GPU equality, lane reads,
geometry mismatches, installed-RAM bounds, alignment, unsupported encodings,
invalid access/output preservation and rejection of subsequently corrupted state.

The existing pinned original-source probe now has an owner-backed mode. Its
PCI service shims call this model; the unchanged size/base/discovery functions
produce six matching reservation requests. E820 calls are recording fixtures,
not updates to a running guest. The original 512-fixture mode also still passes.
Both the C test and owner-backed source test are in the native Windows suite.

The complete native Windows suite passed on 2026-11-20 (process exit 0), recorded
in `logs/native-suite-cml-igd-memory.log`. Both freshly rerun Gumboz installed
ChromeOS paths reported `TPM ready` and reached `localhost login:`. Existing
STRAP0 and ASF01 stop regressions remain passing. Log hashes are recorded in
the evidence JSON. No original guest GPU initialization or graphical-login
result is claimed; these guest runs protect the existing AMD platform baseline.

Next: install actual matching memory reservations and coherent PCI-function
configuration before attaching the model to an original guest probe. Keep
unsupported flush, reset and live-write operations explicit.

The [direct-loader reservation path](boot-memory-reservation.md) now supplies
the memory-map side of that work and has been exercised by the original Hatch
kernel. It does not automatically attach this configuration owner; the platform
must still bind both views to the same layout and implement access policy.

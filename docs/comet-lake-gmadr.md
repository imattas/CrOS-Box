# Comet Lake linear graphics aperture

`cml_gmadr` joins the generic PCI memory BAR and Gen9 GGTT window to perform
real CPU-aperture reads and writes in guest RAM. It is an internal device
adapter, not an enumerated GPU or a WHP mapping.

## Evidence and scope

[Intel 615212-003](https://cdrdv2-public.intel.com/615212/615212-003.pdf),
sections 4.11 and 4.25 (printed pages 96–97 and 108–109), defines a prefetchable
64-bit GMADR BAR at PCI 0x18 and aperture sizing through MSAC at 0x62.
The canonical low-five-bit values 0, 1, 3, 7, 15 and 31 select 128, 256, 512,
1024, 2048 and 4096 MiB. High MSAC bits are scratch state. Address bits above
38 are stored but must be zero for supported address decoding.

The Intel Gen9 Memory Views PRM, printed pages 3–6, describes normalizing
external aperture addresses to zero-based graphics addresses, applying tiling
where applicable and translating through the GTT. The current adapter handles
linear requests and, subsequently, [Gen9 X/Y tiled requests](gen9-tiled-aperture.md).
The [fence model](gen9-fence-model.md) supplies the actual range and format;
the former caller-provided `untiled` boolean has been removed.

Pinned Hatch `intel_ggtt.c` at `a4b7ca125cbd` obtains the aperture resource in
`gen8_gmch_probe` and limits mappable size to the available GGTT in
`ggtt_probe_hw`. The 64–512 MiB sanity check elsewhere in that file belongs
to `gen6_gmch_probe`, not the Gen9 path. Source hashes and exact locations are
recorded in `comet-lake-gmadr-evidence.json`.

## Implemented behavior

- Initialization accepts an explicit canonical MSAC snapshot, preserves its
  scratch bits and initializes GMADR base zero with fixed flags 0xc. Invalid
  configurations leave previous state untouched. Reinitialization does not
  reset or clear the borrowed GGTT or RAM.
- Aligned byte/word/dword PCI accesses update/read the BAR. Sizing writes
  change actual BAR state. MSAC has byte readback only; writes are unsupported.
- Enabled, ready, untiled requests subtract the BAR base and use the existing
  known-PTE translator. Transfers of 1–4096 bytes can cross a page boundary
  and perform real memory copies after all translations and policy checks pass.
- Missing/invalid PTEs, out-of-RAM targets, denied physical spans, aperture
  bounds violations, malformed state, host-buffer aliases and unsupported
  high addresses fail without memory or output effects.

Owner calls must be serialized. The owner supplies actual power/readiness,
PCI memory enable, established fence state, access policy and completed cache/TLB
ordering. It must also prevent resource collisions. Enable/readiness booleans are internal
preconditions, not substitute hardware register values.

## Explicitly incomplete

Live MSAC changes, TXT locking, noncanonical encoding coercion, W/Yf/Ys tiling,
peer DMA, physical GSM aliasing, hardware faults, caches, resets and PCI-function
attachment remain unsupported. Init is object lifecycle, not GPU reset.
The current guest has no attached Intel GPU, so no new guest probe is justified
by this adapter alone. i915 initialization, DRM availability and graphical
login remain unproven.

The PCI identity review also found Intel's graphics DID table describes 3Exx,
while the pinned driver lists CML-U GT2 as 9B41/9BCA/9BCC. That discrepancy is
not a license to select an unverified Helios device/revision. It does not change
the independently corroborated aperture sizes and address path.

## Validation

The focused C test passes for all six sizes, including the final page of the
4 GiB aperture, fixed flags, sizing, relocation, cross-page memory effects,
second-page policy failure atomicity, enable/readiness/untiled gates,
missing/invalid/out-of-RAM PTEs, aliases, unsupported config accesses and
retained GGTT contents across object initialization.

The full native Windows suite passed on 2026-11-20, process exit 0, recorded in
`logs/native-suite-cml-gmadr.log`. Both original Gumboz installed-system paths
and the additional 72 MiB reservation run reached serial login with TPM ready.
STRAP0 and ASF01 stop regressions remain passing. The evidence JSON records
log hashes. These guest results preserve the baseline; the guest did not
exercise the new internal aperture.

Next bind the memory configuration, reservation, GGTT and aperture under one
consistent platform owner; do not attach this as a ready GPU without the
remaining interfaces.

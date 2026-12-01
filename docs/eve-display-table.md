# Eve original display connections and VBT delivery

The source experiment in vmm/tools/trace_eve_display_table.py uses the
hash-pinned original VBT and matching kernel revision ca5ac6161115.
It compiles unchanged i915 _get_blocksize, find_section,
get_lvds_dvo_timing and fill_detail_timing_data helpers with original
packed layouts. Host shims provide types, a display-mode structure and
irrelevant name/flag storage; they do not emulate a GPU.

Reproduce:

    .venv-tools/Scripts/python.exe vmm/tools/trace_eve_display_table.py

## Original table results

The general-definition block has eight 38-byte records. Three have nonzero
device types and therefore survive the original driver's empty-record filter:

| Record | Device type | DVO port | Raw AUX selector | DDC pin |
|---|---|---|---|---|
| 0 | 0x1806 | DP-A (10) | 0x40 | 3 |
| 1 | 0x68c6 | DP-B (7) | 0x10 | 0 |
| 2 | 0x68c6 | DP-C (8) | 0x20 | 0 |

The internal-connector and DisplayPort type bits identify record 0 as the
internal display connection. Preserve the raw AUX selectors; do not assume
port letters and AUX letters always match. The separate dp_support and
hdmi_support bitfields are zero in these records. They must not be confused
with i915's derived capabilities: parse_ddi_port uses the device-type bits.
No sink EDID, DPCD, cable presence or live link training is established here.

The VBT panel index is 15 and dithering is enabled. On this BDB version (211),
the driver uses the legacy LFP timing table. Executing its timing helper yields:

- Horizontal: active 2400, sync start 2448, sync end 2480, total 2560.
- Vertical: active 1600, sync start 1603, sync end 1613, total 1646.
- Pixel clock: 252750 kHz; physical dimensions: 259 by 173 mm.

These are original table values, not measured pixel-clock behavior or a
demonstrated modeset. Panel selection can depend on OpRegion. The matching
source accepts an OpRegion panel override only for its listed Conrac system
quirk; otherwise it falls back to the VBT index. No successful SWSCI response
is fabricated by this experiment.

## Preserve the original boundary behavior

The last block (ID 51) starts at VBT offset 4429 and declares nine payload bytes.
It needs an exclusive end of 4441, but the BDB ends at 4440. The enclosing VBT
extends to 4441. The unchanged find_section returns null for this block and
for an absent block searched past it; earlier connection/panel blocks remain
available. Do not extend the BDB, patch the firmware, or claim all sections
validated just because the top-level VBT validator accepts the image.

The probe also truncates a temporary host copy's BDB to its header and checks
that general definitions become unavailable. All three negative cases pass.
The original image on disk is never written. Exact output is retained in
[the evidence manifest](eve-display-table-evidence.json).

## Firmware delivery contract from matching source

[Eve's original OpRegion implementation](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/i915/display/intel_opregion.c)
reads the PCI ASLS pointer. Zero reports unsupported; a mapped OpRegion must
have the 16-byte signature IntelGraphicsMem. Mailbox flags control which
interfaces the driver treats as present.

The VBT can be inline at OpRegion offset 0x400. With the ASLE extension mailbox,
the inline extent ends at 0x1c00, leaving 6144 bytes: the original Eve table fits.
The source also supports RVDA/RVDS: OpRegion 2.0 uses a physical pointer,
whereas 2.1+ uses an offset relative to the OpRegion base. These alternatives
must not be mixed. If OpRegion supplies no VBT, intel_bios_init searches
the PCI option ROM. A raw CBFS VBT is not itself a PCI option ROM.

This source contract suggests an explicit virtual-firmware OpRegion is a
possible delivery route without modifying guest files. It does not establish
Eve's physical ASLS address, actual OpRegion version/mailbox set, or original
firmware execution. Before attachment, establish the virtual platform's
firmware ownership, reserved memory, PCI identity and reset policy; do not
advertise unimplemented SWSCI/ASLE services.

## Validation and next dependency

## Standalone OpRegion construction

The VMM now has an evidence-scoped `eve_opregion` builder. It creates the
Intel OpRegion envelope described by the pinned Eve `intel_opregion.c` source:
the `IntelGraphicsMem` signature, 8 KiB size field, version bytes, mailbox
bitmap at header offset `0x58`, and validated VBT placement at offset `0x400`.
The VBT is copied only when the caller supplies a bounded, already validated
payload; no VBT bytes are embedded or altered by the builder. Payloads may not
overlap the ASLE-extension boundary at `0x1c00`.

This is a component capability, not guest firmware attachment. The builder does
not choose an ASLS physical address, map memory, or implement SWSCI/ASLE
mailbox behavior. Those ownership and lifecycle contracts remain explicit
dependencies before exposing OpRegion through the Kaby Lake PCI function.

The Kaby Lake PCI slice also models the source-defined ASLS DWORD at config
offset `0xfc`: it resets to zero and retains an explicitly programmed guest
address. It does not automatically select that address, map the OpRegion, or
claim mailbox ownership.

`eve_opregion_map()` now provides the corresponding explicit materialization
step. A caller supplies guest RAM and the ASLS physical address; the function
copies the validated 8 KiB envelope only when the complete destination range is
inside guest RAM. Out-of-range mappings fail without changing memory. This does
not allocate an address, program PCI ASLS, or implement SWSCI/ASLE behavior.

The Kaby Lake PCI model exposes `kbl_gpu_pci_map_opregion()` as the composed
virtual-firmware operation. It maps first and updates the PCI ASLS DWORD only
after the copy succeeds; a failed mapping leaves both guest RAM and ASLS
unchanged. The caller still chooses the address and must provide the OpRegion.

`tests/test_eve_opregion.c` covers the header fields, mailbox placement, VBT
copy, size limits, and out-of-range reads.

The audit verified the expected routing records and 2400x1600 timing output,
plus the three rejection cases. The prior VBT provenance/validator audit was
rerun. These are host-executed source experiments. No VM device changed, and
no new full Windows regression, original guest boot, DRM initialization or
graphical login is claimed. VirtIO's missing userspace renderer remains
unresolved; STRAP0 and ASF01 stops remain unchanged.

The next integration dependency is an explicit, coherent Eve Intel PCI and
firmware profile. The original VBT and its parsing behavior are now available
as inputs; power, clock, memory, rendering, AUX/sink behavior and original
driver initialization still require implementation and evidence.

The [Eve identity audit](eve-gpu-identity.md) now records a published
revision-02 observation, matching-source GT C0/display B0 mapping, and the
specific topology registers still requiring evidence.

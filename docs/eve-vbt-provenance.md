# Original Eve display-table provenance

The original Eve AP firmware contains an identical, uncompressed `vbt.bin`
in COREBOOT, FW_MAIN_A and FW_MAIN_B. This closes the question of whether an
original display table is locally available for an Eve Intel profile. It does
not establish a physical GPU revision, fuse/topology values, panel response,
OpRegion implementation, or functioning GPU.

Reproduce with:

```powershell
.venv-tools/Scripts/python.exe vmm/tools/audit_eve_vbt.py
```

The tool requires the preserved original AP image and pinned downloaded source
files. It checks their hashes before use, finds the structurally valid FMAP,
walks aligned CBFS records within each named region, checks file/attribute
bounds, requires the observed raw/uncompressed storage format, and verifies
the payload hash. It never writes the firmware or extracts a committed binary.
The AP extraction provenance is retained by `extract_eve_firmware.py`.

The 4,608-byte stored payload has SHA-256
`d9f69789a57ce23c29696732cc99d58d18ff10de43d0a123a4f357754b9616dd`.
Its VBT header declares version 100, a 48-byte header and 4,441 bytes of VBT.
The checksum over that declared extent is zero modulo 256. BDB version 211
starts at offset 48, with a 22-byte header and 4,392-byte declared extent.
Stored trailing bytes are not assumed to be table content. Exact offsets and
input hashes are in [the evidence manifest](eve-vbt-evidence.json).

## Matching original-driver source experiment

The Eve kernel identifies revision `ca5ac6161115`. The audit compiles the
unchanged `intel_bios_is_valid_vbt` function and original header structures
from that revision with small host type, logging and range-check shims:

- [Original VBT validator](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/i915/display/intel_bios.c)
- [Original VBT layouts](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/i915/display/intel_vbt_defs.h)

Seven host-executed cases pass: original payload accepted; null, incomplete
header, truncated declared VBT, wrong signature, overflowing BDB offset and
oversized BDB rejected. The source validator does not check the checksum;
the audit reports that check separately. Acceptance is structural, not a
validation of every child-device or panel setting.

Four additional extraction mutation experiments reject an overflowing payload
offset, invalid attribute offset, nonzero compression and wrong CBFS type.
Mutations exist only in host memory; the original firmware remains unchanged.

## Integration boundary and next action

No device-model code changed. No new full Windows suite, guest boot, DRM
initialization or graphical login is claimed. Existing VirtIO console output
and its missing guest renderer remain as documented in
[the Eve rendering investigation](eve-ui-rendering.md). STRAP0 and ASF01
explicit stops are unchanged.

Next, inspect this original BDB's child-device and panel records using the
matching Eve parser and establish how the original driver obtains VBT through
its firmware interfaces. Do not substitute Hatch's CML identity or infer
physical PCI revision/fuses from a VBT signature. A coherent Eve Intel device
still needs memory, power, clocks, display, rendering and guest integration;
this audit supplies original configuration evidence only.

Follow-up: the [matching-source table experiment](eve-display-table.md) now
records the three active connection entries, panel-index-15 timing, original
handling of the truncated final BDB block, and the OpRegion delivery contract.

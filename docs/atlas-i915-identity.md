# Atlas i915 identity-only profile

The Atlas / Pixelbook Go Beta 16883.23.0 recovery image is an official Google
Atlas build. Its updater bundle was extracted read-only for image inspection;
firmware was not executed. The paired image's AP updater is identified as
`ap-atlas` in the local image inventory. See the detailed hashes and scan
method in `docs/original-board-graphics-inventory.md`.

## Established identity

Google's ChromiumOS `platform2` source labels PCI ID `8086:591c` as `i915
(atlas)` in its board-specific autosuspend rules:

- [gen_autosuspend_rules.py](https://chromium.googlesource.com/chromiumos/platform2/+/master/power_manager/udev/gen_autosuspend_rules.py)
- The older official Atlas kernel recorded in
  `docs/all-board-driver-loading-index.json` has this i915 module alias:
  `pci:v00008086d0000591Csv*sd*bc03sc*i* i915`.

A public Pixelbook Go owner report provides physical PCI evidence: an Arch
Linux kernel's PCI enumeration for a Pixelbook Go (Atlas) reports
`0000:00:02.0 [8086:591c]`, class `0x030000`, and the i915-related BARs. The
thread identifies the device as a Pixelbook Go:

- [New Arch Linux install on Pixelbook Go](https://bbs.archlinux.org/viewtopic.php?id=281825)

This is an owner-supplied hardware observation, not an official board
specification. It supports the identity and class fields for the observed
Pixelbook Go configuration. Google's board-specific platform2 source
independently labels `8086:591c` as i915 (Atlas).

This establishes the observed PCI class bytes `00 00 03` at offsets `09–0b`
and class word `0x0300` at offset `0x0a`. It also reports BARs, but those
addresses and sizes are not adopted here: they depend on firmware/resource
assignment and this evidence is only one physical machine. Neither source
identifies a Pixelbook Go CPU SKU. The Beta recovery image is board-family tagged Atlas and
does not, by itself, prove that every product configuration using that image
has the same graphics ID. Other Kaby Lake products can expose nearby IDs, so
this is an explicit `Atlas + 8086:591c` identity profile, not a claim that all
Atlas hardware must return `591c`.

## Deliberate limits

The component implements only the four ID bytes, the observed class bytes,
and the BDF match. It does not claim a Pixelbook Go SKU or emulate full PCI
configuration space. It explicitly stops on revision, header type,
command/status, BAR, capability, and write accesses. It does not enable an
Atlas guest boot or i915 MMIO integration path.

## Validation

`tests/test_atlas_i915_identity.c` checks byte/word/dword identity reads, the
observed PCI class tuple, invalid widths/alignment/ranges, output preservation
for unsupported reads, and refusal of configuration writes. This is host-side
component evidence only.

## Latest Beta guest probe

The original, unmodified Atlas Beta `16883.23.0` KERN-A was extracted
read-only from the recovery image. Its SHA-256 is
`d834f98458f41b6d1e98e68d6d076264345bb194287bcdc10d2b551ef05bd028`.
The direct-kernel run with `--atlas-i915-identity-probe` actually issued PCI
reads at BDF `00:02.0`: vendor `8086`, device `591c`, then a 16-bit read at
config offset `0x0a`. The first run stopped there. After adding the
source-backed class word, a second unmodified-guest run accepted it and
advanced to a 16-bit read at config offset `0x50`, which remains an explicit
stop. The second trace is
`logs/atlas-16883.23-i915-identity-guest-after-class.log` (SHA-256
`548957742e286813d149e654d39ba8f9ab77720222227026cb1fb0b5770a56ab`). This
direct-kernel probe did not reach the OS init path or i915 MMIO; it is not
evidence of DRM initialization.

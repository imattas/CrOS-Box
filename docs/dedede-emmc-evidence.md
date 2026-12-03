# Dedede eMMC / SDHCI evidence boundary

## Conclusion

Do not add a guest-visible PCI wrapper around the current PIO-only SDHCI model yet. Public board and package evidence confirms a JSL eMMC host exists and the paired kernel includes the relevant MMC/SDHCI code. It does not establish that the exact 16868.29.0 kernel binds that host through the JSL path, nor whether its observed boot path requires ADMA/CQHCI, a specific PCI BAR/IRQ configuration, or board-specific eMMC data.

## Immutable evidence on hand

- Recovery image: Dedede 16868.29.0 Stable; image SHA-256 `33f37d06fa9a1883596e9c842e94e52caa26e3ecef0f5e97a95288fe4a48a4d3`; KERN-A SHA-256 `f649f1d55770a4657a155ffb1a3f2a2ef526edc9458caf5466d21f51e3b813c4`; release string `6.1.180-17742-g0ebc159dc428`. See `docs/all-board-coverage.md` and `docs/all-board-platform-modules.json`.
- The recovery image's built-in module metadata lists `mmc_block`, `mmc_core`, `cqhci`, `sdhci-pci`, and `sdhci`. This proves those implementations are packaged into the paired kernel, not that the JSL device was discovered or probed.
- Coreboot board evidence at commit [`55438f1a8f45abcc117609e6d55f49b246514d62`](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/55438f1a8f45abcc117609e6d55f49b246514d62/src/mainboard/google/dedede/variants/baseboard/devicetree.cb) identifies PCI `00:1a.0` as eMMC, `00:14.5` as SDCard, and enables `ScsEmmcHs400Enabled`. This is board firmware topology evidence, not the guest's PCI configuration-space capture or controller register trace.
- A later immutable ChromiumOS kernel snapshot [`ff71cfaead85e77208d440508266456b42e39931`](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ff71cfaead85e77208d440508266456b42e39931/drivers/mmc/host/sdhci-pci-core.c) contains the JSL eMMC entry in `sdhci-pci` and applies the `intel_glk_emmc` operations to it. Those operations enable CQE/CQE direct command and HS400 enhanced strobe (with an ASUS DMI-specific exception). This demonstrates the relevant JSL driver path exists in a later source snapshot; it is not pinned to the 16868.29.0 kernel revision.

## Exact missing evidence

The kernel release string's abbreviated Git commit `0ebc159dc428` has not been matched to a retrievable full commit in the public ChromiumOS kernel source. A request for that abbreviated revision does not resolve to the exact commit; using the current `chromeos-6.1` branch would substitute mutable/later source. Therefore the exact Dedede driver ID table, quirks, capabilities, DMA mode, and probe order are unverified.

Before PCI integration, obtain one of:

1. The full source commit corresponding to `0ebc159dc428` (from the matching release manifest/source archive); or
2. A read-only guest trace from this exact image showing PCI BDF/vendor/device/revision, BAR sizing/type, interrupt mode, SDHCI capabilities, reset results, and the first command/data transfer. Preserve failed or unsupported DMA/ADMA operations as stops.

Also still missing: matching eMMC CID/CSD/EXT_CSD/capacity and a trace establishing whether PIO is actually selected. Since the included JSL code advertises CQE and HS400-ES, the existing PIO-only model cannot be assumed sufficient merely because it implements standard SDHCI registers.

## Next actionable step

Resolve the exact source provenance first: capture the full kernel Git commit from the matching ChromeOS release manifest or source package for `6.1.180-17742`, then inspect `drivers/mmc/host/sdhci-pci-core.c`, `sdhci-pci.h`, `sdhci.c`, `cqhci.*`, and the exact build config. If that artifact cannot be obtained, perform a read-only PCI/SDHCI probe trace with the unchanged Dedede guest. Until then, keep Dedede as a candidate and leave the PCI wrapper unwired. The generic PIO SDHCI component remains independently testable; no better board-specific SDHCI profile is established by the current evidence.

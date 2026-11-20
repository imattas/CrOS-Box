# Link PCI enumeration prerequisites

Status: source audit, not guest execution. The current AHCI adapter is not an
enumeratable Intel function. CPU initialization remains a separate blocker.

The original kernel sources are pinned to
`4e8877d9fb53d62ccb8f1be73f3d11452f6fb495` in
`link-pci-enumeration-inventory.json`. Inspection found these requirements:

| Original source | Required behavior |
| --- | --- |
| `drivers/pci/probe.c`, `pci_setup_device` | Read header type and class/revision; select the header-specific discovery path. |
| Same, normal header | Read interrupt routing, probe six BARs and expansion ROM, read subsystem IDs. BAR5 support alone is insufficient. |
| `drivers/pci/msi.c`, `pci_enable_msi_block` / `msi_capability_init` | Discover MSI capability, configure message delivery, and disable INTx on the successful MSI path. |
| `drivers/ata/ahci.c`, probe | Try MSI unless prohibited; enable INTx on failure. This fallback is conditional, not evidence that hardware lacks MSI. |
| Same, `ahci_pci_reset_controller` | For Intel, read PCS at 92h and enable saved implemented ports when necessary. |

Intel's [326776-003 datasheet](https://www.intel.com/content/dam/www/public/us/en/documents/datasheets/7-series-chipset-pch-datasheet.pdf)
is now preserved locally with SHA-256
`558cbf7e82b9f5ae2dfd366ce9e26b1edb646bc93e3a102be4a6d3799e60fded`.
The publisher returned HTTP 200 through curl_cffi. This supersedes the earlier
local-download failure; extraction used pypdf, not visual table verification.

The documented AHCI-mode capability chain begins at 80h (MSI), then 70h
(power management). PCI Status defaults to 02B0h and reports interrupt status
independently of PCI interrupt-disable. In D3hot, configuration remains
accessible while memory/I/O decoding and interrupts are blocked. MAP determines
mode and controller port allocation; PCS enables are separate from device
presence and should be established before OS handoff. See sections 14.1.4,
14.1.19, 14.1.27-35.

The next controller work must therefore integrate a coherent PCI function,
capability handling, interrupt delivery and PCS-owned link lifecycle. Do not
copy the Intel ID onto the current AHCI-only adapter, omit documented
capabilities to force fallback, or report MSI enabled without delivering its
messages. A fixed post-firmware mode needs explicit provenance and reset
boundaries. Subsystem IDs and actual Link silicon revision remain unmeasured;
the documented C1 revision is not a physical observation.

No production code or original images changed. No new driver binding, disk
discovery, root mount or full-suite result is claimed by this audit.

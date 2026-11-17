# Original zork image: Windows investigation

The runtime target remains native Windows WHP. The earlier custom-VMM plan's
KVM host choice was superseded by the explicit Windows requirement.

## Storage correctness (2026-11-17)

The original driver issues PRP lists from a 256-byte allocation pool. Rejecting
non-page-aligned list addresses caused many read errors, despite enough retries
succeeding to start init. `nvme_copy_to_guest` now accepts QWORD-aligned list
addresses, supports a list-page link, and validates every destination before
any DMA. Direct PRP2 data pages still require 4 KiB alignment.

Regression coverage includes a list at guest address 0x7100, a list crossing via
a link at 0x7ff8, invalid alignment, and an invalid final destination with no
partial DMA. The native boot integration rejects READ I/O errors. Four C test
groups and four Windows integration tests pass after this change.

Reference: Linux v6.6 `drivers/nvme/host/pci.c`, `nvme_setup_prp_pools` and
`nvme_pci_setup_prps`. Local downloaded source: downloads/linux-nvme-pci.c.

## Platform configuration evidence

Read directly from the original recovery ROOT-A, without mounting or modifying
the image, on Windows with Python 3.11 and dissect.extfs 3.15:

- ROOT-A offset 658505728, length 4294967296 bytes.
- `/usr/share/chromeos-config/identity.bin`: 11541 bytes, version 4, 562 entries.
- Gumboz entries require flags 9: firmware ID and SKU matching.
- Entry 230: FRID `google_gumboz`, SKU 1518796801, manifest key `gumboz`.
- Entry 229 uses SKU 2147483647; do not assume this is an ordinary production SKU.
- `/etc/init/cros_configfs.conf` runs `cros_config_setup` before udev.

Upstream crosid's `frid.c` reads FRID from ChromeOS ACPI sysfs or device tree;
it does not fall back to the SMBIOS model name. `sku.c` reads SMBIOS product_sku
in the form `sku1518796801`. A correct platform implementation therefore needs
the ChromeOS ACPI device/methods as well as SMBIOS, and must enable guest ACPI
(the current development command line has `acpi=off`). These identifiers select
a stock board configuration; they are not a real device's serial or attestation.

Sources:
- https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/chromeos-config/crosid/frid.c
- https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/chromeos-config/crosid/sku.c
- https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/chromeos-config/crosid/crosid.h

Inspection environment: `.venv-tools` uses the existing Python 3.11 installation.
Dependencies are dissect.extfs 3.15, dissect.cstruct 4.7, dissect.util 3.24.
The first `.venv` attempt with Python 3.15 cannot import dissect.cstruct because
its scanner uses capture groups no longer accepted there. Neither environment
is needed to run CrOS-Box itself.

## Remaining boot barriers

ChromeOS startup still enters self_repair: the recovery STATE partition is tiny,
read-only, and not an installed journaled stateful filesystem. Implement a separate
writable virtual installation target, preserving recovery media. Networking,
graphics, input, firmware boot and remaining Chromebook devices are unfinished.

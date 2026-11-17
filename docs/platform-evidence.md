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

## Firmware implementation and guest verification

2026-11-17: Added native SMBIOS 2.8 and ACPI RSDP/RSDT/FADT/FACS/DSDT in the
reserved low-memory region. Boot parameters point to RSDP; the default Windows
command line now enables ACPI. The FADT exposes a 24-bit 3.579545 MHz PM timer;
the DSDT contains a PCI root with bus/I/O/MMIO windows and NVMe legacy IRQ 11.
The ChromeOS ACPI device exposes FRID/FWID/HWID/CHSW/BINF/GPIO/MLST. All identity
strings explicitly identify CrOS-Box development, except the required FRID
board prefix used by the original matcher. No VDAT verification claims are made.

Five native unit-test groups and five Windows integration tests pass. The new
integration test boots the original recovery kernel with `rdinit=/bin/sh`, uses
opt-in serial stdin, mounts sysfs and ROOT-A read-only, and runs the untouched
Google `/usr/bin/crosid` in a chroot. Actual output:

```
GUEST_FRID=Google_Gumboz.CrOSBox-development
GUEST_SKU=sku1518796801
SKU='1518796801'
CONFIG_INDEX='230'
FIRMWARE_MANIFEST_KEY='gumboz'
```

Evidence: logs/cros-box-windows-identity.log. Normal startup no longer fails
`cros_configfs` and has no incompatible PCI bridge-window warnings. Native
Windows remains the only runtime used for these tests. Missing VDAT and writable
installed stateful storage remain visible guest errors; graphics is not present.

Independent firmware review found no critical/important issue. Deferred minor:
the build consumes checked-in AML without automatically checking regeneration;
manual regeneration produced the same SHA256 during this milestone. Add an
automated reproducibility check when extending the namespace.

Next storage investigation: the genuine ROOT-A contains
`/usr/sbin/chromeos-install` (ELF), `/usr/sbin/chromeos-install.sh`,
`/usr/bin/cros_installer`, `/usr/bin/cgpt` and `/sbin/mkfs.ext4`. These can be
investigated inside the existing recovery shell for an original-tools installation
to a separate writable virtual target, without a Linux host or guest OS patches.

## Writable target and original installer attempt

2026-11-17: a second NVMe controller supports bounded, validated, persisted writes.
The guest wrote `CROSBOX_PERSISTED` into a temporary target; host readback after
VM exit verified it. A guest write attempt on the read-only source left every
source byte unchanged. Exclusive target opening also rejects a hard-link alias
of the source.

Google's original `/usr/sbin/chromeos-install --dst /dev/nvme1n1 --yes` ran from
the original ROOT-A in a recovery-shell chroot, with sysfs/proc/dev bind mounts
and temporary writable run/tmp/var mounts. The guest source was read-only.
The installer created the target's GPT and journaled stateful filesystem, then
failed setting clear_tpm_owner_request; the kernel logged missing VDAT.

Native host inspection of images/cros-box-installed.img confirms:
- Size: 68719476736 bytes (64 GiB).
- Primary and backup GPT header and entry-array CRCs are valid.
- STATE starts at sector 17076224, spans 117141456 sectors, and has ext4 journal.
- ROOT-A starts at 8687616, ROOT-B at 299008; each reserves 8388608 sectors.
- Installation has not copied the OS partitions yet; the image is not bootable.
- Original recovery hash remains
  08fd74a0f6a096f1aea8d488efd023b51335afd59b22bf3931aeaeef17878968.

Evidence: logs/cros-box-install.log and logs/installed-disk-inspection.json.
The disk creation helper now uses Windows SetEndOfFile on a sparse handle; Python
truncate initially zero-wrote the full extension, so the new blank image was
deallocated back to sparse zeros before it was ever attached to the VM.
The build also now checks generated AML consistency before compiling.

# Volteer Beta e1000 guest integration

## Scope

This is a cross-board test of the optional generic e1000 PCI device with an
original ChromeOS kernel and its own ROOT-A module package. The e1000 device is
synthetic; this result does not say that Volteer shipped with an 82540EM NIC or
that the emulator has a complete Volteer chipset, CPU, EC, firmware, or GPU
profile.

The test leaves the recovery image read-only and boots the original KERN-B
kernel against its matching signed ROOT-A dm-verity data. It uses a diagnostic
`init=/bin/sh` only to load the stock module with `/sbin/modprobe`. Neither the
guest nor the original kernel, module, or userspace is changed.

## Image provenance

The recovery catalog lists Volteer's Beta recovery as platform build
`16883.10.0`, Linux `6.12.100-01501-g51b95a8c6ae3`, and links to Google's
download server. See the [Volteer recovery catalog](https://cros.download/recovery/volteer)
and [Google recovery archive](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.10.0_volteer_recovery_beta-channel_VolteerMPKeys-v15.bin.zip).

| Artifact | SHA-256 |
| --- | --- |
| Recovery ZIP | `bc4366bfb8ca13e93ceac5013fe33f23facc8d194fe3cd0b93199070ec917174` |
| Extracted recovery image | `51897690d962532849615d133190f97ca641d140eedb91f1c2e403c78360ce27` |
| KERN-A partition | `4feed8e436980b7aa0c73fe051d58fdac73a0ffa842a054f7ad0849752f6ac98` |
| KERN-B partition | `8a36404daba4f524ba41f355d27767b304577db08c06b258d2b8e0c85bba5fb5` |
| ROOT-A partition | `4d75a5032e5359b187e9658470906caa54f4d9b8142130a655c5ee25aea7f3c1` |
| Extracted KERN-B Linux kernel | `b382495c2add562b244ff93c083a4a023c5dcaf9de356c64ceccf207fa53e08e` |

The ROOT-A module metadata includes the PCI alias
`pci:v00008086d0000100Esv*sd*bc*sc*i* e1000`, and the matching original
`e1000.ko` file is present under `/lib/modules/6.12.100-01501-g51b95a8c6ae3`.
This proves package and alias evidence for this recovery image, not native
Volteer Ethernet hardware identity.

## Guest result

`tests/test_volteer_e1000_guest.py` passed on 2026-12-03. Under the original
kernel, CrOS-Box enumerated the opt-in virtual NIC at `00:04.0` as `8086:100e`
and assigned its MMIO BAR at `0xd2100000-0xd211ffff`. The stock module was
loaded from the unchanged ROOT-A path. It bound to the device, initialized the
Intel PRO/1000 driver, and created `eth0` with MAC `02:00:00:10:00:00`. The
model handled the driver's initialization MMIO accesses without an e1000
unsupported-access stop. The original recovery image hash was checked before
and after the run.

This is guest-integration evidence for e1000 initialization on a second
unmodified ChromeOS kernel generation. It does not demonstrate packet transmit
or receive, link carrier, host networking, automatic startup loading, ChromeOS
network-service readiness, account sign-in, a desktop, or a complete Volteer
board profile. The guest used a diagnostic shell, and the 12-second execution
limit is expected.

Regression log SHA-256 for the 2026-12-04 full-suite run:
`42172aa200bf0fd3254e79bc5b09074a4537b0112ec20d363ebd2e78b36d86ef`.

## Next dependency

The next useful networking gate is guest-visible packet TX/RX and completion
behavior through a bounded host backend, followed by a normal `/sbin/init` run
that confirms how ChromeOS configures the interface. Keep this synthetic NIC
optional and do not treat e1000 module availability as Volteer's native NIC
description.

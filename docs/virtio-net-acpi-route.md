# VirtIO-net legacy interrupt route

The optional VirtIO-net function is published at `00:05.0`. The generated PCI0
`_PRT` previously covered slots 1 through 4 only.
Because slot 5 had no entry, a guest probing INTA at `00:05.0` could not derive
an ACPI route and then reported `PCI INT A: no GSI`.

The DSDT generator now adds `(0x5ffff, 0, 0, 5)`: device 5, INTA (pin 0),
direct GSI source (zero), GSI 5. IRQ 5 is free in the virtual PIC wiring. IRQ
11 is already used by the I2C controller, whose ACPI resource declares
edge/high; PCI INTx uses level/low. The PIC model stores one level per IRQ and
does not model per-source trigger/polarity, so sharing IRQ 11 would be
inconsistent. The VirtIO-net runtime PCI interrupt-line value and callback must
use IRQ 5 as well. This is CrOS-Box virtual wiring; it does not claim physical
Nami routing. The optional network probe remains backendless by default and
keeps its explicit stop behavior.

Linux 5.4's ACPI PCI IRQ code first looks up an exact `_PRT` entry and searches
parent bridges if needed; when neither supplies a route it prints
`can't derive routing for PCI INT A`. With no GSI, its x86 fallback is based on
the PCI interrupt-line register, which in the Nami guest log is not usable for
ACPI GSI registration. See the [Linux 5.4 `drivers/acpi/pci_irq.c` source](https://cregit.linuxsources.org/code/5.4/drivers/acpi/pci_irq.c.html),
particularly `acpi_pci_irq_lookup()` and `acpi_pci_irq_enable()`.

The downloaded Nami 16883.23 image identifies its kernel as
`5.4.302-23889-g53878e86bcb0`; the repository does not preserve the matching
kernel source tree or build configuration. The source cited above confirms
Linux 5.4 route lookup behavior, but is not presented as the exact Nami build
source. The guest log plus the generated `_PRT` omission establish the local
mismatch independently.

Regenerate and check the AML header with:

```powershell
python tools/generate_dsdt.py
python tools/generate_dsdt.py --check
```

The original Nami Beta 16883.23 guest probe now reaches the network driver and
configures both RX and TX queues without the previous `PCI INT A: no GSI`
warning. This validates the guest-visible route discovery along that boot
path. It does not yet exercise an actual queue interrupt through a packet
operation, and does not establish carrier or packet networking.

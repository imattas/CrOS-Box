# PCI configuration mechanism #1 frontend

`devices/pci/pci_config_mech1.c` implements the generic I/O-port frontend at
CF8 and CFC-CFF. It stores the configuration selector, decodes bus/device/
function and the 12-bit configuration offset, and forwards the selected data
access to device-owned callbacks. It does not invent endpoint IDs or default
values. Missing callbacks, disabled cycles, invalid widths/lanes, reserved
selector bits, and unknown endpoints are explicit failures.

The register mapping follows the pinned Linux v5.4 direct PCI implementation:
`PCI_CONF1_ADDRESS` writes a 32-bit selector to CF8; reads and writes use
CFC plus `reg & 3` for bytes, plus `reg & 2` for words, and CFC for dwords.
The same implementation places configuration bits 11:8 in selector bits
27:24 and accepts offsets through 4095. See
[`arch/x86/pci/direct.c` at Linux v5.4](https://github.com/torvalds/linux/blob/v5.4/arch/x86/pci/direct.c#L815-L916).

The standalone model checks the address-port width, enabled selector, data
port range, width alignment, dword crossing, reserved selector bits, and
value width before calling an endpoint. Failed reads preserve the caller's
output. Endpoint callbacks define actual register semantics and are
responsible for making rejected writes atomic.

Focused host test:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror `
  tests/test_pci_config_mech1.c devices/pci/pci_config_mech1.c `
  -o build/test-pci-config-mech1.exe
./build/test-pci-config-mech1.exe
```

This component test does not establish original firmware progress. Connecting
it to the AMD firmware platform must use only the existing FCH config model;
all other BDFs/configuration offsets must remain unsupported until the
corresponding endpoint behavior is implemented from evidence.

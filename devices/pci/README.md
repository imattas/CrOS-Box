# PCI and interrupt routing

Current implementation: `vmm/src/pci_memory_bar.c`, `vmm/src/msi_message.c`,
and board-specific PCI models. PCI identity must stay consistent with each
selected board manifest.

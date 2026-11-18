#ifndef CROS_BOX_PCI_MEMORY_BAR_H
#define CROS_BOX_PCI_MEMORY_BAR_H
#include <stdbool.h>
#include <stdint.h>

/* One memory BAR (two config dwords when wide). The PCI function owns command
 * bits and address-space collision checks. No implicit defaults or probe mode:
 * all writes update implemented address bits, including all-ones sizing writes.
 */
struct pci_memory_bar {
    uint64_t size,base;
    bool wide,prefetch;
};
bool pci_memory_bar_init(struct pci_memory_bar *,uint64_t,uint64_t,bool,bool);
bool pci_memory_bar_read(const struct pci_memory_bar *,unsigned,unsigned,uint32_t *);
bool pci_memory_bar_write(struct pci_memory_bar *,unsigned,unsigned,uint32_t);
bool pci_memory_bar_translate(const struct pci_memory_bar *,bool,uint64_t,uint64_t,uint64_t *);
#endif

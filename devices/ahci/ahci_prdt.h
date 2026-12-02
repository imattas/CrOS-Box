#ifndef CROS_BOX_AHCI_PRDT_H
#define CROS_BOX_AHCI_PRDT_H
#include "crosvm.h"
#include <stdbool.h>

struct ahci_prd {
    uint64_t address;
    uint32_t length;
    bool interrupt;
    uint8_t *memory;
};
/* Host-owned validated snapshot. Initialize to zero, release after each command
 * or reset. Guest RAM must remain allocated at the same address during its life.
 * Serialized use only. Not a controller, ATA command decoder or interrupt model. */
struct ahci_prdt {
    struct ahci_prd *entries;
    uint16_t count;
    uint64_t bytes;
};
/* Validates the whole list before any data movement. Output must be empty;
 * failure leaves it unchanged. Reserved-field violations are rejected, not assigned hardware status.
 * With S64A clear, high address dwords are ignored as specified by AHCI. */
bool ahci_prdt_build(struct ahci_prdt *,struct guest_memory *,uint64_t command_table,
                     uint16_t entry_count,bool address64);
void ahci_prdt_release(struct ahci_prdt *);
/* Copy a slice of the logical scatter/gather buffer. Host buffer must be valid
 * for length bytes and disjoint from guest RAM. No completion/IRQ is generated:
 * callers must account for transferred bytes and IOC boundaries themselves. */
bool ahci_prdt_read(const struct ahci_prdt *,uint64_t offset,void *,size_t length);
bool ahci_prdt_write(const struct ahci_prdt *,uint64_t offset,const void *,size_t length);
#endif

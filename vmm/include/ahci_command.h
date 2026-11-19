#ifndef CROS_BOX_AHCI_COMMAND_H
#define CROS_BOX_AHCI_COMMAND_H
#include "ahci_prdt.h"

enum ahci_command_status { AHCI_COMMAND_OK,AHCI_COMMAND_REJECTED,AHCI_COMMAND_UNSUPPORTED };
enum ahci_fis_kind { AHCI_FIS_COMMAND,AHCI_FIS_CONTROL };
/* Host-owned immutable snapshot; initialize to zero and release after use/reset.
 * Serialized preparation and use with stable guest RAM. Supports the direct
 * SATA, 20-byte Register H2D FIS format; ATAPI/BIST/PMP and extended FIS fields
 * are unsupported. Flags retain W/P/R/C (bits 6/7/8/10), not completed effects.
 * REJECTED includes invalid pointers/ranges and PRDT allocation failure.
 * Neither error enum is an ATA status or HBA error classification. */
struct ahci_command {
    bool prepared;
    enum ahci_fis_kind kind;
    uint64_t header_address,table_address;
    uint16_t flags;
    uint8_t fis[20];
    uint8_t command,control,device;
    uint16_t features,sector_count;
    uint64_t lba;
    struct ahci_prdt dma;
};
/* Validates the full 1 KiB command list and selected slot/table/PRDT. The caller
 * must first check the advertised slot count and engine/PCI/reset state.
 * Output must be empty. Failure leaves output and guest memory unchanged.
 * Preparation is NOT execution: control writes must reach the device lifecycle,
 * and commands require semantic checks (opcode, direction, features, device,
 * control, R/C flags) before dispatch. No PRDBC, FIS, PxCI or IRQ is updated. */
enum ahci_command_status ahci_command_prepare(struct ahci_command *,
    struct guest_memory *,uint64_t command_list,unsigned slot,bool address64);
void ahci_command_release(struct ahci_command *);
#endif

#ifndef CROS_BOX_AHCI_NONDATA_H
#define CROS_BOX_AHCI_NONDATA_H
#include "ahci_dma_read.h"
/* Serialized non-data dispatch of a prepared immutable command from the issue
 * owner. Currently READ VERIFY EXT only, nIEN=0, no PRDT. Uses the existing
 * dispatch result enum; its legacy DMA_READ prefix does not imply payload DMA.
 * Owner checks ST/FRE/link/BME. Failures stop explicitly, without error-FIS
 * mapping or queue retirement. All borrowed RAM/device state stays stable. */
enum ahci_dma_read_status ahci_nondata(struct ahci_receive *,struct ata_device *,
    struct guest_memory *,const struct ahci_command *,uint64_t,uint64_t);
#endif

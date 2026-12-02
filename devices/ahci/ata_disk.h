#ifndef CROS_BOX_ATA_DISK_H
#define CROS_BOX_ATA_DISK_H
#include "ahci_prdt.h"
#include "disk_backend.h"

/* Decoded command inputs, not a packed ATA taskfile. The transport must validate
 * FIS/header/control fields before calling. Only 512-byte logical sectors and
 * READ/WRITE DMA EXT (25h/35h), READ VERIFY (40h/42h), and FLUSH CACHE
 * (E7h/EAh) are supported. VERIFY 40h requires an eight-bit decoded count. */
struct ata_disk_request {
    uint8_t command;
    uint64_t lba;
    uint16_t sector_count;
    bool host_to_device;
};
enum ata_disk_status {
    ATA_DISK_OK,ATA_DISK_INVALID,ATA_DISK_UNSUPPORTED,ATA_DISK_RANGE,
    ATA_DISK_READ_ONLY,ATA_DISK_IO,ATA_DISK_NO_MEMORY,ATA_DISK_NOT_READY
};
/* Internal execution result, NOT ATA status/error bits or HBA completion.
 * bytes_completed is nonzero only on full successful data operations. A host
 * write/flush failure can have partial persistent effects; no rollback promised.
 * Read failures never publish a partially filled buffer to guest memory. */
struct ata_disk_result { enum ata_disk_status status; uint32_t bytes_completed; };
/* Serialized, synchronous operation. Uses a validated immutable PRDT snapshot
 * with stable guest RAM; does not update PRDBC, FIS, PxCI or interrupt state.
 * Writes flush before returning success (no volatile write cache model).
 * VERIFY reads the entire backend range, ignores PRDT, and transfers zero
 * bytes. It does not provide physical-media ECC or ATA error-taskfile outputs.
 * Caller owns reset cancellation and must not reuse results after a reset. */
struct ata_disk_result ata_disk_execute(const struct disk_backend *,
    const struct ata_disk_request *,const struct ahci_prdt *);
#endif

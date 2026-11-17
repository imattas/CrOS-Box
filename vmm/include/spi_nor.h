#ifndef CROS_BOX_SPI_NOR_H
#define CROS_BOX_SPI_NOR_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define SPI_NOR_SIZE (16u*1024u*1024u)
/* The backing buffer is caller-owned. Commit must persist the complete supplied
 * range before returning true. A failure latches a fatal backing-store fault:
 * callers must stop the VM and reload storage before reinitializing this core.
 * A missing backend leaves the flash read-only.
 * Identification, SFDP, protection/status writes and board wiring are not yet
 * implemented. Unsupported commands return false, never synthesized success.
 */
typedef bool (*spi_nor_commit)(void *,size_t,const uint8_t *,size_t);
typedef bool (*spi_nor_status_commit)(void *,uint8_t,uint8_t);
struct spi_nor {
    uint8_t *bytes;
    bool write_enable,busy,backing_fault;
    bool wp_asserted;
    uint8_t status1,status2;
    spi_nor_commit commit;
    spi_nor_status_commit commit_status;
    void *context;
};
void spi_nor_init(struct spi_nor *,uint8_t *,spi_nor_commit,void *);
bool spi_nor_transfer(void *,uint8_t,const uint8_t *,size_t,uint8_t *,size_t);
#endif

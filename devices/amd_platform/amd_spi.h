#ifndef CROS_BOX_AMD_SPI_H
#define CROS_BOX_AMD_SPI_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* SPI100 command engine used by the Zork/Picasso controller.
 * The backend returns only after the flash operation has completed/persisted.
 * This module does not fabricate a flash chip, PCI identity, or flash contents.
 */
typedef bool (*amd_spi_transfer)(void *,uint8_t,const uint8_t *,size_t,uint8_t *,size_t);
struct amd_spi {
    uint8_t regs[256];
    amd_spi_transfer transfer;
    void *context;
    uint64_t commands,errors;
};
void amd_spi_init(struct amd_spi *,amd_spi_transfer,void *);
bool amd_spi_read(struct amd_spi *,unsigned,unsigned,uint64_t *);
bool amd_spi_write(struct amd_spi *,unsigned,unsigned,uint64_t);
#endif

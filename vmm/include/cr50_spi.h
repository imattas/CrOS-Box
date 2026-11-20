#ifndef CROS_BOX_CR50_SPI_H
#define CROS_BOX_CR50_SPI_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Awake, byte-clocked Cr50 SPI framing. Endpoint callbacks own register
 * semantics; this layer never generates TPM responses or device identity.
 * A read callback consumes/snapshots data at header completion, as spp_tpm.c
 * does, even if CS later aborts the read. Writes commit only on CS release.
 * False is an emulator unsupported/error result, not a fabricated bus reply.
 * Callbacks must preflight failures without partial register effects. */
typedef bool (*cr50_spi_read_fn)(void *,uint32_t,uint8_t *,size_t);
typedef bool (*cr50_spi_write_fn)(void *,uint32_t,const uint8_t *,size_t);
struct cr50_spi {
    cr50_spi_read_fn read;
    cr50_spi_write_fn write;
    void *context;
    uint8_t header[4],payload[64];
    size_t header_used,count,position;
    uint32_t address;
    bool active,reading,ready_clocked,failed;
};
void cr50_spi_init(struct cr50_spi *,cr50_spi_read_fn,cr50_spi_write_fn,void *);
bool cr50_spi_select(struct cr50_spi *);
bool cr50_spi_clock(struct cr50_spi *,uint8_t,uint8_t *);
bool cr50_spi_release(struct cr50_spi *);
#endif

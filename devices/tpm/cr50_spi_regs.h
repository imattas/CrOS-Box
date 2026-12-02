#ifndef CROS_BOX_CR50_SPI_REGS_H
#define CROS_BOX_CR50_SPI_REGS_H
#include "cr50.h"
/* Bounded locality-zero SPI register adapter. Initial TX contents are unknown
 * until established by successful reads; framing reset must not reinitialize
 * this object. It does not reset the attached TPM or its persistent engine. */
struct cr50_spi_regs {
    struct cr50 *device;
    uint8_t snapshot[64];
    uint64_t known;
    uint8_t version[80];
    size_t version_cursor;
    bool version_valid;
};
void cr50_spi_regs_init(struct cr50_spi_regs *,struct cr50 *);
/* Platform supplies evidenced identity, including terminating NUL. No default
 * hardware/version claim. Configure once per initialization, before use. */
bool cr50_spi_regs_set_version(struct cr50_spi_regs *,const uint8_t *,size_t);
bool cr50_spi_regs_read(void *,uint32_t,uint8_t *,size_t);
bool cr50_spi_regs_write(void *,uint32_t,const uint8_t *,size_t);
#endif

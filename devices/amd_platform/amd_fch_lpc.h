#ifndef CROS_BOX_AMD_FCH_LPC_H
#define CROS_BOX_AMD_FCH_LPC_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define AMD_FCH_SPI_BASE_MASK UINT32_C(0xffffffc0)
/* Partial Picasso LPC control, from pinned coreboot e6103af7ae. Explicit
 * diagnostic entry values, not physical reset or PSP initialization. */
struct amd_fch_lpc {
    uint8_t pm_index,lpc_enable;
    uint32_t acpi_mmio_decode;
    uint32_t pm_decode;
    void *pm_context;
    bool (*configure_pm_decode)(void *,uint32_t);
    uint32_t decode;
    uint32_t spi_bar;
    uint32_t rom_range2; /* D14F3x6C start/end in 64KiB units. */
    void *spi_context;
    /* Validate mapping atomically. Presence means an attached SPI controller. */
    bool (*configure_spi)(void *,uint32_t);
    uint32_t prefetch;
    bool (*configure_prefetch)(void *,uint32_t); /* Same context, atomic rejection. */
    void *context;
    /* Rejected endpoint writes must leave endpoint state unchanged. */
    bool (*port80)(void *,uint8_t);
};
void amd_fch_lpc_init(struct amd_fch_lpc *);
/* The represented PM MMIO alias is enabled at this diagnostic entry. */
bool amd_fch_lpc_in(struct amd_fch_lpc *,uint16_t,unsigned,uint32_t *);
bool amd_fch_lpc_out(struct amd_fch_lpc *,uint16_t,unsigned,uint32_t);
bool amd_fch_lpc_mmio_read(struct amd_fch_lpc *,uint32_t,void *,size_t);
bool amd_fch_lpc_mmio_write(struct amd_fch_lpc *,uint32_t,const void *,size_t);
bool amd_fch_lpc_config_read(void *,unsigned,unsigned,unsigned,unsigned,unsigned,uint32_t *);
bool amd_fch_lpc_config_write(void *,unsigned,unsigned,unsigned,unsigned,unsigned,uint32_t);
bool amd_fch_lpc_resume_ready(const struct amd_fch_lpc *);
#endif

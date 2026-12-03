#ifndef CROS_BOX_FIRMWARE_H
#define CROS_BOX_FIRMWARE_H
#include "crosvm.h"
#include <stdbool.h>
int firmware_prepare(struct guest_memory *memory);
/* Virtual Cr50 I2C profile with no optional ready IRQ; original driver uses
 * its documented readiness delay. Does not modify TPM responses or state. */
int firmware_prepare_profile(struct guest_memory *memory,bool tpm_polling);
/* CML/Comet Lake profile: 1 GiB RAM and a PCI MMIO window beginning at 1 GiB. */
int firmware_prepare_cml_profile(struct guest_memory *memory,bool tpm_polling);
/* Extract the unique bounded RO_FRID from a validated FMAP in the attached ROM.
 * Output is unchanged on failure. This does not verify signatures or execute ROM. */
bool firmware_rom_frid(const void *rom,size_t size,char out[64]);
/* CrOS-Box virtual identity. Caller derives frid with firmware_rom_frid from
 * the actually attached read-only ROM; this builder does not establish provenance.
 * The PCI window starts at 2 GiB; caller must allocate at most 2 GiB RAM.
 * FWID remains the development loader; this is not physical Eve emulation. */
int firmware_prepare_eve_userspace(struct guest_memory *,bool,const char frid[64]);
/* Experimental Nautilus crosid identity only: FRID comes from the attached
 * original RO_FRID; SKU 0 comes from the standard Nautilus ROOT-A config.
 * The generated DSDT omits unverified board I2C/GPIO devices. This is not a
 * Nautilus firmware, EC, TPM, GPU, or verified-boot profile. */
int firmware_prepare_nautilus_userspace(struct guest_memory *,bool,const char frid[64]);
/* Append opt-in virtual GOOG0004 LPC discovery; rejects repeated attachment. */
int firmware_add_ec_probe(struct guest_memory *);
/* Publish one unmodified x86 AMD option ROM through a coreboot-shaped VFCT
 * ACPI table. The VFCT PCI identity comes from the endpoint; its PCIR device
 * ID may differ, as with the preserved Liara/Stoney recovery ROM. */
int firmware_add_vfct(struct guest_memory *,const uint8_t *rom,size_t rom_size,
                      uint8_t bus,uint8_t device,uint8_t function,
                      uint16_t vendor_id,uint16_t device_id);
#endif

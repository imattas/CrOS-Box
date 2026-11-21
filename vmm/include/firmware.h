#ifndef CROS_BOX_FIRMWARE_H
#define CROS_BOX_FIRMWARE_H
#include "crosvm.h"
#include <stdbool.h>
int firmware_prepare(struct guest_memory *memory);
/* Virtual Cr50 I2C profile with no optional ready IRQ; original driver uses
 * its documented readiness delay. Does not modify TPM responses or state. */
int firmware_prepare_profile(struct guest_memory *memory,bool tpm_polling);
#endif

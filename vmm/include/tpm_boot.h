#ifndef CROS_TPM_BOOT_H
#define CROS_TPM_BOOT_H
#include "cr50.h"
/* Diagnostic host-side OS handoff, not execution of Chromebook firmware. */
bool tpm_boot_os_handoff(cr50_execute execute, void *context);
#endif

#ifndef CROS_BOX_AMD_PM_H
#define CROS_BOX_AMD_PM_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Partial pinned Picasso PM1 device. No timer, SCI/SMI delivery, or GPEs yet. */
struct amd_pm {
    uint16_t status,control;
    unsigned sleep_type; /* Accepted platform request, not proof of system suspend. */
    void *context;
    /* Must reject without platform side effects. Success transfers execution
     * control to the platform, which must suspend/stop the CPU before continuing.
     * The callback must not reenter or mutate this device. */
    bool (*sleep_request)(void *,unsigned);
};
/* Explicit diagnostic cold S0 entry; clears handlers too. Not an S4/S5 resume. */
void amd_pm_cold_reset(struct amd_pm *);
bool amd_pm_read(void *,uint32_t,void *,size_t);
bool amd_pm_write(void *,uint32_t,const void *,size_t);
/* Platform reports actual S1/S3 wake. S4/S5 require a firmware reboot path. */
bool amd_pm_wake(struct amd_pm *);
#endif

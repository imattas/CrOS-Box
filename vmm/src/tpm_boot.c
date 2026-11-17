#include "tpm_boot.h"
#include <stdio.h>

static uint32_t be32(const uint8_t *p)
{ return (uint32_t)p[0]<<24 | (uint32_t)p[1]<<16 | (uint32_t)p[2]<<8 | p[3]; }

static bool run(cr50_execute execute, void *context, const char *name,
                const uint8_t *command, size_t length)
{
    uint8_t response[32];
    size_t size = sizeof(response);
    if (!execute(context, command, length, response, &size) || size < 10
        || size > sizeof(response) || be32(response+2) != size) {
        fprintf(stderr, "TPM OS handoff %s: engine/framing failure\n", name);
        return false;
    }
    uint32_t rc = be32(response+6);
    if (rc || response[0] != 0x80 || response[1] != command[1]) {
        fprintf(stderr, "TPM OS handoff %s failed: rc=0x%08x\n", name, rc);
        return false;
    }
    return true;
}

bool tpm_boot_os_handoff(cr50_execute execute, void *context)
{
    if (!execute) return false;
    static const uint8_t startup[] = {0x80,1,0,0,0,12,0,0,1,0x44,0,0};
    static const uint8_t selftest[] = {0x80,1,0,0,0,11,0,0,1,0x43,1};
    /* Same HierarchyControl operation as vboot TlclLockPhysicalPresence:
     * authorize with platform's empty reset password, disable platform only.
     * No Clear, NV rewrite, ownership reset, or synthetic TPM result. */
    static const uint8_t hierarchy[] = {0x80,2,0,0,0,32,0,0,1,0x21,0x40,0,0,0x0c,
        0,0,0,9,0x40,0,0,9,0,0,0,0,0,0x40,0,0,0x0c,0};
    return run(execute, context, "Startup(CLEAR)", startup, sizeof(startup))
        && run(execute, context, "SelfTest(full)", selftest, sizeof(selftest))
        && run(execute, context, "HierarchyControl(platform off)", hierarchy, sizeof(hierarchy));
}

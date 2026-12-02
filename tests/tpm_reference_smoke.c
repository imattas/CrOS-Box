/* Experimental engine validation only. Uses the upstream simulator platform,
 * including its unsuitable test entropy/NV policy. Never link into the VMM. */
#include <stdio.h>
#include <string.h>
#include "Platform.h"

static unsigned char reply[4096];
static uint32_t reply_size;

static int command(const char *name, unsigned char *request, uint32_t size,
                   uint32_t expected_rc)
{
    unsigned char *response = reply;
    reply_size = sizeof(reply);
    _plat__RunCommand(size, request, &reply_size, &response);
    if (!response || reply_size < 10 || reply_size > sizeof(reply)) return 0;
    if (response != reply) memmove(reply, response, reply_size);
    uint32_t encoded_size = ((uint32_t)reply[2] << 24) | ((uint32_t)reply[3] << 16)
                            | ((uint32_t)reply[4] << 8) | reply[5];
    if (reply[0] != 0x80 || reply[1] != 1 || encoded_size != reply_size) return 0;
    uint32_t rc = ((uint32_t)reply[6] << 24) | ((uint32_t)reply[7] << 16)
                  | ((uint32_t)reply[8] << 8) | reply[9];
    printf("%s: rc=%08x bytes=%u\n", name, rc, reply_size);
    return rc == expected_rc;
}

int main(void)
{
    /* Runner must use a new temporary working directory for the NVChip fixture. */
    FILE *existing = fopen("NVChip", "rb");
    if (existing) { fclose(existing); return 2; }
    if (_plat__NVEnable(NULL, 0) != 0 || TPM_Manufacture(MANUF_FIRST_TIME) != MANUF_OK)
        return 3;
    _plat__Signal_PowerOn();
    _plat__Signal_Reset();
    _plat__SetNvAvail();
    unsigned char startup[] = {0x80,1,0,0,0,12,0,0,1,0x44,0,0};
    unsigned char selftest[] = {0x80,1,0,0,0,11,0,0,1,0x43,1};
    unsigned char random[] = {0x80,1,0,0,0,12,0,0,1,0x7b,0,32};
    unsigned char hash[] = {0x80,1,0,0,0,21,0,0,1,0x7d,0,3,'a','b','c',
                            0,0x0b,0x40,0,0,7};
    unsigned char unknown[] = {0x80,1,0,0,0,10,0xff,0xff,0xff,0xff};
    static const unsigned char sha256_abc[32] = {
        0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
        0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
    if (!command("Startup", startup, sizeof(startup), 0)
        || !command("SelfTest(full)", selftest, sizeof(selftest), 0)
        || !command("GetRandom", random, sizeof(random), 0)
        || reply_size != 44 || reply[10] != 0 || reply[11] != 32
        || !command("Hash(SHA256,abc)", hash, sizeof(hash), 0)
        || reply_size < 44 || reply[10] != 0 || reply[11] != 32
        || memcmp(reply + 12, sha256_abc, 32)
        || !command("Unsupported command", unknown, sizeof(unknown), 0x143)) return 4;
    _plat__Signal_PowerOff();
    puts("Reference engine smoke passed; simulator platform is test-only.");
    return 0;
}

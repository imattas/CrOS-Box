#include "amd_stoney_clock.h"

bool amd_stoney_xclk_10khz(uint32_t *value)
{
    if (!value)
        return false;
    *value = AMD_STONEY_XCLK_10KHZ;
    return true;
}

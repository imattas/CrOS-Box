#include "amd_stoney_clock.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    uint32_t value = 0;
    assert(amd_stoney_xclk_10khz(&value));
    assert(value == 10000U);
    assert(!amd_stoney_xclk_10khz(NULL));
    puts("Stoney APU XCLK source-backed 100 MHz contract passed");
    return 0;
}

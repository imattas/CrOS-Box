#ifndef CROS_BOX_AMD_STONEY_CLOCK_H
#define CROS_BOX_AMD_STONEY_CLOCK_H

#include <stdbool.h>
#include <stdint.h>

/* AMDGPU clock values are expressed in 10 kHz units. */
#define AMD_STONEY_XCLK_10KHZ UINT32_C(10000)

/* Source-backed Stoney APU XCLK; this does not execute SMU firmware. */
bool amd_stoney_xclk_10khz(uint32_t *value);

#endif

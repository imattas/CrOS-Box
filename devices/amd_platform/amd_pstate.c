#include "amd_pstate.h"
/* AMD OSRR 56255 rev3.03: PStateCurLim and PStateDef. Only P0 permitted;
 * P0 enabled, CpuFid=40, CpuDfsId=8 -> 1000 MHz. Reserved bits zero.
 * VID/Idd fields are diagnostic zero values, not measured electrical data.
 * Firmware source e6103af7ae cpu/tsc/tsc_freq.c uses these frequency fields. */
#define PSTATE_0 UINT64_C(0x8000000000000828)
bool amd_pstate_read(uint32_t index,uint64_t *value) {
    if(!value)return false;
    if(index==0xc0010061){*value=0;return true;}
    if(index==0xc0010064){*value=PSTATE_0;return true;}
    return false;
}
uint64_t amd_pstate_tsc_hz(void) {
    return UINT64_C(200000000)*(PSTATE_0&255)/((PSTATE_0>>8)&63);
}
bool amd_pstate_ticks(uint64_t elapsed,uint64_t counter_hz,uint64_t *ticks) {
    uint64_t hz=amd_pstate_tsc_hz();
    if(!ticks || !counter_hz || counter_hz>UINT64_MAX/hz)return false;
    *ticks=(elapsed/counter_hz)*hz+(elapsed%counter_hz)*hz/counter_hz;
    return true;
}

#ifndef CROS_BOX_AMD_PSTATE_H
#define CROS_BOX_AMD_PSTATE_H
#include <stdbool.h>
#include <stdint.h>
/* Fixed diagnostic timing profile, not a physical Gumboz CPU profile.
 * Only current limit and P0 definition reads are supported. No transitions,
 * voltage/current simulation, boost, other definitions or write semantics. */
bool amd_pstate_read(uint32_t,uint64_t *);
uint64_t amd_pstate_tsc_hz(void);
/* Scale elapsed host counter ticks, floor fractional ticks, wrap TSC modulo
 * 2^64. Reject zero/too-large counter rates with output unchanged. */
bool amd_pstate_ticks(uint64_t elapsed,uint64_t counter_hz,uint64_t *ticks);
#endif

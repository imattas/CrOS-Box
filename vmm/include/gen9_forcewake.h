#ifndef CROS_GEN9_FORCEWAKE_H
#define CROS_GEN9_FORCEWAKE_H
#include <stdbool.h>
#include <stdint.h>

enum gen9_fw_domain { GEN9_FW_RENDER, GEN9_FW_GT, GEN9_FW_MEDIA, GEN9_FW_COUNT };
struct gen9_forcewake {
    uint16_t request[GEN9_FW_COUNT];
    uint16_t ack[GEN9_FW_COUNT];
    bool ready[GEN9_FW_COUNT];
    uint16_t gt_scratch;
};
/* Construct a configured, quiescent state with no requests and no ready domains.
 * This is NOT a physical GPU reset. Caller supplies known GT scratch state.
 * Owner serializes all calls; no MMIO attachment or power timing is implied. */
void gen9_forcewake_init(struct gen9_forcewake *,uint16_t gt_scratch);
/* Owner reports actual domain readiness. Power-down requires no outstanding
 * requests and owner-confirmed quiescence. Never completes GPU work itself. */
bool gen9_forcewake_ready(struct gen9_forcewake *,unsigned domain,bool ready,bool quiescent);
/* BAR0-relative aligned dword accesses only. Request writes are masked.
 * Only acknowledgement reads are supported; CPU ack writes and request
 * readback remain unsupported. Failed accesses preserve state and output. */
bool gen9_forcewake_access(struct gen9_forcewake *,uint64_t,unsigned,bool,uint32_t *);
#endif

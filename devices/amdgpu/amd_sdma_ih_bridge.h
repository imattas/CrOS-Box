#ifndef AMD_SDMA_IH_BRIDGE_H
#define AMD_SDMA_IH_BRIDGE_H
#include "amd_ih_controller.h"

/* Connect the documented SDMA 4.1 TRAP route to an explicitly configured IH
 * controller.  The owner supplies all non-route event metadata; this bridge
 * only applies the published SDMA client/source/ring fields and the TRAP
 * context.  It does not select a board, reset value, or interrupt policy. */
struct amd_sdma_ih_bridge {
    struct amd_ih_controller *controller;
    struct amd_ih_event event;
};

bool amd_sdma_ih_bridge_init(struct amd_sdma_ih_bridge *,
    struct amd_ih_controller *,const struct amd_ih_event *);
/* Suitable for struct amd_sdma.trap/trap_context. */
bool amd_sdma_ih_bridge_trap(void *,uint32_t);

#endif

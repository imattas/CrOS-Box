#ifndef AMD_STONEY_SDMA_IH_BRIDGE_H
#define AMD_STONEY_SDMA_IH_BRIDGE_H
#include "amd_ih_controller.h"
struct amd_stoney_sdma_ih_bridge {
    struct amd_ih_controller *controller;
    struct amd_ih_event event;
    uint8_t ring_id;
};
bool amd_stoney_sdma_ih_bridge_init(struct amd_stoney_sdma_ih_bridge *,
    struct amd_ih_controller *,const struct amd_ih_event *,uint8_t ring_id);
bool amd_stoney_sdma_ih_bridge_trap(void *,uint32_t);
#endif

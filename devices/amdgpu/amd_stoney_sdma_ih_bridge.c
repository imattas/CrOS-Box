#include "amd_stoney_sdma_ih_bridge.h"
bool amd_stoney_sdma_ih_bridge_init(struct amd_stoney_sdma_ih_bridge *out,
    struct amd_ih_controller *controller,const struct amd_ih_event *event,
    uint8_t ring_id) {
    if(!out || !controller || !event || !controller->initialized ||
       controller->transport.stopped || ring_id>0x0f)return false;
    struct amd_stoney_sdma_ih_bridge next={.controller=controller,
        .event=*event,.ring_id=ring_id};
    *out=next; return true;
}
bool amd_stoney_sdma_ih_bridge_trap(void *context,uint32_t trap_context) {
    struct amd_stoney_sdma_ih_bridge *b=context;
    if(!b || !b->controller)return false;
    struct amd_ih_event event=b->event;
    if(!amd_ih_stoney_sdma_route(&event,b->ring_id,trap_context))return false;
    uint8_t encoded[32]; if(!amd_ih_event_encode(&event,encoded))return false;
    return amd_ih_controller_event(b->controller,encoded)==AMD_IH_CONTROL_OK;
}

#include "amd_sdma_ih_bridge.h"

bool amd_sdma_ih_bridge_init(struct amd_sdma_ih_bridge *out,
    struct amd_ih_controller *controller,const struct amd_ih_event *event) {
    if(!out || !controller || !event || !controller->initialized ||
       controller->transport.stopped)return false;
    struct amd_sdma_ih_bridge next={.controller=controller,.event=*event};
    *out=next;
    return true;
}

bool amd_sdma_ih_bridge_trap(void *context,uint32_t trap_context) {
    struct amd_sdma_ih_bridge *b=context;
    if(!b || !b->controller)return false;
    struct amd_ih_event event=b->event;
    if(!amd_ih_sdma41_gfx_route(&event,trap_context))return false;
    uint8_t encoded[32];
    if(!amd_ih_event_encode(&event,encoded))return false;
    return amd_ih_controller_event(b->controller,encoded)==AMD_IH_CONTROL_OK;
}

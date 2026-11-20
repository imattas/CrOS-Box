#include "amd_ih_controller.h"
static bool live(const struct amd_ih_controller *c) {
    return c && c->initialized && !c->transport.stopped;
}
static bool enabled(const struct amd_ih_controller *c) {
    return c->source_enabled && c->ring_enabled && c->interrupt_enabled;
}
bool amd_ih_controller_init(struct amd_ih_controller *out,const struct amd_ih_transport *t) {
    if(!out || !t || t->stopped || t->rptr!=t->wptr)return false;
    struct amd_ih_controller next={0};
    if(!amd_ih_transport_init(&next.transport,t->base,t->bytes,t->writeback,t->rptr,t->wptr,
        t->context,t->write,t->deliver))return false;
    next.initialized=true;*out=next;return true;
}
enum amd_ih_control_result amd_ih_controller_configure(struct amd_ih_controller *c,
    bool source,bool ring,bool interrupt,bool rearm) {
    if(!live(c))return AMD_IH_CONTROL_INVALID;
    if(c->pending)return AMD_IH_CONTROL_PENDING_UNSUPPORTED;
    if(source && ring && interrupt && !rearm)return AMD_IH_CONTROL_REARM_UNSUPPORTED;
    c->source_enabled=source;c->ring_enabled=ring;c->interrupt_enabled=interrupt;c->rearm=rearm;
    c->armed=enabled(c) && rearm;return AMD_IH_CONTROL_OK;
}
enum amd_ih_control_result amd_ih_controller_event(struct amd_ih_controller *c,const uint8_t event[32]) {
    if(!live(c) || !event)return AMD_IH_CONTROL_INVALID;
    if(!enabled(c))return AMD_IH_CONTROL_MASKED_UNSUPPORTED;
    if(c->pending)return AMD_IH_CONTROL_PENDING_UNSUPPORTED;
    if(!c->armed || !c->rearm)return AMD_IH_CONTROL_REARM_UNSUPPORTED;
    c->armed=false;
    enum amd_ih_result r=amd_ih_transport_publish(&c->transport,event,true);
    /* Retain knowledge of an already published entry even if delivery failed. */
    c->pending=c->transport.rptr!=c->transport.wptr;
    return r==AMD_IH_OK?AMD_IH_CONTROL_OK:AMD_IH_CONTROL_IO_FAILED;
}
enum amd_ih_control_result amd_ih_controller_ack(struct amd_ih_controller *c,uint32_t pointer) {
    if(!live(c) || !c->pending || !c->rearm || pointer!=c->transport.wptr)
        return AMD_IH_CONTROL_INVALID;
    if(!amd_ih_transport_consume(&c->transport,pointer))return AMD_IH_CONTROL_INVALID;
    c->pending=false;c->armed=enabled(c);return AMD_IH_CONTROL_OK;
}

#ifndef AMD_IH_TRANSPORT_H
#define AMD_IH_TRANSPORT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Consumer-visible IH vector fields. Values are supplied by the event owner,
 * never inferred as physical GPU defaults. Wider host types allow rejection
 * rather than silent truncation. No timestamp clock or PASID allocator. */
struct amd_ih_event {
    uint32_t client_id,source_id,ring_id,vmid,vmid_source;
    uint64_t timestamp;
    uint32_t timestamp_source,pasid,node_id,source_data[4];
};
/* Encode exactly eight little-endian dwords; preserve output on rejection.
 * Unused encoding bits are zero, not claims about hardware register values. */
bool amd_ih_event_encode(const struct amd_ih_event *,uint8_t out[32]);
/* SDMA 4.1.x instance-zero GFX root-queue route, VMID zero only. Set the
 * source/client/ring and packet context; preserve explicitly supplied other
 * metadata. This is not a controller gate or a physical board selection. */
bool amd_ih_sdma41_gfx_route(struct amd_ih_event *,uint32_t context);
/* Stoney/Carrizo legacy IH route from pinned cz_ih/sdma_v3_0 sources. */
bool amd_ih_stoney_sdma_route(struct amd_ih_event *,uint8_t ring_id,
    uint32_t context);
/* Bus-address IH publication primitive, not an MMIO controller. The owner
 * supplies validated event bytes and authorizes each interrupt from its real
 * controller state. This API defines no reset values, mask/rearm policy,
 * timestamp clock, PASID, PCI identity or overflow behavior. */
struct amd_ih_transport {
    uint64_t base,writeback;
    uint32_t bytes,rptr,wptr;
    bool stopped;
    void *context;
    /* Synchronous physical system DMA. False may leave partial bytes; the
     * transport latches stopped and never reports publication success. */
    bool (*write)(void *,uint64_t,const void *,size_t);
    /* Actual interrupt submission; called only after vector and WPTR writes.
     * No no-op backend is a valid hardware implementation. */
    bool (*deliver)(void *);
};
enum amd_ih_result { AMD_IH_OK,AMD_IH_CONFIG,AMD_IH_FULL,AMD_IH_DMA,
    AMD_IH_DELIVERY,AMD_IH_STOPPED,AMD_IH_NOT_AUTHORIZED };
/* Explicitly supplied ring state, never implicit physical GPU reset state.
 * Ring and writeback must not overlap. Pointer units are bytes. */
bool amd_ih_transport_init(struct amd_ih_transport *,uint64_t,uint32_t,
    uint64_t,uint32_t,uint32_t,void *,
    bool (*)(void *,uint64_t,const void *,size_t),bool (*)(void *));
/* event is exactly eight little-endian dwords, already derived by the owner.
 * authorization=false rejects without DMA; it does NOT model masked-event
 * discard, retention or re-enable. Full-ring overflow is an explicit stop. */
enum amd_ih_result amd_ih_transport_publish(struct amd_ih_transport *,
    const uint8_t event[32],bool authorization);
/* Validate consumer progress only; does not acknowledge APIC EOI or rearm IH.
 * No caller may use this as evidence that either operation occurred. */
bool amd_ih_transport_consume(struct amd_ih_transport *,uint32_t);
#endif

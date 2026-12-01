#ifndef CROS_VIRTIO_SPLIT_H
#define CROS_VIRTIO_SPLIT_H
#include "crosvm.h"
#include <stdbool.h>
struct virtio_split;
typedef bool (*virtio_dma_allow)(void *, uint64_t, size_t, bool);
/* Modern little-endian direct split ring. No INDIRECT_DESC, EVENT_IDX,
 * NOTIFY_ON_EMPTY, IN_ORDER or packed-ring features may be negotiated.
 * Queue size is 1..256, power of two; messages are bounded to 64 KiB in
 * each direction. Unsupported/malformed accesses return explicit failure.
 * Owner serializes RAM, DMA policy and queue operations, including the entire
 * take/finish interval. Policy is mandatory, pure, and cannot mutate memory.
 * This is a fresh queue with device indices zero, not a migration restore.
 * Caller owns RAM and must keep it mapped until destroy; ring areas disjoint.
 * No PCI, IRQ injection, device-status or GPU command semantics here. */
struct virtio_split *virtio_split_create(struct guest_memory, unsigned,
    uint64_t desc, uint64_t avail, uint64_t used, virtio_dma_allow, void *);
void virtio_split_destroy(struct virtio_split *);
/* Returns 1 with copied request and writable capacity, 0 when empty, -1 on
 * failure. Only one request can be pending. Failure leaves RAM/output intact.
 * Host outputs must be disjoint from RAM, queue and each other. */
int virtio_split_take(struct virtio_split *, void *, size_t capacity,
    size_t *request_bytes, size_t *response_capacity);
/* Publish response bytes, used {head,length}, then used.idx. Zero-byte
 * completions support cursor commands. notify reports the unsuppressed used
 * notification obligation, not delivery. Failure changes neither RAM nor
 * pending state; owner must not commit command effects before validation.
 * Host response and notify must be disjoint from RAM/queue/each other. */
bool virtio_split_finish(struct virtio_split *, const void *, size_t, bool *notify);
/* Called after complete DMA/output preflight, before any response/used write.
 * Callback must return false without effects on failure. It cannot reenter the
 * queue operations or alter guest RAM, DMA policy, response buffer or transport
 * state. Pure backing-DMA policy queries through the transport are permitted.
 * Owner holds serialization throughout; successful apply has no fallible
 * publication steps remaining. NULL apply retains ordinary finish behavior. */
typedef bool (*virtio_apply)(void *);
bool virtio_split_finish_apply(struct virtio_split *,const void *,size_t,bool *,virtio_apply,void *);
/* Destroy only after owner quiesces device work; it does not alter guest RAM.
 * Recreate after device reset and driver queue reinitialization. */
#endif

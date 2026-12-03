#ifndef CROS_VIRTIO_COMMON_H
#define CROS_VIRTIO_COMMON_H
#include "virtio_split.h"
/* Modern PCI common configuration for two direct queues (GPU control/cursor).
 * The owner supplies the device feature bits; the generic wrapper offers only
 * VERSION_1. No MSI-X, EVENT_IDX, INDIRECT or ring reset.
 * All calls and guest RAM accesses are serialized; backing memory and pure
 * DMA policy remain valid through destroy. Reset is synchronous: owner must
 * quiesce command work first and reset its GPU resources in the same operation.
 * This is not a PCI function: owner supplies BAR/capabilities, command gates,
 * configuration-space interrupt status and actual INTx routing. */
struct virtio_common;
struct virtio_common *virtio_common_create(struct guest_memory,virtio_dma_allow,void *);
struct virtio_common *virtio_common_create_with_features(struct guest_memory,
    virtio_dma_allow,void *,uint64_t device_features);
void virtio_common_destroy(struct virtio_common *);
/* Synchronous device/platform reset. Discards both queue configurations,
 * negotiated features, status, ISR state, and config generation. */
void virtio_common_reset_state(struct virtio_common *);
/* Byte offsets in the original 56-byte common configuration structure.
 * Natural field widths only; queue addresses accept aligned 32-bit halves
 * or 64-bit fields. Unknown, RO writes and invalid sequences fail explicitly.
 * Outputs must not alias device state or guest RAM. */
bool virtio_common_read(struct virtio_common *,unsigned offset,unsigned width,uint64_t *);
bool virtio_common_write(struct virtio_common *,unsigned offset,unsigned width,uint64_t);
/* Notify aperture has two words, multiplier 2, queue_notify_off = queue index.
 * A notification is only a hint: it does not consume or complete work. */
bool virtio_common_notify(struct virtio_common *,unsigned byte_offset,unsigned width,uint64_t);
int virtio_common_take(struct virtio_common *,unsigned queue,bool bus_master,
    void *,size_t,size_t *,size_t *);
bool virtio_common_finish(struct virtio_common *,unsigned queue,bool bus_master,
    const void *,size_t);
bool virtio_common_finish_apply(struct virtio_common *,unsigned,bool,const void *,size_t,virtio_apply,void *);
/* Device backing DMA: excludes metadata of BOTH enabled queues. */
bool virtio_common_payload_allowed(struct virtio_common *,uint64_t,size_t,bool);
/* ISR bit0 is latched only after an unsuppressed used completion; reading
 * the single byte clears it. PCI Interrupt Disable masks the line, not ISR.
 * No device-specific configuration changes are generated in this component. */
bool virtio_common_isr_read(struct virtio_common *,unsigned width,uint8_t *);
bool virtio_common_irq(const struct virtio_common *,bool pci_interrupt_disable);
bool virtio_common_feature_enabled(const struct virtio_common *,unsigned bit);
uint64_t virtio_common_driver_features(const struct virtio_common *);
uint8_t virtio_common_status(const struct virtio_common *);
bool virtio_common_config_change(struct virtio_common *);
uint8_t virtio_common_config_generation(const struct virtio_common *);
#endif

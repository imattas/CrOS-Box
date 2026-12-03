#ifndef CROS_VIRTIO_GPU_PCI_H
#define CROS_VIRTIO_GPU_PCI_H
#include "virtio_common.h"
struct virtio_gpu_pci;
/* Owner callbacks: placement and DMA are pure; IRQ receives actual level
 * transitions. Device-config callback handles its 16-byte GPU config area and
 * must leave state unchanged on failure. Reset must quiesce/reset GPU work
 * synchronously, or fail without effects. None may reenter this model.
 * All access is serialized against guest execution and command processing. */
typedef bool (*virtio_pci_place)(void *,uint64_t,size_t);
typedef void (*virtio_pci_irq)(void *,bool);
typedef bool (*virtio_gpu_config)(void *,unsigned,unsigned,bool,uint64_t *);
typedef bool (*virtio_gpu_reset)(void *);
struct virtio_gpu_pci *virtio_gpu_pci_create(struct guest_memory,uint32_t bar,
    uint8_t irq_line,virtio_dma_allow,virtio_pci_place,virtio_pci_irq,
    virtio_gpu_config,virtio_gpu_reset,void *);
void virtio_gpu_pci_destroy(struct virtio_gpu_pci *);
/* Reset the PCI function and transport after owner quiesces guest execution.
 * Calls the device reset callback before changing transport/PCI state. */
bool virtio_gpu_pci_system_reset(struct virtio_gpu_pci *);
bool virtio_gpu_pci_read(struct virtio_gpu_pci *,unsigned,unsigned,uint32_t *);
bool virtio_gpu_pci_write(struct virtio_gpu_pci *,unsigned,unsigned,uint32_t);
bool virtio_gpu_pci_mmio(struct virtio_gpu_pci *,uint64_t,unsigned,bool,uint64_t *);
int virtio_gpu_pci_take(struct virtio_gpu_pci *,unsigned,void *,size_t,size_t *,size_t *);
bool virtio_gpu_pci_finish(struct virtio_gpu_pci *,unsigned,const void *,size_t);
bool virtio_gpu_pci_finish_apply(struct virtio_gpu_pci *,unsigned,const void *,size_t,virtio_apply,void *);
bool virtio_gpu_pci_payload_allowed(struct virtio_gpu_pci *,uint64_t,size_t,bool);
bool virtio_gpu_pci_feature_enabled(const struct virtio_gpu_pci *,unsigned bit);
/* Notify the transport after a real display/EDID topology change. Publishes
 * VIRTIO_GPU_EVENT_DISPLAY in events_read and raises config-change ISR bit 1;
 * events_clear is acknowledged through the GPU config window. */
bool virtio_gpu_pci_config_change(struct virtio_gpu_pci *);
/* Pop a coalesced notification hint (0/1), or -1 when none. No DMA/completion. */
int virtio_gpu_pci_hint(struct virtio_gpu_pci *);
/* Modern 1af4:1050 display-other function, revision 1, 4 KiB BAR0.
 * Common 0x000, notify 0x100, ISR 0x200, GPU config 0x300.
 * No VGA, ROM, MSI/MSI-X, power-management or extended config capabilities.
 * Owner routes BDF/config/MMIO, polls queues after notifications, and validates
 * its platform's collision/IRQ topology. Unsupported MMIO/commands must stop.
 * Config-space RO fields ignore writes as PCI RO semantics require; not a
 * successful device operation. Outputs must not alias device or guest memory.
 * Destroy requires quiesced owner work and deasserts any active interrupt. */
#endif

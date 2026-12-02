#ifndef CROS_BOX_AHCI_INTERRUPT_H
#define CROS_BOX_AHCI_INTERRUPT_H
#include <stdbool.h>
#include <stdint.h>

/* AHCI 1.3.1 3.1.3, 3.3.5-6 and 10.7: serialized pin-interrupt tiers.
 * No MSI, CCC, MMIO dispatcher, PCI routing or hardware profile is implied.
 * Each borrowed status word is the sole PxIS storage for that port (e.g. the
 * D2H receiver's interrupt_status). Its address must remain stable for the
 * lifetime of this object. Sources must publish DMA before setting causes.
 * The owner MUST sync after each source change, before exposing registers or
 * the interrupt level to the guest. Reads do not create or consume events.
 * SError/PHY owners clear the corresponding RO PxIS causes; this module cannot
 * infer those events. Full reset and cancellation remain controller work. */
struct ahci_interrupt_port {
    uint32_t *status;
    uint32_t enable,enable_mask;
};
enum ahci_interrupt_change { AHCI_INTERRUPT_SYNC,AHCI_INTERRUPT_ACK,AHCI_INTERRUPT_RESET };
typedef void (*ahci_interrupt_observer)(void *,uint32_t before,uint32_t after,enum ahci_interrupt_change);
struct ahci_interrupt {
    struct ahci_interrupt_port ports[32];
    uint32_t implemented,status;
    bool initialized;
    ahci_interrupt_observer observer;void *observer_context;
};
/* Zero-initialize once. Nonzero PI; one distinct status word per implemented
 * port. Masks contain all mandatory PxIE bits (0x7dc0007f), optionally CPDE and
 * DMPE as justified by port capabilities; this is not capability discovery.
 * Unimplemented entries must be null/zero. Failure leaves the object unchanged.
 * Existing source causes are retained; all enables initially clear. */
bool ahci_interrupt_init(struct ahci_interrupt *,uint32_t implemented,
    uint32_t *const sources[32],const uint32_t enable_masks[32]);
/* Bind once before enabling ports, with global status clear. No initial event.
 * Synchronous, serialized transition notification AFTER committing IS. Observer
 * must not re-enter/mutate any controller/device or retain pointers to locals.
 * Context must outlive the interrupt owner. It must retain/report its own errors
 * to its runtime owner; this notification has no delivery-success semantics.
 * Reports even masked IS changes, and intermediate ACK-clear/SYNC-reassert.
 * Not an MSI mode, queue, mask policy or interrupt delivery acknowledgment. */
bool ahci_interrupt_observe(struct ahci_interrupt *,ahci_interrupt_observer,void *context);
/* Global reset domain only; caller separately resets port sources/enables.
 * Binding survives. No synchronization/reassertion occurs in this operation. */
void ahci_interrupt_reset_global(struct ahci_interrupt *);
void ahci_interrupt_sync(struct ahci_interrupt *);
bool ahci_interrupt_enable(struct ahci_interrupt *,unsigned port,uint32_t value);
/* W1C only. RO/unsupported/reserved bits in guest writes have no effect. */
bool ahci_interrupt_ack_port(struct ahci_interrupt *,unsigned port,uint32_t value);
void ahci_interrupt_ack_global(struct ahci_interrupt *,uint32_t value);
/* Logical asserted level, not a pulse or interrupt injection. PCI routing and
 * IOAPIC level delivery are the caller's responsibility. Pin mode only. */
bool ahci_interrupt_line(const struct ahci_interrupt *,bool ghc_ie,bool pci_interrupt_disabled);
#endif

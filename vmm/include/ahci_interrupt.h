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
struct ahci_interrupt {
    struct ahci_interrupt_port ports[32];
    uint32_t implemented,status;
    bool initialized;
};
/* Zero-initialize once. Nonzero PI; one distinct status word per implemented
 * port. Masks contain all mandatory PxIE bits (0x7dc0007f), optionally CPDE and
 * DMPE as justified by port capabilities; this is not capability discovery.
 * Unimplemented entries must be null/zero. Failure leaves the object unchanged.
 * Existing source causes are retained; all enables initially clear. */
bool ahci_interrupt_init(struct ahci_interrupt *,uint32_t implemented,
    uint32_t *const sources[32],const uint32_t enable_masks[32]);
void ahci_interrupt_sync(struct ahci_interrupt *);
bool ahci_interrupt_enable(struct ahci_interrupt *,unsigned port,uint32_t value);
/* W1C only. RO/unsupported/reserved bits in guest writes have no effect. */
bool ahci_interrupt_ack_port(struct ahci_interrupt *,unsigned port,uint32_t value);
void ahci_interrupt_ack_global(struct ahci_interrupt *,uint32_t value);
/* Logical asserted level, not a pulse or interrupt injection. PCI routing and
 * IOAPIC level delivery are the caller's responsibility. Pin mode only. */
bool ahci_interrupt_line(const struct ahci_interrupt *,bool ghc_ie,bool pci_interrupt_disabled);
#endif

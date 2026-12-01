#ifndef CROS_E1000_INTERRUPT_H
#define CROS_E1000_INTERRUPT_H
#include <stdbool.h>
#include <stdint.h>
/* Serialized 82540 cause/mask block, ITR=0 only. Output is the interrupt
 * condition, before PCI interrupt-disable and platform routing. No MSI model.
 * Callbacks must be synchronous and non-reentrant. */
struct e1000_interrupt {
    uint32_t causes,mask,throttle;
    bool asserted;
    bool delivery_disabled;
    void (*line)(void *,bool);
    void *context;
};
/* Fresh unbound object only; caller supplies initial mask, not a reset claim. */
bool e1000_interrupt_init(struct e1000_interrupt *,uint32_t,void (*)(void *,bool),void *);
/* Actual event producers must establish completion before calling this. */
bool e1000_interrupt_event(struct e1000_interrupt *,uint32_t);
/* PCI COMMAND.INTX_DISABLE gates line delivery without discarding causes. */
bool e1000_interrupt_set_delivery_enabled(struct e1000_interrupt *,bool);
/* BAR-relative byte offsets, aligned 32-bit accesses only. False preserves
 * state/output. Owner must stop or surface unsupported accesses, never ignore. */
bool e1000_interrupt_read(struct e1000_interrupt *,uint32_t,unsigned,uint32_t *);
bool e1000_interrupt_write(struct e1000_interrupt *,uint32_t,unsigned,uint32_t);
#endif

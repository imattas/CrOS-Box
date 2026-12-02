#ifndef CROS_E1000_MDIC_H
#define CROS_E1000_MDIC_H
#include "e1000_interrupt.h"
enum e1000_mdi_result { E1000_MDI_PENDING,E1000_MDI_DONE,E1000_MDI_READ_ERROR,E1000_MDI_UNSUPPORTED };
struct e1000_mdi_request {bool write;uint8_t phy,reg;uint16_t data;};
/* Backend services one transaction: pending/unsupported must not modify PHY.
 * DONE on a write means the PHY operation actually took effect. Read errors
 * must supply actual sampled data; no fixed error payload is invented here. */
typedef enum e1000_mdi_result (*e1000_mdi_transfer)(void *,const struct e1000_mdi_request *,uint16_t *);
struct e1000_mdic {
    struct e1000_interrupt *interrupt;
    e1000_mdi_transfer transfer;
    void *context;
    uint32_t value;
    bool known,pending,stopped;
};
/* Fresh controller initialization, not cancellation/reset of an active PHY. */
bool e1000_mdic_init(struct e1000_mdic *,struct e1000_interrupt *,e1000_mdi_transfer,void *);
bool e1000_mdic_read(struct e1000_mdic *,unsigned width,uint32_t *);
bool e1000_mdic_write(struct e1000_mdic *,unsigned width,uint32_t);
/* Owner schedules progress; reads do not advance time or complete transfers.
 * No physical MDC frequency/latency is claimed by this transaction layer. */
bool e1000_mdic_service(struct e1000_mdic *);
#endif

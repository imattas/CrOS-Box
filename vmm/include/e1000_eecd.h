#ifndef CROS_E1000_EECD_H
#define CROS_E1000_EECD_H
#include "microwire93.h"
/* Explicit attached 64-word device, serialized ownership. No autoload/reset,
 * flash writes, EERD or physical latency model. Owner supplies the board's DO
 * pull level; no default electrical configuration is inferred. */
struct e1000_eecd {
    struct microwire93 chip;
    uint8_t pins;
    bool initialized,request,hardware_busy,pull_high;
};
bool e1000_eecd_init(struct e1000_eecd *,const uint16_t *,size_t,bool pull_high);
bool e1000_eecd_read(struct e1000_eecd *,uint32_t,unsigned,uint32_t *);
bool e1000_eecd_write(struct e1000_eecd *,uint32_t,unsigned,uint32_t);
/* Hardware owner must actually perform its transaction through this pin API.
 * Software waits while owned; releasing ownership requires CS deasserted.
 * These calls don't synthesize a scan result, autoload or completion. */
bool e1000_eecd_hardware_begin(struct e1000_eecd *);
bool e1000_eecd_hardware_pins(struct e1000_eecd *,bool,bool,bool);
bool e1000_eecd_hardware_end(struct e1000_eecd *);
#endif

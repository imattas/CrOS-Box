#ifndef CROS_BOX_LEGACY_H
#define CROS_BOX_LEGACY_H
#include <stdint.h>
#include <stdbool.h>
struct pic {uint8_t mask,irr,isr,base,step,icw1;bool read_isr,auto_eoi;};
struct pit_channel {uint32_t reload;uint64_t started;uint16_t latch;uint8_t access,mode,write_phase,read_phase;bool latched,enabled,fired;};
struct legacy {struct pic pic[2];struct pit_channel pit[3];uint16_t levels,elcr;uint8_t port61;};
void legacy_init(struct legacy *d);
void legacy_irq(struct legacy *d,unsigned irq,bool level);
int legacy_pending(struct legacy *d);
int legacy_ack(struct legacy *d);
bool legacy_port(uint16_t port);
uint8_t legacy_read(struct legacy *d,uint16_t port,uint64_t now_ns);
void legacy_write(struct legacy *d,uint16_t port,uint8_t value,uint64_t now_ns);
void legacy_tick(struct legacy *d,uint64_t now_ns);
#endif

#ifndef CROS_PS2_MOUSE_H
#define CROS_PS2_MOUSE_H
#include <stdbool.h>
#include <stdint.h>
/* Generic software PS/2 mouse, three-button stream protocol, ID 00.
 * All calls are serialized by the owner. Motion is already quantized counts;
 * positive Y points up. Overflow beyond +/-255 is explicitly unsupported.
 * Reset performs defaults after its ACK has left the device, on the next tick;
 * no physical-chip BAT delay or firmware execution is claimed. */
struct ps2_mouse {
 uint8_t output[4],head,count,last[4],last_count,packet[4],packet_count;
 uint8_t pending,rate,buttons,reported_buttons;
 bool enabled,resetting;
 int x,y;
 uint64_t clock,next_sample;
};
void ps2_mouse_init(struct ps2_mouse *);
bool ps2_mouse_command(struct ps2_mouse *,uint8_t);
bool ps2_mouse_motion(struct ps2_mouse *,int,int,uint8_t);
bool ps2_mouse_tick(struct ps2_mouse *,uint64_t);
bool ps2_mouse_peek(const struct ps2_mouse *,uint8_t *);
bool ps2_mouse_take(struct ps2_mouse *,uint8_t *);
#endif

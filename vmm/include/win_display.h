#ifndef CROS_WIN_DISPLAY_H
#define CROS_WIN_DISPLAY_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
struct win_display;
/* Single creating thread owns all operations. Copies host-owned scanout bytes;
 * no guest RAM, device completion or GPU interpretation here. Keyboard delivery
 * is opt-in through a scan-code callback; focus loss releases tracked keys. */
struct win_display *win_display_new(bool visible);
bool win_display_frame(struct win_display *,const void *,size_t,uint32_t,uint32_t,uint32_t);
/* Original Eve cursor: 64x64 BGRA bytes (resource format 1 or 2), premultiplied
 * alpha. Copies pixels, clips signed 32-bit position minus hotspot against
 * scanout before scaling. NULL/zero size hides. Other formats fail explicitly.
 * Host-owned input, same creating-thread ownership as frame(). */
bool win_display_cursor(struct win_display *,const void *,size_t,uint32_t,
                        uint32_t,uint32_t,uint32_t,uint32_t);
void win_display_clear(struct win_display *);
void win_display_keyboard(struct win_display *,bool (*)(void *,unsigned,bool,bool),void *);
/* Client-coordinate deltas, positive Y down, buttons L/R/M in bits 0/1/2.
 * First position anchors without motion; focus loss releases buttons. */
void win_display_pointer(struct win_display *,bool (*)(void *,int,int,uint8_t),void *);
bool win_display_pump(struct win_display *); /* false after close or paint failure */
void win_display_destroy(struct win_display *);
#endif

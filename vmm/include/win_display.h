#ifndef CROS_WIN_DISPLAY_H
#define CROS_WIN_DISPLAY_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
struct win_display;
/* Single creating thread owns all operations. Copies host-owned scanout bytes;
 * no guest RAM, device completion, input injection or GPU interpretation here. */
struct win_display *win_display_new(bool visible);
bool win_display_frame(struct win_display *,const void *,size_t,uint32_t,uint32_t,uint32_t);
void win_display_clear(struct win_display *);
bool win_display_pump(struct win_display *); /* false after close or paint failure */
void win_display_destroy(struct win_display *);
#endif

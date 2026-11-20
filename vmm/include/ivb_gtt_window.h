#ifndef CROS_IVB_GTT_WINDOW_H
#define CROS_IVB_GTT_WINDOW_H
#include "ivb_gtt.h"
struct ivb_gtt_window;
/* Private GSM contents, NOT a guest RAM alias. Owner validates GGC/BGSM,
 * reservations, PCI decode and power state before use. 1 or 2 MiB only.
 * Allocation records unknown contents, not a hardware zero/reset value.
 * All calls must be serialized with other GPU/CPU activity. */
struct ivb_gtt_window *ivb_gtt_window_create(size_t gsm_bytes);
void ivb_gtt_window_destroy(struct ivb_gtt_window *);
/* BAR0-relative aligned dword access in [2 MiB, 4 MiB). Unknown reads,
 * unbacked entries and all other accesses fail without output changes.
 * Writes complete synchronously. No translation cache is maintained here.
 * This does not implement GFX_FLSH_CNTL_GEN6 or command/engine ordering. */
bool ivb_gtt_window_access(struct ivb_gtt_window *,uint64_t offset,
                          unsigned width,bool write,uint32_t *value);
/* Known entries only; same bounds and authorization as ivb_gtt_transfer.
 * Owner must separately establish valid flush/engine ordering. */
bool ivb_gtt_window_transfer(struct ivb_gtt_window *,struct guest_memory *,
                           uint64_t graphics,void *,size_t,bool,
                           ivb_gtt_allow,void *);
#endif

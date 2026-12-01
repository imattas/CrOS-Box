#ifndef CROS_KBL_DPLL_ROUTE_H
#define CROS_KBL_DPLL_ROUTE_H
#include <stdbool.h>
#include <stdint.h>
struct kbl_dpll_route { uint32_t ctrl2; };
enum kbl_route_reset { KBL_ROUTE_GLOBAL, KBL_ROUTE_DEVICE2_FLR };
/* Serialized owner calls only. Reset affects this register, not PLL readiness.
 * Global reset restores documented zero; device-2 FLR retains the register. */
bool kbl_dpll_route_reset(struct kbl_dpll_route *, enum kbl_route_reset);
/* BAR0-relative dword only. Changes require owner-confirmed quiescence.
 * Automatic selection writes are outside the supported subset. Readback is
 * the programming register, never evidence of a locked/running pixel clock. */
bool kbl_dpll_route_access(struct kbl_dpll_route *, bool quiescent,
                          uint64_t offset, unsigned size, bool write, uint32_t *);
/* Manual routing snapshot for ports A..E (0..4). False for automatic selection,
 * invalid state/arguments. Output: PLL index 0..3 and gate state, NOT readiness. */
bool kbl_dpll_route_port(const struct kbl_dpll_route *, unsigned port,
                        unsigned *pll, bool *clock_off);
#endif

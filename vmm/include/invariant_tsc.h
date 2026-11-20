#ifndef CROS_BOX_INVARIANT_TSC_H
#define CROS_BOX_INVARIANT_TSC_H
#include <stdbool.h>
#include <stdint.h>

/* Elapsed virtual nanoseconds, independent of instruction or read counts.
 * Ivy Bridge's nominal frequency is ratio * 100 MHz (Intel SDM 3B 21.7.3.1).
 * This read-only counter is not a complete MSR/CPUID or power-state model.
 * Caller supplies a monotonic time domain shared with future device timers.
 * RESET establishes zero; do not call reset for INIT or suspend/resume.
 * No INIT, pause, migration or writable-TSC interface is implemented here. */
struct invariant_tsc {
    uint64_t epoch_ns, last_ns;
    uint8_t ratio;
};
static inline bool invariant_tsc_reset(struct invariant_tsc *t, uint8_t ratio,
                                       uint64_t now_ns) {
    if (!ratio) return false;
    *t = (struct invariant_tsc){.epoch_ns=now_ns,.last_ns=now_ns,.ratio=ratio};
    return true;
}
static inline bool invariant_tsc_read(struct invariant_tsc *t, uint64_t now_ns,
                                      uint64_t *value) {
    if (!t->ratio || now_ns < t->last_ns || now_ns < t->epoch_ns) return false;
    uint64_t elapsed = now_ns - t->epoch_ns;
    /* Divide before multiplying: low 64 bits are intentional TSC wrap.
     * Absolute epoch preserves fractions regardless of read frequency. */
    *value = (elapsed / 10) * t->ratio + ((elapsed % 10) * t->ratio) / 10;
    t->last_ns = now_ns;
    return true;
}
#endif

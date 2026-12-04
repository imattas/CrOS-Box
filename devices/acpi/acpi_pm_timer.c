#include "acpi_pm_timer.h"

#define NS_PER_SECOND UINT64_C(1000000000)

bool acpi_pm_timer_access(uint16_t base, uint16_t port, unsigned width,
                          bool write, uint64_t now_ns, uint32_t *value) {
    if (!value || write || width != 4 || port != base) return false;

    /* Reduce the whole-second term before multiplying so the calculation is
     * defined for every uint64_t monotonic timestamp, including long uptimes. */
    uint64_t seconds = now_ns / NS_PER_SECOND;
    uint64_t fraction = now_ns % NS_PER_SECOND;
    uint64_t ticks = (seconds & ACPI_PM_TIMER_MASK) * ACPI_PM_TIMER_HZ +
        fraction * ACPI_PM_TIMER_HZ / NS_PER_SECOND;
    *value = (uint32_t)ticks & ACPI_PM_TIMER_MASK;
    return true;
}

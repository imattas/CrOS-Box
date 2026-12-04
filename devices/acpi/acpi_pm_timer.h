#ifndef CROS_BOX_ACPI_PM_TIMER_H
#define CROS_BOX_ACPI_PM_TIMER_H

#include <stdbool.h>
#include <stdint.h>

#define ACPI_PM_TIMER_HZ UINT32_C(3579545)
#define ACPI_PM_TIMER_BITS 24u
#define ACPI_PM_TIMER_MASK UINT32_C(0x00ffffff)

/* Access the ACPI 24-bit PM timer as the 32-bit I/O register described by
 * the FADT. It is read-only. `now_ns` must be monotonic with an arbitrary
 * origin. Unsupported accesses fail without changing `value`. */
bool acpi_pm_timer_access(uint16_t base, uint16_t port, unsigned width,
                          bool write, uint64_t now_ns, uint32_t *value);

#endif

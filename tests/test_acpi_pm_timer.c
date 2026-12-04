#include "../devices/acpi/acpi_pm_timer.h"
#include <assert.h>
#include <stdio.h>
#include <stdint.h>

int main(void) {
    uint32_t ticks = UINT32_C(0xdeadbeef);
    assert(acpi_pm_timer_access(0x408, 0x408, 4, false, UINT64_C(0), &ticks));
    assert(ticks == 0);
    assert(acpi_pm_timer_access(0x408, 0x408, 4, false, UINT64_C(1000000000), &ticks));
    assert(ticks == UINT32_C(3579545));
    assert(acpi_pm_timer_access(0x408, 0x408, 4, false, UINT64_C(2000000000), &ticks));
    assert(ticks == UINT32_C(7159090));

    const uint64_t wrap_ticks = UINT64_C(1) << 24;
    const uint64_t wrap_ns = (wrap_ticks * UINT64_C(1000000000) + 3579544) /
                             UINT64_C(3579545);
    assert(acpi_pm_timer_access(0x408, 0x408, 4, false, wrap_ns - 1, &ticks));
    assert(ticks == ACPI_PM_TIMER_MASK);
    assert(acpi_pm_timer_access(0x408, 0x408, 4, false, wrap_ns, &ticks));
    assert(ticks == 0);

    ticks = UINT32_C(0xdeadbeef);
    assert(!acpi_pm_timer_access(0x408, 0x409, 4, false, 0, &ticks));
    assert(ticks == UINT32_C(0xdeadbeef));
    assert(!acpi_pm_timer_access(0x408, 0x408, 1, false, 0, &ticks));
    assert(!acpi_pm_timer_access(0x408, 0x408, 2, false, 0, &ticks));
    assert(!acpi_pm_timer_access(0x408, 0x40c, 4, false, 0, &ticks));
    assert(!acpi_pm_timer_access(0x408, 0x408, 8, false, 0, &ticks));
    assert(!acpi_pm_timer_access(0x408, 0x408, 4, true, 0, &ticks));
    assert(!acpi_pm_timer_access(0x408, 0x408, 4, false, 0, NULL));
    assert(ticks == UINT32_C(0xdeadbeef));
    puts("ACPI PM timer: documented frequency, 24-bit wrap, and strict access contract passed");
    return 0;
}

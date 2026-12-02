#include "invariant_tsc.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    struct invariant_tsc t = {0}, before;
    uint64_t value = 99;
    assert(!invariant_tsc_reset(&t, 0, 100));
    assert(invariant_tsc_reset(&t, 18, 100));
    assert(invariant_tsc_read(&t, 100, &value) && value == 0);
    assert(invariant_tsc_read(&t, 101, &value) && value == 1);
    assert(invariant_tsc_read(&t, 102, &value) && value == 3);
    assert(invariant_tsc_read(&t, 105, &value) && value == 9);
    assert(invariant_tsc_read(&t, 110, &value) && value == 18);
    /* Repeated reads do not tick the counter; reads do not lose fractions. */
    assert(invariant_tsc_read(&t, 110, &value) && value == 18);
    assert(invariant_tsc_read(&t, 1000000100, &value) && value == 1800000000);
    before = t; value = 99;
    assert(!invariant_tsc_read(&t, 109, &value));
    assert(value == 99 && memcmp(&t, &before, sizeof t) == 0);
    assert(!invariant_tsc_reset(&t, 0, 200));
    assert(memcmp(&t, &before, sizeof t) == 0);
    /* Reset changes the epoch, not the chosen rate. */
    assert(invariant_tsc_reset(&t, 18, 200));
    assert(invariant_tsc_read(&t, 200, &value) && value == 0);
    assert(invariant_tsc_read(&t, 205, &value) && value == 9);
    /* Independent wide oracle checks modulo-64 arithmetic at long uptime. */
    for (unsigned ratio = 1; ratio <= 255; ratio++) {
        assert(invariant_tsc_reset(&t, (uint8_t)ratio, 0));
        const uint64_t times[] = {0, 1, 9, 10, 1000000001, UINT64_MAX};
        for (unsigned i = 0; i < sizeof times / sizeof times[0]; i++) {
            uint64_t want = (uint64_t)(((unsigned __int128)times[i] * ratio) / 10);
            assert(invariant_tsc_read(&t, times[i], &value) && value == want);
        }
    }
    puts("Invariant TSC elapsed-time, fractional, reset, rollback and wrap tests passed");
}

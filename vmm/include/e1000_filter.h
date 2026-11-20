#ifndef CROS_E1000_FILTER_H
#define CROS_E1000_FILTER_H
#include <stdbool.h>
#include <stdint.h>
/* Serialized 82540 receive filter storage. Unknown power-on contents never
 * read as fabricated zero. This is not RCTL, packet acceptance, DMA or wakeup. */
struct e1000_filter {
    uint32_t rar[16][2],mta[128],vfta[128];
    bool rar_known[16][2],mta_known[128],vfta_known[128];
};
void e1000_filter_power_on(struct e1000_filter *);
/* Powered PCI/global reset: retain table contents, clear only RAH.AV. */
void e1000_filter_reset(struct e1000_filter *);
bool e1000_filter_read(const struct e1000_filter *,uint32_t,unsigned,uint32_t *);
bool e1000_filter_write(struct e1000_filter *,uint32_t,unsigned,uint32_t);
/* False means missing state/invalid input, not an address mismatch. Output is
 * unchanged on false. A true match is only the exact-filter predicate. */
bool e1000_filter_exact(const struct e1000_filter *,const uint8_t dst[6],
                        const uint8_t src[6],bool *match);
#endif

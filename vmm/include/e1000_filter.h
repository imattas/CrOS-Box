#ifndef CROS_E1000_FILTER_H
#define CROS_E1000_FILTER_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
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
/* Raw table predicates, not full receive decisions. Caller supplies RCTL.MO
 * (0..3) and a parsed 12-bit VID, and handles multicast eligibility, VFE,
 * EtherType, CFI, broadcast/promiscuous policy and receive enable separately.
 * Unknown selected words or invalid inputs return false, preserving output. */
bool e1000_filter_multicast_lookup(const struct e1000_filter *,const uint8_t[6],
                                  unsigned mode,bool *match);
bool e1000_filter_vlan_lookup(const struct e1000_filter *,unsigned vid,bool *match);
/* Address-filter stage only. Header starts at destination MAC (no preamble),
 * length >= 14. Controls are decoded RCTL address fields, not full RCTL.
 * True returns a known decision; false leaves output unchanged. No receive
 * enable, VLAN/error/flow-control filtering, FIFO, DMA or IRQ is implied. */
struct e1000_address_control {
    bool unicast_promiscuous,multicast_promiscuous,broadcast_accept;
    unsigned multicast_mode;
};
bool e1000_filter_address(const struct e1000_filter *,
                          const struct e1000_address_control *,
                          const uint8_t *header,size_t length,bool *match);
#endif

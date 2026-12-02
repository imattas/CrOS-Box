#ifndef CROS_E1000_FCS_H
#define CROS_E1000_FCS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
struct e1000_fcs_result {
    bool crc_valid,passes_crc;
    uint8_t errors; /* CE only for a bad frame admitted by SBP. */
    size_t length; /* Retained byte count; usable only if passes_crc. */
};
/* CRC stage only: input starts at DA and ends with the four wire FCS bytes.
 * Owner establishes octet alignment and all other admission/lifecycle gates.
 * Run BEFORE VLAN stripping. SECRC changes length, never mutates input.
 * Supported host scope 64..1522 bytes, not a physical size-policy claim.
 * No inferred FCS for backends that omit it. No PHY-error/counter/reset model.
 * False preserves output; true with !passes_crc is a known CRC rejection.
 * Output must be disjoint from input. */
bool e1000_receive_fcs(const uint8_t *,size_t,bool strip,bool store_bad,
                        struct e1000_fcs_result *);
#endif

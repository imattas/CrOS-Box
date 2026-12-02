#ifndef CROS_E1000_IDENTITY_H
#define CROS_E1000_IDENTITY_H
#include "e1000_eecd.h"
struct e1000_ids {uint16_t vendor,device,subvendor,subsystem;};
struct e1000_identity {
    struct e1000_ids ids;
    uint8_t mac[6];
    uint8_t init3; /* Word 24h high byte, single-port/LAN A layout. */
    uint16_t init1,init2,compatibility;
    uint16_t management; /* Word 23h, single-port/LAN A. Raw initial MANC selectors. */
    unsigned words_read; /* Host diagnostic count, not a device register. */
};
enum e1000_identity_result {E1000_IDENTITY_OK,E1000_IDENTITY_INVALID,
    E1000_IDENTITY_UNAVAILABLE,E1000_IDENTITY_NO_SIGNATURE,E1000_IDENTITY_IO};
/* Read through hardware-owned Microwire pins, never direct backing access.
 * Failure preserves output. Missing signature leaves the caller's explicit
 * defaults untouched. Success provides identity and raw control words, NOT
 * full autoload/reset completion. Caller must implement remaining fields and
 * validate coherent PCI/BAR/PHY configuration before exposing a NIC.
 * Serialized and synchronous; no latency claim or automatic checksum repair. */
enum e1000_identity_result e1000_identity_scan(struct e1000_eecd *,
    const struct e1000_ids *defaults,struct e1000_identity *);
#endif

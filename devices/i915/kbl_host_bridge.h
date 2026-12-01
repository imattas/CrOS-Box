#ifndef CROS_KBL_HOST_BRIDGE_H
#define CROS_KBL_HOST_BRIDGE_H
#include <stdbool.h>
#include <stdint.h>

/* Minimal Eve/Kaby Lake host-bridge identity used by the original i915 probe.
 * Unknown configuration fields remain unsupported; this is not a chipset
 * model or a promise of MCHBAR/SA register behavior. */
struct kbl_host_bridge {
    uint16_t command;
    uint64_t mchbar;
};
void kbl_host_bridge_init(struct kbl_host_bridge *);
bool kbl_host_bridge_config_read(const struct kbl_host_bridge *,unsigned,unsigned,uint32_t *);
bool kbl_host_bridge_config_write(struct kbl_host_bridge *,unsigned,unsigned,uint32_t);
#endif

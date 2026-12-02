#ifndef CROS_BOX_PCH_SATA_PORTS_H
#define CROS_BOX_PCH_SATA_PORTS_H
#include <stdbool.h>
#include <stdint.h>
enum pch_sata_ports_result { PCH_SATA_PORTS_OK,PCH_SATA_PORTS_REJECTED,PCH_SATA_PORTS_UNSUPPORTED };
/* Internal fixed-configuration AHCI-mode PCS substate (Intel 326776-003,
 * 14.1.35). Not a PCI register dispatcher, PHY, AHCI engine or disk detector.
 * allowed describes enables permitted by the selected SKU and configuration,
 * not attached disks or AHCI PI. Configuration changes require a future model.
 * observed is the latest supplied device-presence observation; present is the
 * sticky PCS latch. Neither implies completed PHY negotiation or disk readiness.
 * Serialized use. Generations are host cancellation tokens, not HW registers. */
struct pch_sata_ports {
    uint64_t generation[6];
    uint8_t allowed,enabled,present,observed;
    bool initialized,retry_supported,retry_enabled;
};
/* Zero-initialize first; initialize once. No ports start enabled or detected. */
bool pch_sata_ports_init(struct pch_sata_ports *,uint8_t allowed);
/* Owner capability binding, not guest state. The owner must actually schedule
 * retries and enforce its reset/power lifecycle before permitting ORM writes. */
bool pch_sata_ports_bind_retry(struct pch_sata_ports *);
bool pch_sata_ports_read(const struct pch_sata_ports *,uint16_t *);
/* A full decoded PCS word. RO/reserved writes are ignored; unavailable enables
 * remain zero. ORM=1 requires explicit retry-owner binding.
 * Changed enables invalidate old tokens. The owner must cancel stale work and
 * check enabled(token) before every scheduled DMA/device action. This function
 * does not itself drain or cancel an AHCI command. Failure has no side effects. */
enum pch_sata_ports_result pch_sata_ports_write(struct pch_sata_ports *,uint16_t);
bool pch_sata_ports_enabled(const struct pch_sata_ports *,unsigned port,uint64_t generation);
/* Called only by actual device-presence detection, never by a register poll or
 * backend allocation. Detection sets PCS presence; removal does not clear its
 * latch. Disabled/stale events are rejected without changing either mask. */
bool pch_sata_ports_observe(struct pch_sata_ports *,unsigned port,uint64_t generation,bool present);
/* Power/reset-domain operation for the owner, NOT FLR, AHCI HR, SRST or a
 * reinitialization shortcut. PCS survives FLR. Resets state and advances all
 * cancellation tokens while preserving fixed SKU/configuration eligibility. */
bool pch_sata_ports_power_reset(struct pch_sata_ports *);
#endif

#ifndef CROS_BOX_SATA_PHY_H
#define CROS_BOX_SATA_PHY_H
#include "sata_handshake.h"
/* Single-rate virtual Gen1 initialization and idle link. Decoded characters,
 * not a serializer, 8b/10b disparity checker, PLL or electrical simulation.
 * Both virtual endpoints use the same nominal rate; no speed change is needed.
 * Constants are byte3..byte0, with control bit 0 identifying the K character
 * in byte0 (SATA 3.0 Table 63). D10.2 is four data characters. */
#define SATA_PHY_ALIGN UINT32_C(0x7b4a4abc)
#define SATA_PHY_SYNC UINT32_C(0xb5b5957c)
#define SATA_PHY_D10 UINT32_C(0x4a4a4a4a)
struct sata_phy_word { uint32_t word;uint8_t control;bool active; };
struct sata_phy {
    struct sata_handshake handshake;
    uint64_t time;
    unsigned host_wait_words,device_align_words,sync_count;
    bool host_locked,host_ready,device_ready,device_error,offline;
    uint8_t host_idle,device_idle;
    struct sata_phy_word host_tx,device_tx;
};
enum sata_phy_result { SATA_PHY_REJECTED,SATA_PHY_UNSUPPORTED,SATA_PHY_WAIT,
    SATA_PHY_PROGRESS,SATA_PHY_RESTARTED,SATA_PHY_READY };
/* Zero-initialize storage. Restart clears partial negotiation and advances
 * the handshake epoch; stale work cannot affect the new exchange. */
bool sata_phy_init(struct sata_phy *,uint64_t now);
/* Clock a known quiet failed OOB exchange through its handshake owner.
 * This is not retry enable, timeout policy, asynchronous reception, or ATA
 * reset. It preserves the generation and readiness; an explicit coordinated
 * restart is still required after a future retry owner decides to retry. */
bool sata_phy_idle(struct sata_phy *,uint64_t generation,uint64_t now);
bool sata_phy_restart(struct sata_phy *,uint64_t now);
/* SATA 3.0 4.1.84/14.1.3: disable host transmission and detection.
 * Invalidates scheduled events once on entry; repeat at the same time is
 * idempotent. No ATA reset, device state change or peer recovery is implied.
 * Offline stepping waits without advancing the paired exchange; device-only
 * recovery while disconnected is outside this initialization model. Exit via
 * an explicit restart/reset exchange, not by treating a register read as wake.
 * The HBA must separately own cancellation, reset release and PhyRdy events
 * before exposing this through SControl. This API does not implement DET=4. */
bool sata_phy_offline(struct sata_phy *,uint64_t generation,uint64_t now);
/* Hold/release a currently transmitting RESET exchange at its span boundary.
 * The owner must restart first to assert a new reset after negotiation began.
 * This does not reset the ATA device or implement PxSCTL register semantics. */
bool sata_phy_hold_reset(struct sata_phy *,uint64_t generation,bool asserted);
bool sata_phy_ready(const struct sata_phy *);
/* Pure AHCI-compatible observation: DET=1 after observed COMINIT, DET=3,
 * SPD=Gen1 and IPM=active only after both endpoints negotiate; offline DET=4.
 * No register
 * read advances time. Invalid state returns false without writing output. */
bool sata_phy_status(const struct sata_phy *,uint32_t *sstatus);
/* delivered bits: 0 host->device, 1 device->host. During OOB, advances one
 * timed envelope span. Thereafter each call exchanges one simultaneous decoded
 * Dword (80 one-third-ns ticks). Fault input drops a direction, never supplies
 * a fabricated received primitive. Output words describe the last word slot;
 * they are zero during OOB/restart. State transitions use pre-step peer output.
 * Calibration is bypassed and optional asynchronous signal recovery disabled.
 * For each ready endpoint only undisturbed reception is modeled: loss returns
 * UNSUPPORTED without time/state advance; the caller must stop, not ignore it.
 * No frames/CRC, recovery after link loss, power management, AHCI MMIO or ATA
 * reset publication is implemented. Readiness is internal digital evidence,
 * not a physical-Link identity or original ChromeOS driver result. */
enum sata_phy_result sata_phy_step(struct sata_phy *,uint64_t generation,unsigned delivered);
#endif

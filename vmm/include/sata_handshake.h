#ifndef CROS_BOX_SATA_HANDSHAKE_H
#define CROS_BOX_SATA_HANDSHAKE_H
#include "sata_oob.h"
/* Serialized digital reset exchange: host RESET, device INIT, host WAKE,
 * device WAKE. Not a complete PHY or power-on sequence. Both powered endpoints
 * are assumed present; 'delivered' controls whether each emitted span reaches
 * its peer. A missing span is electrical idle in this digital wire model.
 * This module does not publish ATA reset status or AHCI registers. */
enum sata_handshake_phase { SATA_HANDSHAKE_RESET,SATA_HANDSHAKE_INIT,
    SATA_HANDSHAKE_HOST_WAKE,SATA_HANDSHAKE_DEVICE_WAKE,SATA_HANDSHAKE_NEEDS_ALIGN };
enum sata_handshake_result { SATA_HANDSHAKE_REJECTED,SATA_HANDSHAKE_ADVANCED,
    SATA_HANDSHAKE_WAIT,SATA_HANDSHAKE_ALIGN_REQUIRED };
struct sata_handshake {
    uint64_t generation,time;
    enum sata_handshake_phase phase;
    unsigned span;
    bool initialized,qualified,reset_held;
    struct sata_oob_rx receiver;
};
/* Storage must be zero-initialized; restart invalidates earlier work. */
bool sata_handshake_init(struct sata_handshake *,uint64_t now);
/* Advance a known electrically idle interval after an unqualified finite
 * OOB train. Scheduler operation, never a register-read side effect. Does not
 * emit a peer response, choose a retry deadline, or advance the exchange phase.
 * Active/held transmission, completed negotiation, stale epochs and backwards
 * time are rejected atomically. Absolute time uses the same one-third-ns ticks. */
bool sata_handshake_idle(struct sata_handshake *,uint64_t generation,uint64_t now);
bool sata_handshake_restart(struct sata_handshake *,uint64_t now);
/* Serialized reset-level control at a span boundary, only while RESET is
 * still transmitting. Assert before stepping a new/restarted exchange to hold
 * COMRESET. Release finishes the current six-burst group and final quiet.
 * No time advances, receiver state resets or new generation is implied.
 * Reassertion after transmission requires restart, not reuse of a finished train. */
bool sata_handshake_hold_reset(struct sata_handshake *,uint64_t generation,bool asserted);
/* One timed transmitter span per call. This advances modeled time, unlike a
 * register read or observation. Only actual receiver qualification followed
 * by negation allows the next peer transmission. Failure to qualify waits;
 * no automatic retry policy or invented response. Caller must serialize and
 * service this digital clock; the code does not wait on wall-clock time.
 * On NEEDS_ALIGN, no time advances: the next PHY owner must immediately begin
 * data signaling within the post-COMWAKE timing window. No ready state exists.
 * There is no asynchronous COMINIT, calibration, speed negotiation,
 * power management, symbol encoding or electrical model in this owner yet. */
enum sata_handshake_result sata_handshake_step(struct sata_handshake *,uint64_t generation,bool delivered);
#endif

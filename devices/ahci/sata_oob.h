#ifndef CROS_BOX_SATA_OOB_H
#define CROS_BOX_SATA_OOB_H
#include <stdbool.h>
#include <stdint.h>
/* Digital activity envelope only, not voltage, squelch, jitter or 8b/10b.
 * One tick is 1/3 ns; one nominal Gen1 UI is two ticks. COMRESET and COMINIT
 * share the same envelope; endpoint direction determines their meaning.
 * No function declares PHY readiness or ATA reset/diagnostic completion. */
enum sata_oob_kind { SATA_OOB_RESET_INIT, SATA_OOB_WAKE };
struct sata_oob_span { bool active;uint64_t ticks; };
/* Finite train, at least six bursts and a multiple of six. Each burst models
 * four Gen1 ALIGN primitives. Final quiet interval guarantees negation at the
 * specified maximum detector threshold. A held-reset owner needs its own
 * continuous signaling lifecycle; do not concatenate these finite trains
 * while claiming uninterrupted COMRESET. False means no valid segment. */
bool sata_oob_tx_span(enum sata_oob_kind,uint32_t bursts,uint64_t index,struct sata_oob_span *);
struct sata_oob_rx {
    enum sata_oob_kind kind;
    uint64_t generation,last_time,edge_time;
    unsigned bursts;
    bool initialized,active,detected,sampled;
};
/* Zero-initialize receiver storage before init. Reuse an initialized instance
 * through reset, which preserves kind and invalidates the previous epoch. */
bool sata_oob_rx_init(struct sata_oob_rx *,enum sata_oob_kind,uint64_t now);
bool sata_oob_rx_reset(struct sata_oob_rx *,uint64_t now);
/* Monotonic absolute time. Every activity transition must be delivered; idle
 * samples permit dequalification without a new edge. Missing samples cannot
 * manufacture bursts. Stale epochs, backward time and zero-time edges reject
 * without mutation. Burst duration checking is optional in SATA 3.0 7.5.1 and
 * is deliberately absent here; only inter-burst spacing qualifies reception.
 * Independent detector instances may both qualify at the shared boundary;
 * this API does not invent a priority between detector outputs. */
bool sata_oob_rx_sample(struct sata_oob_rx *,uint64_t generation,uint64_t now,bool active);
#endif

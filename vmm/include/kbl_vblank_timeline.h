#ifndef CROS_KBL_VBLANK_TIMELINE_H
#define CROS_KBL_VBLANK_TIMELINE_H
#include "kbl_plane_latch.h"
struct kbl_progressive_timings { uint32_t htotal,hblank,hsync,vtotal,vblank,vsync; };
struct kbl_vblank_timeline {
    struct kbl_plane_latch *plane;
    uint64_t frame_ticks,vblank_tick,phase,events;
};
/* Configured progressive DP/eDP timing only. Owner establishes actual enabled
 * transcoder, stable pixel clock, power/routing, and no PSR/SRD/VDIP GMP,
 * VRR, scaler or stereo operation.
 * phase is an explicit position relative to first active pixel, NOT a reset
 * phase or PIPE_SCANLINE value. Borrows an enabled-pipe plane 1/A component.
 * No timing MMIO, PLL, enable acknowledgement or physical frame counter.
 * After a clock discontinuity the owner must re-establish phase; this is not
 * an implementation of disable/resume or live mode-switch retention. */
bool kbl_vblank_timeline_init(struct kbl_vblank_timeline *,struct kbl_plane_latch *,
                              const struct kbl_progressive_timings *,uint64_t phase);
/* Feed actual elapsed pixel-clock ticks. At most one frame per call; larger
 * advances fail unchanged rather than drop intermediate events. Owner must
 * serialize guest writes between calls. events is host bookkeeping only. */
bool kbl_vblank_timeline_advance(struct kbl_vblank_timeline *,uint64_t ticks);
#endif

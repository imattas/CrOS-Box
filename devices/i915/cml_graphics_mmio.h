#ifndef CROS_CML_GRAPHICS_MMIO_H
#define CROS_CML_GRAPHICS_MMIO_H
#include "cml_gtt_bus.h"
#include "gen9_fences.h"
#include "gen9_forcewake.h"
struct cml_graphics_mmio {
    struct cml_gtt_bus gtt;
    struct gen9_fences fences;
    struct gen9_forcewake wake;
    /* Number of accepted GFX_FLSH_CNTL_GEN6 invalidation requests.  The
     * pinned i915 path writes one and does not poll a completion register;
     * this is a request record, not a fabricated hardware acknowledgement. */
    uint32_t flush_requests;
    uint32_t fpga_dbg;
    uint32_t dfsm;
    bool dfsm_inferred;
    uint32_t rawclk;
    uint32_t hwstam;
    uint32_t gt_mode;
    uint32_t gt_mode_gen7;
    uint32_t gt_imr;
    uint32_t gt_iir;
    uint32_t gt_ier;
};
/* Construct a host-owned configured platform, not a physical GPU reset.
 * Borrows the window without resetting its PTEs. Owner serializes operations,
 * establishes GSM reservation and excludes unsupported TXT/cache behavior. */
bool cml_graphics_mmio_init(struct cml_graphics_mmio *,struct gen9_gtt_window *,uint16_t);
bool cml_graphics_mmio_config(struct cml_graphics_mmio *,unsigned,unsigned,bool,uint32_t *);
/* Latch an owner-observed Gen6+ GT source in GTIIR. This is a state-machine
 * input only: it does not inject a host interrupt or claim physical reset
 * values. The inferred CML profile must be enabled. */
bool cml_graphics_mmio_gt_raise(struct cml_graphics_mmio *,uint32_t source);
/* Unified BAR0 routing, not a complete PCI function. PCI memory enable and
 * platform readiness are owner inputs, independent of forcewake readiness.
 * Fence writes additionally require quiescence; wake readiness is reported
 * through gen9_forcewake_ready(&device->wake,...). The documented Gen9
 * GGTT-flush request at offset 0x101008 accepts only DWORD value 1 and is
 * recorded in flush_requests; reads and other values fail. Unknown MMIO fails. */
bool cml_graphics_mmio_access(struct cml_graphics_mmio *,bool enabled,bool platform_ready,
                              bool quiescent,uint64_t,unsigned,bool,uint64_t *);
#endif

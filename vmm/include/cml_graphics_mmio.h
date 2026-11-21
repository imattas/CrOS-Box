#ifndef CROS_CML_GRAPHICS_MMIO_H
#define CROS_CML_GRAPHICS_MMIO_H
#include "cml_gtt_bus.h"
#include "gen9_fences.h"
#include "gen9_forcewake.h"
struct cml_graphics_mmio {
    struct cml_gtt_bus gtt;
    struct gen9_fences fences;
    struct gen9_forcewake wake;
};
/* Construct a host-owned configured platform, not a physical GPU reset.
 * Borrows the window without resetting its PTEs. Owner serializes operations,
 * establishes GSM reservation and excludes unsupported TXT/cache behavior. */
bool cml_graphics_mmio_init(struct cml_graphics_mmio *,struct gen9_gtt_window *,uint16_t);
bool cml_graphics_mmio_config(struct cml_graphics_mmio *,unsigned,unsigned,bool,uint32_t *);
/* Unified BAR0 routing, not a complete PCI function. PCI memory enable and
 * platform readiness are owner inputs, independent of forcewake readiness.
 * Fence writes additionally require quiescence; wake readiness is reported
 * through gen9_forcewake_ready(&device->wake,...). Unknown MMIO fails. */
bool cml_graphics_mmio_access(struct cml_graphics_mmio *,bool enabled,bool platform_ready,
                              bool quiescent,uint64_t,unsigned,bool,uint64_t *);
#endif

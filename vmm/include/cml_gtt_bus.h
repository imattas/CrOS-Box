#ifndef CROS_CML_GTT_BUS_H
#define CROS_CML_GTT_BUS_H
#include "gen9_gtt_window.h"
#include "pci_memory_bar.h"
struct cml_gtt_bus { struct pci_memory_bar bar; struct gen9_gtt_window *window; };
/* Internal adapter, not a complete PCI function. Borrowed window must outlive
 * the bus. Init sets documented BAR reset value 4, without resetting GSM.
 * Owner supplies PCI memory-enable and platform-readiness gates, validates
 * resource conflicts/GSM reservation, and serializes all accesses. */
bool cml_gtt_bus_init(struct cml_gtt_bus *,struct gen9_gtt_window *);
/* PCI offsets 0x10..0x17 only, aligned byte/word/dword accesses. */
bool cml_gtt_bus_config(struct cml_gtt_bus *,unsigned,unsigned,bool,uint32_t *);
/* Only known, aligned GGTT qwords are supported. Upper RW BAR bits are
 * retained for config readback, but address decode above bit 38 is rejected.
 * Unrelated MMIO (including flush), reserved gap and unbacked table fail. */
bool cml_gtt_bus_memory(struct cml_gtt_bus *,bool memory_enable,bool platform_ready,
                        uint64_t,unsigned,bool,uint64_t *);
#endif

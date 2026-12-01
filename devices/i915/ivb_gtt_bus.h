#ifndef CROS_IVB_GTT_BUS_H
#define CROS_IVB_GTT_BUS_H
#include "ivb_gtt_window.h"
#include "pci_memory_bar.h"
/* Partial Intel PCI function: PCICMD2 and GTTMMADR only, not identity,
 * capabilities, GMADR, interrupts, or a complete function/reset model.
 * Owner supplies private GSM and serializes access. */
struct ivb_gtt_bus {
    struct pci_memory_bar bar;
    uint16_t command;
    struct ivb_gtt_window *window;
};
/* Apply documented FLR/uncore values to these configuration registers only.
 * Does not reset/clear GSM or claim full-device FLR completion. */
bool ivb_gtt_bus_reset_config(struct ivb_gtt_bus *,struct ivb_gtt_window *);
bool ivb_gtt_bus_config(struct ivb_gtt_bus *,unsigned offset,unsigned width,
                        bool write,uint32_t *value);
/* platform_ready means owner has established power, DEVEN, GSM geometry,
 * address routing and protection. Command.MAE is checked here additionally.
 * Unsupported lower MMIO, bad addresses/widths and unknown PTEs fail.
 * Reserved address bits 63:39 retain RW readback but prohibit decoding. */
bool ivb_gtt_bus_memory(struct ivb_gtt_bus *,bool platform_ready,uint64_t address,
                        unsigned width,bool write,uint32_t *value);
#endif

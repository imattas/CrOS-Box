#ifndef CROS_BOX_KBL_GPU_PCI_H
#define CROS_BOX_KBL_GPU_PCI_H
#include "gen9_gtt_window.h"
#include "gen8_ppgtt.h"
#include "pci_memory_bar.h"
#include "kbl_display_domain.h"
#include "gen9_fences.h"
#include "gen9_forcewake.h"
#include "kbl_dpll_route.h"
#include "eve_opregion.h"
#include <stdbool.h>
#include <stdint.h>

/* Evidence-backed Eve Kaby Lake function: 8086:591e, PCI revision 2.
 * This is intentionally only a PCI/GGTT slice, not a complete i915 GPU. */
struct kbl_gpu_pci {
    struct gen9_gtt_window *window;
    struct pci_memory_bar bar;
    struct pci_memory_bar gmadr;
    uint16_t command;
    uint32_t asls;
    uint32_t flush_requests;
    /* i915_pvinfo.h display-owner handshake.  The host GVT handler maps any
     * nonzero DWORD to ready=1 and zero to ready=0. */
    uint32_t display_ready;
    uint64_t pdp[4];
    uint32_t execlist_context_descriptor_lo;
    uint32_t execlist_context_descriptor_hi;
    struct guest_memory *guest_memory;
    struct kbl_display_domain *display;
    struct gen9_fences fences;
    struct gen9_forcewake forcewake;
    struct kbl_dpll_route dpll;
    bool pvinfo_enabled;
    uint32_t fpga_dbg;
    /* Sparse backing for the documented 256 MiB mappable GMADR aperture. */
    uint8_t **gmadr_pages;
    bool ppgtt_active;
    bool execlist_context_active;
    uint32_t last_g2v_notify;
    uint32_t g2v_notifications;
    /* Intel's published GVT pvinfo page at BAR0+0x78000.  This is a
     * virtualization contract, not a fabricated physical-GPU register. */
    uint8_t pvinfo[0x1000];
};
bool kbl_gpu_pci_init(struct kbl_gpu_pci *,struct gen9_gtt_window *);
void kbl_gpu_pci_set_pvinfo(struct kbl_gpu_pci *,bool);
void kbl_gpu_pci_destroy(struct kbl_gpu_pci *);
bool kbl_gpu_pci_bind_guest_memory(struct kbl_gpu_pci *,struct guest_memory *);
bool kbl_gpu_pci_map_opregion(struct kbl_gpu_pci *,const struct eve_opregion *,uint64_t);
bool kbl_gpu_pci_ppgtt_translate(const struct kbl_gpu_pci *,uint64_t,uint64_t *);
bool kbl_gpu_pci_gmadr_access(struct kbl_gpu_pci *,bool platform_ready,uint64_t,
    unsigned,bool,uint64_t *);
uint32_t kbl_gpu_pci_config_read(const struct kbl_gpu_pci *,unsigned,unsigned);
bool kbl_gpu_pci_config_write(struct kbl_gpu_pci *,unsigned,unsigned,uint32_t);
/* BAR-relative GGTT and documented flush only. Unknown i915 MMIO rejects. */
bool kbl_gpu_pci_mmio(struct kbl_gpu_pci *,bool platform_ready,uint64_t,unsigned,bool,uint64_t *);
#endif

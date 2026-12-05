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
typedef void (*kbl_vblank_irq)(void *,bool);
typedef void (*kbl_gt_irq)(void *,bool);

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
    uint32_t eve_fuse2;
    uint32_t eve_eu_disable[3];
    uint32_t eve_dfsm;
    bool eve_topology_inferred;
    /* HWSTAM (i915 HW status-page interrupt mask), reset/default all masked. */
    uint32_t hwstam;
    uint32_t hwstam_bsd;
    uint32_t hwstam_blitter;
    uint32_t hwstam_vebox;
    uint32_t ring_fault[8];
    uint32_t pgtbl_er;
    uint32_t ipeir;
    uint32_t eir;
    uint32_t emr;
    uint32_t esr;
    uint32_t ring_dma_fadd[8];
    uint32_t ring_tail[8];
    uint32_t ring_head[8];
    uint32_t ring_start[8];
    uint32_t ring_ctl[8];
    uint32_t ring_mode[8];
    uint32_t ring_imr[8];
    uint32_t irq_ier;
    uint32_t irq_iir;
    uint32_t irq_isr;
    uint32_t gt_imr;
    uint32_t gt_iir;
    uint32_t gt_ier;
    kbl_gt_irq gt_irq;
    void *gt_irq_context;
    bool gt_irq_level;
    uint32_t pm_isr;
    uint32_t pm_imr;
    uint32_t pm_iir;
    uint32_t pm_ier;
    uint32_t de_isr;
    uint32_t de_imr;
    uint32_t de_iir;
    uint32_t de_ier;
    kbl_vblank_irq vblank_irq;
    void *vblank_irq_context;
    bool vblank_irq_level;
    uint32_t pipe_a_stat;
    uint32_t pipe_a_enable;
    uint32_t gt_mode;
    uint32_t gt_mode_gen7;
    uint32_t gfx_mode;
    uint32_t gfx_mode_gen7;
    uint32_t cache_mode_0_gen7;
    uint32_t cache_mode_1;
    uint32_t cache_mode_0;
    uint32_t chicken3;
    uint32_t common_slice_chicken1;
    uint32_t common_slice_chicken2;
    uint32_t ff_slice_cs_chicken2;
    uint32_t chicken_20dc;
    uint32_t chicken_2470;
    uint32_t gam_ecochk;
    uint32_t gen8_cs_chicken1;
    uint32_t gen9_csfe_chicken1;
    uint32_t gen8_hdc_chicken1;
    uint32_t gen9_wm_chicken3;
    uint32_t hdc_chicken0;
    uint32_t sq_chicken_mbcunit;
    uint32_t gen8_row_chicken;
    uint32_t gen7_row_chicken2;
    uint32_t gen8_ucgctl6;
    uint32_t ring_reset_ctl_blitter;
    uint32_t ring_reset_ctl_bsd;
    uint32_t ring_reset_ctl_vebox;
    uint32_t ctc_mode;
    uint32_t edram_cap;
    uint32_t private_pat_lo;
    uint32_t private_pat_hi;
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
/* Opt-in topology inferred from public Eve GT2 observations; not a raw dump. */
void kbl_gpu_pci_set_eve_topology(struct kbl_gpu_pci *,bool);
/* Optional owner notification for a real configured pipe-A vblank event. */
bool kbl_gpu_pci_set_vblank_irq(struct kbl_gpu_pci *,kbl_vblank_irq,void *);
bool kbl_gpu_pci_set_gt_irq(struct kbl_gpu_pci *,kbl_gt_irq,void *);
/* Latch an owner-observed GT source; no GPU work or host interrupt is implied. */
bool kbl_gpu_pci_gt_raise(struct kbl_gpu_pci *,uint32_t source);
void kbl_gpu_pci_destroy(struct kbl_gpu_pci *);
bool kbl_gpu_pci_bind_guest_memory(struct kbl_gpu_pci *,struct guest_memory *);
/* Validate the WHP-visible upper-half GGTT mapping contract.  This is a
 * pure boundary check: it does not install or widen any guest mapping. */
bool kbl_gpu_pci_validate_ggtt_mapping(uint64_t bar_base,uint64_t bar_size,
    uint64_t ggtt_size,uint64_t mapped_base,uint64_t mapped_size,
    bool read,bool write);
bool kbl_gpu_pci_map_opregion(struct kbl_gpu_pci *,const struct eve_opregion *,uint64_t);
bool kbl_gpu_pci_ppgtt_translate(const struct kbl_gpu_pci *,uint64_t,uint64_t *);
/* Advance the owner-supplied display clock and publish a real modeled vblank
 * source into DEISR/DEIIR. No event is generated unless timing is configured. */
bool kbl_gpu_pci_display_advance(struct kbl_gpu_pci *,uint64_t ticks);
bool kbl_gpu_pci_display_frame_info(const struct kbl_gpu_pci *,
    uint32_t *width,uint32_t *height,uint32_t *control);
bool kbl_gpu_pci_display_fetch_line(struct kbl_gpu_pci *,unsigned row,
    void *out,size_t capacity,gen9_gtt_allow,void *context);
bool kbl_gpu_pci_gmadr_access(struct kbl_gpu_pci *,bool platform_ready,uint64_t,
    unsigned,bool,uint64_t *);
bool kbl_gpu_pci_config_read(const struct kbl_gpu_pci *,unsigned,unsigned,uint32_t *);
bool kbl_gpu_pci_config_write(struct kbl_gpu_pci *,unsigned,unsigned,uint32_t);
/* BAR-relative GGTT and documented flush only. Unknown i915 MMIO rejects. */
bool kbl_gpu_pci_mmio(struct kbl_gpu_pci *,bool platform_ready,uint64_t,unsigned,bool,uint64_t *);
#endif

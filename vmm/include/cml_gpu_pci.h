#ifndef CROS_CML_GPU_PCI_H
#define CROS_CML_GPU_PCI_H
#include "cml_graphics_mmio.h"
#include "cml_gmadr.h"
#include "cml_igd_memory.h"

struct cml_gpu_pci {
    struct cml_graphics_mmio graphics;
    struct cml_gmadr gmadr;
    struct cml_igd_memory stolen;
    struct gen9_fences fences;
    struct gen9_gtt_window *window;
    struct guest_memory *guest_memory;
    uint16_t command;
    uint32_t asls;
    bool pvinfo_enabled;
    uint8_t pvinfo[0x1000];
    uint32_t display_ready;
    uint32_t last_g2v_notify;
    uint32_t g2v_notifications;
};
struct cml_host_bridge { uint16_t command; uint64_t mchbar; };
void cml_host_bridge_init(struct cml_host_bridge *b);
bool cml_host_bridge_config_read(const struct cml_host_bridge *b,unsigned o,unsigned n,uint32_t *out);
bool cml_host_bridge_config_write(struct cml_host_bridge *b,unsigned o,unsigned n,uint32_t v);
bool cml_host_bridge_bdf_match(uint32_t a);

/* Evidence-backed CML-U GT2 identity (8086:9b41, revision 2).  This is a
 * component model: callers still own platform readiness, RAM reservations,
 * serialization and DMA policy. */
bool cml_gpu_pci_init(struct cml_gpu_pci *,struct gen9_gtt_window *,uint64_t);
/* Firmware-style resource assignment for the documented virtual ranges. */
bool cml_gpu_pci_preassign_bars(struct cml_gpu_pci *);
/* Intel GVT PVINFO is a software-virtualization contract, not CML hardware. */
void cml_gpu_pci_set_pvinfo(struct cml_gpu_pci *,bool enabled);
void cml_gpu_pci_set_inferred(struct cml_gpu_pci *,bool enabled);
bool cml_gpu_pci_bdf_match(uint32_t config_address);
bool cml_pch_bdf_match(uint32_t config_address);
uint32_t cml_pch_config_read(unsigned offset,unsigned width);
bool cml_pch_config_write(unsigned offset,unsigned width,uint32_t value);
void cml_gpu_pci_destroy(struct cml_gpu_pci *);
bool cml_gpu_pci_bind_guest_memory(struct cml_gpu_pci *,struct guest_memory *);
uint32_t cml_gpu_pci_config_read(const struct cml_gpu_pci *,unsigned,unsigned);
bool cml_gpu_pci_config_write(struct cml_gpu_pci *,unsigned,unsigned,uint32_t);
bool cml_gpu_pci_mmio(struct cml_gpu_pci *,bool platform_ready,bool quiescent,
                     uint64_t,unsigned,bool,uint64_t *);
bool cml_gpu_pci_gmadr(struct cml_gpu_pci *,bool platform_ready,
                       uint64_t,unsigned,bool,void *,gen9_gtt_allow,void *);
bool cml_gpu_pci_host_memory_read(const struct cml_gpu_pci *,unsigned,unsigned,uint32_t *);

#endif

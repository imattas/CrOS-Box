#ifndef CROS_CML_GMADR_H
#define CROS_CML_GMADR_H
#include "gen9_gtt_window.h"
#include "pci_memory_bar.h"
struct cml_gmadr {
    struct pci_memory_bar bar;
    struct gen9_gtt_window *window;
    uint8_t msac;
};
/* Configured MSAC snapshot: six canonical sizes, scratch bits preserved.
 * No live MSAC writes/TXT locking or hardware reset. Borrowed GGTT survives init. */
bool cml_gmadr_init(struct cml_gmadr *,struct gen9_gtt_window *,uint8_t msac);
/* GMADR 0x18..1f, aligned byte/word/dword; MSAC 0x62 byte read only. */
bool cml_gmadr_config(struct cml_gmadr *,unsigned,unsigned,bool,uint32_t *);
/* Serialized linear CPU aperture access. Owner proves entire request untiled,
 * platform ready, RAM/routing nonconflicting and cache/TLB ordering satisfied.
 * Mandatory side-effect-free policy approves each translated physical span.
 * No implicit enable, fence defaults, peer DMA, or GPU completion. */
bool cml_gmadr_transfer(struct cml_gmadr *,bool enabled,bool ready,bool untiled,
                       struct guest_memory *,uint64_t,void *,size_t,bool,
                       gen9_gtt_allow,void *);
#endif

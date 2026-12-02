#include "amd_stoney_ih.h"
#include <string.h>

/* oss_3_0_d.h offsets are BAR dwords; MMIO callers provide byte offsets. */
#define IH_VMID0 (0x0e00U * 4U)
#define IH_RB_CNTL (0x0e30U * 4U)
#define IH_RB_BASE (0x0e31U * 4U)
#define IH_RB_RPTR (0x0e32U * 4U)
#define IH_RB_WPTR (0x0e33U * 4U)
#define IH_WPTR_HI (0x0e34U * 4U)
#define IH_WPTR_LO (0x0e35U * 4U)
#define IH_CNTL (0x0e36U * 4U)
#define RB_CNTL_MASK 0x8f2e01bfU
#define RB_RPTR_MASK 0x0003fffcU
#define RB_WPTR_MASK 0x000ffffdU
#define IH_CNTL_MASK 0x01fff71fU

bool amd_stoney_ih_init(struct amd_stoney_ih *ih)
{ if (!ih) return false; memset(ih,0,sizeof *ih); return true; }

bool amd_stoney_ih_read(const struct amd_stoney_ih *ih,uint32_t o,unsigned n,uint32_t *v)
{
    if (!ih || !v || n!=4 || (o&3)) return false;
    if (o>=IH_VMID0 && o<IH_VMID0+16*4) {*v=ih->vmid_lut[(o-IH_VMID0)/4];return true;}
    switch(o) {
    case IH_RB_CNTL:*v=ih->rb_control;return true; case IH_RB_BASE:*v=ih->rb_base;return true;
    case IH_RB_RPTR:*v=ih->rb_rptr;return true; case IH_RB_WPTR:*v=ih->rb_wptr;return true;
    case IH_WPTR_HI:*v=ih->wptr_addr_hi;return true; case IH_WPTR_LO:*v=ih->wptr_addr_lo;return true;
    case IH_CNTL:*v=ih->control;return true; default:return false;
    }
}

bool amd_stoney_ih_write(struct amd_stoney_ih *ih,uint32_t o,unsigned n,uint32_t v)
{
    if (!ih || n!=4 || (o&3)) return false;
    if (o>=IH_VMID0 && o<IH_VMID0+16*4) { if(v>0xffffU)return false; ih->vmid_lut[(o-IH_VMID0)/4]=(uint16_t)v;return true; }
    switch(o) {
    case IH_RB_CNTL:
        if(v&~RB_CNTL_MASK)return false;
        ih->rb_control=v;
        if(v&0x80000000U) ih->rb_wptr&=~1U; /* WPTR_OVERFLOW_CLEAR is W1C. */
        return true;
    case IH_RB_BASE:ih->rb_base=v;return true;
    case IH_RB_RPTR:if(v&~RB_RPTR_MASK)return false;ih->rb_rptr=v;return true;
    case IH_RB_WPTR:if(v&~RB_WPTR_MASK)return false;ih->rb_wptr=v;return true;
    case IH_WPTR_HI:if(v&~0xffU)return false;ih->wptr_addr_hi=v;return true;
    case IH_WPTR_LO:if(v&3U)return false;ih->wptr_addr_lo=v;return true;
    case IH_CNTL:if(v&~IH_CNTL_MASK)return false;ih->control=v;return true;
    default:return false;
    }
}

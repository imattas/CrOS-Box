#include "amd_gpu_apertures.h"
#include <string.h>

static bool layout_valid(const struct pci_memory_bar bars[3]) {
    for(unsigned i=0;i<3;i++) {
        struct pci_memory_bar checked;
        if(!pci_memory_bar_init(&checked,bars[i].size,bars[i].base,
                                bars[i].wide,bars[i].prefetch))return false;
        for(unsigned j=0;j<i;j++) {
            uint64_t a=bars[i].base,b=bars[j].base;
            if(a>=b ? a-b<bars[j].size : b-a<bars[i].size)return false;
        }
    }
    return !bars[2].wide && bars[2].size<=UINT32_MAX;
}
bool amd_gpu_apertures_init(struct amd_gpu_apertures *d,void *memory,size_t bytes,
                            uint32_t strap,uint32_t fb_en,const struct pci_memory_bar bars[3]) {
    if(!d || !bars || !layout_valid(bars) || bars[0].size>bytes)return false;
    struct amd_gpu_apertures next={0};
    memcpy(next.bars,bars,sizeof next.bars);
    if(!amd_gpu_nbio_init(&next.nbio,memory,bytes,strap,fb_en) ||
       !amd_gpu_regs_init(&next.regs,(uint32_t)bars[2].size,&next.nbio,
                          amd_gpu_nbio_read,amd_gpu_nbio_write))return false;
    *d=next;d->regs.context=&d->nbio;return true;
}
static int locate(struct amd_gpu_apertures *d,bool enabled,uint64_t address,size_t size,
                   uint64_t *offset) {
    if(!d || !enabled || !layout_valid(d->bars))return -1;
    for(unsigned i=0;i<3;i++)
        if(pci_memory_bar_translate(&d->bars[i],enabled,address,size,offset))return (int)i;
    return -1;
}
bool amd_gpu_apertures_read(struct amd_gpu_apertures *d,bool enabled,uint64_t address,
                            void *out,size_t size) {
    if(!out)return false;
    uint64_t offset;int bar=locate(d,enabled,address,size,&offset);
    if(bar==0)return amd_gpu_nbio_fb_read(&d->nbio,offset,out,size);
    if(bar==2 && size==4) {
        uint32_t value;
        if(!amd_gpu_regs_read(&d->regs,(uint32_t)offset,4,&value))return false;
        memcpy(out,&value,4);return true;
    }
    return false; /* Doorbell reads remain unsupported. */
}
bool amd_gpu_apertures_write(struct amd_gpu_apertures *d,bool enabled,uint64_t address,
                             const void *in,size_t size) {
    if(!in)return false;
    uint64_t offset;int bar=locate(d,enabled,address,size,&offset);
    if(bar==0)return amd_gpu_nbio_fb_write(&d->nbio,offset,in,size);
    if(bar==1 && d->doorbell_write)
        return d->doorbell_write(d->doorbell_context,offset,in,size);
    if(bar==2 && size==4) {
        uint32_t value;memcpy(&value,in,4);
        return amd_gpu_regs_write(&d->regs,(uint32_t)offset,4,value);
    }
    return false;
}

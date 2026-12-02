#include "amd_stoney_pci.h"
#include <string.h>
static bool valid(unsigned o,unsigned s){return (s==1||s==2||s==4)&&!(o&(s-1))&&o<256-s;}
static int bar(unsigned o,unsigned *r){if(o>=0x10&&o<0x14){*r=o-0x10;return 0;}if(o>=0x18&&o<0x1c){*r=o-0x18;return 2;}if(o>=0x20&&o<0x24){*r=o-0x20;return 4;}if(o>=0x24&&o<0x28){*r=o-0x24;return 5;}return -1;}
static bool layout(const struct amd_stoney_pci *d){return d && d->bars[0].base==0xe0000000ULL && d->bars[2].base==0xf0000000ULL && d->bars[5].base==0xf0d00000ULL && d->io_base==0x3000;}
bool amd_stoney_pci_init(struct amd_stoney_pci *d){if(!d)return false;memset(d,0,sizeof *d);if(!pci_memory_bar_init(&d->bars[0],0x10000000,0xe0000000,true,true)||!pci_memory_bar_init(&d->bars[2],0x800000,0xf0000000,true,true)||!pci_memory_bar_init(&d->bars[5],0x40000,0xf0d00000,false,false)||!amd_stoney_nbio_init(&d->nbio,512)||!amd_stoney_dce_init(&d->dce)||!amd_stoney_sdma_register_init(&d->sdma)||!amd_stoney_ih_init(&d->ih)||!amd_stoney_smu_init(&d->smu,NULL,NULL))return false;d->io_base=0x3000;return true;}
bool amd_stoney_pci_bind_pcie_backend(struct amd_stoney_pci *d, void *context,
                                      amd_stoney_pci_pcie_read read,
                                      amd_stoney_pci_pcie_write write)
{
    if (!d || (!!read != !!write)) return false;
    d->pcie_context=context;
    d->pcie_read=read;
    d->pcie_write=write;
    return true;
}
bool amd_stoney_pci_bind_smu(struct amd_stoney_pci *d, void *context,
                             amd_stoney_smu_notify notify)
{
    if (!d || !notify)
        return false;
    d->smu.context = context;
    d->smu.notify = notify;
    return true;
}
bool amd_stoney_pci_bind_smu_index(struct amd_stoney_pci *d, void *context,
                                   amd_stoney_smu_index_read read,
                                   amd_stoney_smu_index_write write)
{
    if (!d)
        return false;
    return amd_stoney_smu_set_index_backend(&d->smu, context, read, write);
}
bool amd_stoney_pci_bind_dma(struct amd_stoney_pci *d, void *context,
                             amd_stoney_pci_dma_read read,
                             amd_stoney_pci_dma_write write)
{
    struct amd_sdma base;
    if (!d || !read || !write)
        return false;
    base=(struct amd_sdma){.context=context,.read=read,.write=write};
    return amd_stoney_sdma_init(&d->sdma,&base);
}
bool amd_stoney_pci_bind_ih(struct amd_stoney_pci *d, uint64_t base,
                            uint32_t bytes, uint64_t writeback,
                            uint32_t rptr, uint32_t wptr,
                            const struct amd_ih_event *event, uint8_t ring_id,
                            bool (*write)(void *,uint64_t,const void *,size_t),
                            bool (*deliver)(void *))
{
    struct amd_ih_transport transport;
    if (!d || !event || !write || !deliver || !d->sdma.executor.read ||
        !d->sdma.executor.write ||
        !amd_ih_transport_init(&transport,base,bytes,writeback,rptr,wptr,
                               d->sdma.executor.context,write,deliver) ||
        !amd_ih_controller_init(&d->ih_controller,&transport) ||
        !amd_stoney_sdma_ih_bridge_init(&d->ih_bridge,&d->ih_controller,
                                        event,ring_id) ||
        !amd_stoney_sdma_attach_ih(&d->sdma,&d->ih_bridge))
        return false;
    d->ih_bound=true;
    return true;
}
enum amd_ih_control_result amd_stoney_pci_configure_ih(struct amd_stoney_pci *d,
                                                       bool source, bool ring,
                                                       bool interrupt, bool rearm)
{
    if (!d || !d->ih_bound)
        return AMD_IH_CONTROL_INVALID;
    return amd_ih_controller_configure(&d->ih_controller,source,ring,
                                       interrupt,rearm);
}
enum amd_sdma_status amd_stoney_pci_service_sdma(struct amd_stoney_pci *d)
{
    if (!d)
        return AMD_SDMA_CONFIG;
    return amd_stoney_sdma_service(&d->sdma);
}
bool amd_stoney_pci_config_read(struct amd_stoney_pci *d,unsigned o,unsigned s,uint32_t *out){if(!d||!out||!valid(o,s))return false;unsigned r;int b=bar(o,&r);if(b==0||b==2||b==5)return pci_memory_bar_read(&d->bars[b],r,s,out);if(b==4){uint32_t v=d->io_probe?0xffffff01U:(uint32_t)d->io_base|1u;memcpy(out,((uint8_t*)&v)+(o-0x20),s);return true;}uint8_t c[256]={0x02,0x10,0xe4,0x98};memcpy(c+4,&d->command,2);c[0x0b]=3;c[0x0a]=0; c[0x3c]=0xff;memcpy(out,c+o,s);return true;}
bool amd_stoney_pci_config_write(struct amd_stoney_pci *d,unsigned o,unsigned s,uint32_t v){if(!d)return false;if(o==4&&s==2){if(v&~0x407u)return false;d->command=(uint16_t)v;return true;}if(!valid(o,s))return false;unsigned r;int b=bar(o,&r);if(b==0||b==2||b==5){struct pci_memory_bar n=d->bars[b];if(!pci_memory_bar_write(&n,r,s,v))return false;d->bars[b]=n;return true;}if(b==4){if(s!=4||o!=0x20)return false;if(v==0xffffffffU){d->io_probe=true;return true;}if(v&~0xffffu)return false;d->io_probe=false;d->io_base=(uint16_t)(v&~0xffu);return true;}return true;}
bool amd_stoney_pci_mmio_contains(const struct amd_stoney_pci *d,uint64_t a,size_t n){if(!layout(d)||(d->command&2)==0)return false;uint64_t off;return pci_memory_bar_translate(&d->bars[0],true,a,n,&off)||pci_memory_bar_translate(&d->bars[2],true,a,n,&off)||pci_memory_bar_translate(&d->bars[5],true,a,n,&off);}
static bool nbio_offset(const struct amd_stoney_pci *d,uint64_t a,unsigned size,uint32_t *off){uint64_t x;if(!d||!pci_memory_bar_translate(&d->bars[2],true,a,size,&x)||x>UINT32_MAX)return false;*off=(uint32_t)x;return true;}
bool amd_stoney_pci_mmio_read(const struct amd_stoney_pci *d,uint64_t a,unsigned size,uint32_t *v){uint32_t o;uint64_t bar5_off;if(!d||(d->command&2)==0)return false;if(nbio_offset(d,a,size,&o))return amd_stoney_nbio_read(&d->nbio,o,size,v);if(pci_memory_bar_translate(&d->bars[5],true,a,size,&bar5_off)){if(bar5_off==AMD_STONEY_PCIE_DATA2){return size==4&&d->pcie_read&&d->pcie_read(d->pcie_context,d->pcie_index,v);}return amd_stoney_smu_read(&d->smu,(uint32_t)bar5_off,size,v);}if(!pci_memory_bar_translate(&d->bars[0],true,a,size,&(uint64_t){0}))return false;o=(uint32_t)(a-d->bars[0].base);if(amd_stoney_sdma_register_read(&d->sdma,o,size,v))return true;if(amd_stoney_ih_read(&d->ih,o,size,v))return true;return amd_stoney_dce_read(&d->dce,o,size,v);}
bool amd_stoney_pci_mmio_write(struct amd_stoney_pci *d,uint64_t a,unsigned size,uint32_t v){uint32_t o;uint64_t bar5_off;if(!d||(d->command&2)==0)return false;if(nbio_offset(d,a,size,&o))return amd_stoney_nbio_write(&d->nbio,o,size,v);if(pci_memory_bar_translate(&d->bars[5],true,a,size,&bar5_off)){if(bar5_off==AMD_STONEY_PCIE_INDEX2&&size==4){d->pcie_index=v;return true;}if(bar5_off==AMD_STONEY_PCIE_DATA2){return size==4&&d->pcie_write&&d->pcie_write(d->pcie_context,d->pcie_index,v);}return amd_stoney_smu_write(&d->smu,(uint32_t)bar5_off,size,v);}if(!pci_memory_bar_translate(&d->bars[0],true,a,size,&(uint64_t){0}))return false;o=(uint32_t)(a-d->bars[0].base);if(amd_stoney_sdma_register_write(&d->sdma,o,size,v)){if(o==0x0085U*4U&&d->sdma.executor.read){enum amd_sdma_status s=amd_stoney_sdma_service(&d->sdma);return s==AMD_SDMA_OK||s==AMD_SDMA_WAIT;}return true;}if(amd_stoney_ih_write(&d->ih,o,size,v))return true;return amd_stoney_dce_write(&d->dce,o,size,v);}

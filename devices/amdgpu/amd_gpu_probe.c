#include "amd_gpu_probe.h"
#include <string.h>

bool amd_gpu_probe_window_overlaps(uint64_t base,uint64_t bytes) {
    if(!bytes || base>=0xe0000000)return false;
    return base>=0xc0000000 || bytes>0xc0000000-base;
}

static bool placement(const struct pci_memory_bar bars[3]) {
    for(unsigned i=0;i<3;i++) {
        if(bars[i].base<0xc0000000 || bars[i].base>=0xe0000000 ||
           bars[i].size>0xe0000000-bars[i].base)return false;
        for(unsigned j=0;j<i;j++) {
            uint64_t a=bars[i].base,b=bars[j].base;
            if(a>=b ? a-b<bars[j].size : b-a<bars[i].size)return false;
        }
    }
    return true;
}
bool amd_gpu_probe_init(struct amd_gpu_probe *d,void *memory) {
    if(!d || !memory)return false;
    struct pci_memory_bar bars[3];
    if(!pci_memory_bar_init(&bars[0],AMD_GPU_PROBE_BYTES,0xc0000000,true,true) ||
       !pci_memory_bar_init(&bars[1],0x2000,0xd0000000,true,true) ||
       !pci_memory_bar_init(&bars[2],0x80000,0xd1000000,false,false))return false;
    if(!amd_gpu_apertures_init(&d->apertures,memory,AMD_GPU_PROBE_BYTES,0,0,bars))return false;
    d->apertures.nbio.strap_known=false;d->command=0;return true;
}
static bool valid(unsigned o,unsigned s) {
    return (s==1 || s==2 || s==4) && !(o&(s-1)) && o<=256-s;
}
static int bar_index(unsigned o,unsigned *relative) {
    if(o>=0x10 && o<0x18){*relative=o-0x10;return 0;}
    if(o>=0x18 && o<0x20){*relative=o-0x18;return 1;}
    if(o>=0x24 && o<0x28){*relative=o-0x24;return 2;}
    return -1;
}
bool amd_gpu_probe_config_read(struct amd_gpu_probe *d,unsigned o,unsigned s,uint32_t *out) {
    if(!d || !out || !valid(o,s))return false;
    unsigned relative;int bar=bar_index(o,&relative);
    if(bar>=0)return pci_memory_bar_read(&d->apertures.bars[bar],relative,s,out);
    uint8_t config[256]={0x02,0x10,0xd8,0x15};
    memcpy(config+4,&d->command,2);
    config[0x0b]=3; /* VGA class, model revision 0. Legacy VGA access unsupported. */
    config[0x3c]=0xff; /* No interrupt line assigned or interrupt pin advertised. */
    uint32_t value=0;memcpy(&value,config+o,s);*out=value;return true;
}
bool amd_gpu_probe_config_write(struct amd_gpu_probe *d,unsigned o,unsigned s,uint32_t value) {
    if(!d || !valid(o,s) || (s<4 && value>=(1u<<(s*8))))return false;
    unsigned relative;int bar=bar_index(o,&relative);
    if(bar>=0) {
        struct pci_memory_bar bars[3];memcpy(bars,d->apertures.bars,sizeof bars);
        if(!pci_memory_bar_write(&bars[bar],relative,s,value) ||
           ((d->command&2) && !placement(bars)))return false;
        d->apertures.bars[bar]=bars[bar];return true;
    }
    if(o==4 || o==5) {
        uint32_t shift=(o-4)*8,mask=s==1?0xff:0xffff;
        uint16_t command=(uint16_t)((d->command&~(mask<<shift))|((value&mask)<<shift));
        if((command&~0x406u) || ((command&2) && !placement(d->apertures.bars)))return false;
        d->command=command;return true;
    }
    /* Other header fields are read-only, absent BARs stay zero, status has no
     * latched error bits to clear. No extended configuration is exposed. */
    return true;
}
bool amd_gpu_probe_contains(struct amd_gpu_probe *d,uint64_t address) {
    if(!d || !(d->command&2) || !placement(d->apertures.bars))return false;
    uint64_t offset;
    for(unsigned i=0;i<3;i++)
        if(pci_memory_bar_translate(&d->apertures.bars[i],true,address,1,&offset))return true;
    return false;
}

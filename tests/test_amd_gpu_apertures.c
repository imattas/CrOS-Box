#include "amd_gpu_apertures.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    size_t bytes=2u*1024u*1024u;uint8_t *memory=calloc(1,bytes);assert(memory);
    struct pci_memory_bar bars[3];
    assert(pci_memory_bar_init(&bars[0],bytes,0x100000000ULL,true,true));
    assert(pci_memory_bar_init(&bars[1],0x2000,0xe1000000,true,true));
    assert(pci_memory_bar_init(&bars[2],0x80000,0xe2000000,false,false));
    struct amd_gpu_apertures d;
    assert(amd_gpu_apertures_init(&d,memory,bytes,0x0a0015d8,3,bars));
    uint32_t value=99,data=0x12345678;
    assert(!amd_gpu_apertures_read(&d,false,0xe20034bc,&value,4) && value==99);
    assert(amd_gpu_apertures_read(&d,true,0xe20034bc,&value,4) && value==0x0a0015d8);
    assert(amd_gpu_apertures_read(&d,true,0xe200378c,&value,4) && value==2);
    assert(amd_gpu_apertures_write(&d,true,0x100000003ULL,&data,4));
    assert(amd_gpu_apertures_read(&d,true,0x100000003ULL,&value,4) && value==data);
    value=99;
    assert(!amd_gpu_apertures_write(&d,false,0x100000003ULL,&value,4));
    assert(amd_gpu_apertures_read(&d,true,0x100000003ULL,&value,4) && value==data);
    uint32_t index=0x387c,gate=1;
    assert(amd_gpu_apertures_write(&d,true,0xe2000038,&index,4));
    assert(amd_gpu_apertures_write(&d,true,0xe200003c,&gate,4));
    assert(!amd_gpu_apertures_write(&d,true,0x100000003ULL,&gate,4));
    assert(amd_gpu_apertures_read(&d,true,0x100000003ULL,&value,4) && value==data);
    /* Relocation uses the same backend, including its prior enable state. */
    assert(pci_memory_bar_write(&d.bars[2],0,4,0xe3000000));
    value=99;assert(!amd_gpu_apertures_read(&d,true,0xe200378c,&value,4) && value==99);
    assert(amd_gpu_apertures_read(&d,true,0xe300003c,&value,4) && value==1);
    /* ATOM INDEX/DATA reaches the same register backend after BAR relocation. */
    assert(amd_gpu_apertures_write(&d,true,0xe3000000,&index,4));
    gate=3;
    assert(!amd_gpu_apertures_write(&d,false,0xe3000004,&gate,4));
    assert(amd_gpu_apertures_read(&d,true,0xe300003c,&value,4) && value==1);
    assert(amd_gpu_apertures_write(&d,true,0xe3000004,&gate,4));
    assert(amd_gpu_apertures_read(&d,true,0xe300003c,&value,4) && value==3);
    assert(amd_gpu_apertures_write(&d,true,0x100000003ULL,&data,4));
    index=0x58a6c; /* Original clock-helper target; no target behavior modeled. */
    assert(amd_gpu_apertures_write(&d,true,0xe3000000,&index,4));
    value=99;assert(!amd_gpu_apertures_read(&d,true,0xe3000004,&value,4) && value==99);
    assert(!amd_gpu_apertures_write(&d,true,0xe3000004,&gate,4));
    value=99;
    assert(!amd_gpu_apertures_read(&d,true,0xe1000000,&value,4) && value==99);
    assert(!amd_gpu_apertures_write(&d,true,0xe1000000,&data,4));
    assert(!amd_gpu_apertures_read(&d,true,0x1001fffffULL,&value,4) && value==99);
    assert(!amd_gpu_apertures_read(&d,true,0xe30034bc,&value,2) && value==99);
    assert(!amd_gpu_apertures_write(&d,true,UINT64_MAX,&data,4));
    assert(!amd_gpu_apertures_read(&d,true,0xe30034bc,NULL,4));
    struct amd_gpu_apertures saved=d;
    assert(!amd_gpu_apertures_init(&d,memory,bytes,0,4,bars));
    assert(!memcmp(&saved,&d,sizeof d));
    struct pci_memory_bar small_regs[3];memcpy(small_regs,bars,sizeof bars);
    assert(pci_memory_bar_init(&small_regs[2],16,0xe2000000,false,false));
    assert(!amd_gpu_apertures_init(&d,memory,bytes,0,3,small_regs));
    assert(!memcmp(&saved,&d,sizeof d));
    bars[1].base=bars[0].base;
    assert(!amd_gpu_apertures_init(&d,memory,bytes,0,3,bars));
    assert(!memcmp(&saved,&d,sizeof d));
    /* Reject ambiguity after configuration changes too. */
    d.bars[1].base=d.bars[2].base;
    assert(!amd_gpu_apertures_read(&d,true,0xe30034bc,&value,4) && value==99);
    free(memory);puts("AMD GPU aperture integration tests passed");return 0;
}

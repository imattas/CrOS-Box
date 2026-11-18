#include "amd_gpu_nbio.h"
#include "amd_gpu_regs.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    const size_t size=2u*1024u*1024u;
    uint8_t *memory=calloc(1,size);assert(memory);
    struct amd_gpu_nbio d;
    /* Synthetic strap fixture, not a selected Gumboz hardware profile. */
    assert(amd_gpu_nbio_init(&d,memory,size,0x0a0015d8,0));
    struct amd_gpu_regs regs;
    assert(amd_gpu_regs_init(&regs,0x80000,&d,amd_gpu_nbio_read,amd_gpu_nbio_write));
    uint32_t value=99,data=0x87654321;
    assert(amd_gpu_regs_read(&regs,0x34bc,4,&value) && value==0x0a0015d8);
    assert(amd_gpu_regs_read(&regs,0x378c,4,&value) && value==2);
    assert(amd_gpu_regs_read(&regs,0x387c,4,&value) && value==0);
    value=99;
    assert(!amd_gpu_nbio_fb_read(&d,0,&value,4) && value==99);
    assert(!amd_gpu_nbio_fb_write(&d,0,&data,4));
    assert(amd_gpu_regs_write(&regs,0x38,4,0x387c));
    assert(amd_gpu_regs_write(&regs,0x3c,4,2));
    assert(amd_gpu_nbio_fb_write(&d,size-4,&data,4));
    assert(!amd_gpu_nbio_fb_read(&d,size-4,&value,4) && value==99);
    assert(amd_gpu_regs_write(&regs,0x387c,4,1));
    assert(amd_gpu_regs_read(&regs,0x3c,4,&value) && value==1);
    assert(amd_gpu_nbio_fb_read(&d,size-4,&value,4) && value==data);
    assert(!amd_gpu_nbio_fb_write(&d,0,&data,4));
    assert(amd_gpu_regs_write(&regs,0x387c,4,3));
    struct amd_gpu_nbio saved=d;
    assert(!amd_gpu_regs_write(&regs,0x387c,4,4));
    assert(!amd_gpu_regs_write(&regs,0x34bc,4,0));
    assert(!amd_gpu_regs_write(&regs,0x378c,4,1));
    value=99;assert(!amd_gpu_regs_read(&regs,0x3788,4,&value) && value==99);
    assert(!memcmp(&saved,&d,sizeof d));
    assert(!amd_gpu_nbio_fb_write(&d,size-3,&data,4));
    assert(!amd_gpu_nbio_fb_write(&d,UINT64_MAX,&data,4));
    assert(!amd_gpu_nbio_fb_write(&d,0,&data,0));
    assert(!amd_gpu_nbio_fb_write(&d,0,NULL,4));
    assert(!amd_gpu_nbio_fb_read(&d,size,&value,1) && value==99);
    assert(!amd_gpu_nbio_fb_read(&d,UINT64_MAX,&value,4) && value==99);
    assert(!amd_gpu_nbio_init(&d,memory,size-1,0,0));
    assert(!amd_gpu_nbio_init(&d,memory,0,0,0));
    assert(!amd_gpu_nbio_init(&d,NULL,size,0,0));
    assert(!amd_gpu_nbio_init(&d,memory,size,0,4));
    assert(!memcmp(&saved,&d,sizeof d));
    assert(amd_gpu_regs_write(&regs,0x387c,4,0));
    assert(!amd_gpu_nbio_fb_read(&d,size-4,&value,4));
    assert(amd_gpu_regs_write(&regs,0x387c,4,3));
    assert(amd_gpu_nbio_fb_read(&d,size-4,&value,4) && value==data);
    free(memory);puts("AMD GPU NBIO memory tests passed");return 0;
}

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
    /* Doorbell registers have no assumed physical reset profile. */
    value=99;assert(!amd_gpu_regs_read(&regs,0x3780,4,&value) && value==99);
    assert(!amd_gpu_regs_write(&regs,0x3780,4,1));
    assert(!amd_gpu_nbio_routes_sdma0(&d,0x200,8));
    assert(amd_gpu_nbio_init_doorbells(&d,0,0));
    assert(amd_gpu_regs_read(&regs,0x3780,4,&value) && value==0);
    assert(amd_gpu_regs_write(&regs,0x3bc0,4,0x00040200)); /* four dwords, byte offset 0x200 */
    assert(!amd_gpu_nbio_routes_sdma0(&d,0x200,8));
    assert(amd_gpu_regs_write(&regs,0x3780,4,1));
    assert(amd_gpu_nbio_routes_sdma0(&d,0x200,8));
    assert(amd_gpu_nbio_routes_sdma0(&d,0x208,8));
    assert(amd_gpu_nbio_routes_sdma0(&d,0x20c,4));
    assert(!amd_gpu_nbio_routes_sdma0(&d,0x1f8,8));
    assert(!amd_gpu_nbio_routes_sdma0(&d,0x210,8));
    assert(!amd_gpu_nbio_routes_sdma0(&d,0x20c,8));
    assert(!amd_gpu_nbio_routes_sdma0(&d,0x202,4));
    assert(!amd_gpu_nbio_routes_sdma0(&d,0x200,0));
    assert(!amd_gpu_nbio_routes_sdma0(&d,0x200,16));
    assert(!amd_gpu_nbio_routes_sdma0(&d,UINT64_MAX,8));
    saved=d;
    assert(!amd_gpu_regs_write(&regs,0x3780,4,2));
    assert(!amd_gpu_regs_write(&regs,0x3bc0,4,0x00200200));
    assert(!amd_gpu_regs_write(&regs,0x3bc0,4,0x00040201));
    assert(!amd_gpu_regs_write(&regs,0x3bc0,4,0x00020ffc)); /* crosses first page */
    assert(!amd_gpu_nbio_init_doorbells(&d,2,0));
    assert(!amd_gpu_nbio_init_doorbells(&d,1,0x00020ffc));
    assert(!memcmp(&saved,&d,sizeof d));
    /* Indexed and direct writes address the same range register. */
    assert(amd_gpu_regs_write(&regs,0x38,4,0x3bc0));
    assert(amd_gpu_regs_write(&regs,0x3c,4,0x00010200));
    assert(amd_gpu_regs_read(&regs,0x3bc0,4,&value) && value==0x00010200);
    assert(amd_gpu_nbio_routes_sdma0(&d,0x200,4));
    assert(!amd_gpu_nbio_routes_sdma0(&d,0x200,8));
    assert(amd_gpu_regs_write(&regs,0x3c,4,0x00020ff8));
    assert(amd_gpu_nbio_routes_sdma0(&d,0xff8,8));
    assert(!amd_gpu_nbio_routes_sdma0(&d,0x1000,4));
    assert(amd_gpu_regs_write(&regs,0x3780,4,0));
    assert(!amd_gpu_nbio_routes_sdma0(&d,0xff8,8));
    assert(amd_gpu_regs_read(&regs,0x3bc0,4,&value) && value==0x00020ff8);
    assert(amd_gpu_regs_write(&regs,0x3780,4,1));
    assert(amd_gpu_regs_write(&regs,0x3bc0,4,0xff8)); /* SIZE=0 disables routing */
    assert(!amd_gpu_nbio_routes_sdma0(&d,0xff8,8));
    free(memory);puts("AMD GPU NBIO memory tests passed");return 0;
}

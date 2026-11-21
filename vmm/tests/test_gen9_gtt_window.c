#include "gen9_gtt_window.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t ram[16384];
static bool deny;
static bool allow(void *ctx,uint64_t address,size_t bytes,bool write) {
    (void)ctx;(void)address;(void)bytes;(void)write;return !deny;
}
int main(void) {
    assert(!gen9_gtt_window_create(0));assert(!gen9_gtt_window_create(1048576));
    assert(!gen9_gtt_window_create(3145728));assert(!gen9_gtt_window_create(SIZE_MAX));
    struct guest_memory m={ram,sizeof ram};
    for(size_t size=2097152;size<=8388608;size*=2) {
        struct gen9_gtt_window *g=gen9_gtt_window_create(size);assert(g);
        uint64_t value=0x55,readback=0x55;
        assert(!gen9_gtt_window_access(g,0x800000,8,false,&readback) && readback==0x55);
        uint8_t bytes[4]={1,2,3,4},out[4]={9,9,9,9};
        assert(!gen9_gtt_window_transfer(g,&m,0,out,4,false,allow,NULL));
        assert(out[0]==9 && out[3]==9);
        value=0x2001;
        assert(gen9_gtt_window_access(g,0x800000,8,true,&value));
        assert(gen9_gtt_window_access(g,0x800000,8,false,&readback) && readback==value);
        assert(gen9_gtt_window_transfer(g,&m,0,bytes,4,true,allow,NULL));
        assert(!memcmp(ram+0x2000,bytes,4));
        /* Last entry, including 4GiB-1 in the full table. */
        uint64_t last=0x800000+size-8;
        value=0x1001;assert(gen9_gtt_window_access(g,last,8,true,&value));
        assert(gen9_gtt_window_transfer(g,&m,(size/8)*4096ULL-1,bytes,1,true,allow,NULL));
        assert(ram[0x1fff]==1);
        assert(!gen9_gtt_window_transfer(g,&m,(size/8)*4096ULL-1,bytes,2,true,allow,NULL));
        /* Unknown second page must not publish any first-page write. */
        memset(ram+0x2ffe,0,2);
        assert(!gen9_gtt_window_transfer(g,&m,4094,bytes,4,true,allow,NULL));
        assert(ram[0x2ffe]==0 && ram[0x2fff]==0);
        value=0x1001;assert(gen9_gtt_window_access(g,0x800008,8,true,&value));
        assert(gen9_gtt_window_transfer(g,&m,4094,bytes,4,true,allow,NULL));
        assert(ram[0x2ffe]==1 && ram[0x2fff]==2 && ram[0x1000]==3 && ram[0x1001]==4);
        /* Remapping changes backing state; ordering is the caller's contract. */
        value=0x3001;assert(gen9_gtt_window_access(g,0x800000,8,true,&value));
        assert(gen9_gtt_window_transfer(g,&m,0,bytes,4,true,allow,NULL));
        assert(!memcmp(ram+0x3000,bytes,4));
        deny=true;assert(!gen9_gtt_window_transfer(g,&m,0,out,4,false,allow,NULL));deny=false;
        assert(out[0]==9 && out[3]==9);
        uint64_t addresses[]={0,4096,17,4097};
        assert(gen9_gtt_window_scatter(g,&m,addresses,bytes,4,true,allow,NULL));
        assert(ram[0x3000]==1 && ram[0x1000]==2 && ram[0x3011]==3 && ram[0x1001]==4);
        uint8_t gathered[4]={0};
        assert(gen9_gtt_window_scatter(g,&m,addresses,gathered,4,false,allow,NULL));
        assert(!memcmp(gathered,bytes,4));
        addresses[3]=UINT64_MAX;
        assert(!gen9_gtt_window_scatter(g,&m,addresses,out,4,false,allow,NULL));
        assert(out[0]==9 && out[3]==9);
        assert(!gen9_gtt_window_scatter(g,&m,addresses,bytes,4,true,allow,NULL));
        addresses[3]=4097;
        assert(!gen9_gtt_window_scatter(g,&m,addresses,addresses,4,false,allow,NULL));
        assert(!gen9_gtt_window_scatter(g,&m,addresses,ram,4,false,allow,NULL));
        assert(!gen9_gtt_window_scatter(g,&m,addresses,g,4,false,allow,NULL));
        assert(!gen9_gtt_window_scatter(g,&m,addresses,out,0,false,allow,NULL));
        assert(!gen9_gtt_window_scatter(g,&m,addresses,out,4097,false,allow,NULL));
        assert(!gen9_gtt_window_scatter(g,&m,addresses,out,4,false,NULL,NULL));
        addresses[3]=8192; /* unknown third PTE */
        assert(!gen9_gtt_window_scatter(g,&m,addresses,out,4,false,allow,NULL));
        assert(out[0]==9 && out[3]==9);
        value=0;assert(gen9_gtt_window_access(g,0x800000,8,true,&value));
        assert(gen9_gtt_window_access(g,0x800000,8,false,&readback) && readback==0);
        assert(!gen9_gtt_window_transfer(g,&m,0,out,4,false,allow,NULL));
        const uint64_t bad[]={0,0x101008,0x7ffff8,0x800001,0x800004,0x800000+size,UINT64_MAX};
        for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++) {
            readback=0x55;assert(!gen9_gtt_window_access(g,bad[i],8,false,&readback));
            assert(readback==0x55);assert(!gen9_gtt_window_access(g,bad[i],8,true,&readback));
        }
        for(unsigned width=0;width<=16;width++)if(width!=8)
            assert(!gen9_gtt_window_access(g,0x800000,width,true,&value));
        assert(!gen9_gtt_window_access(g,0x800000,8,false,NULL));
        assert(!gen9_gtt_window_transfer(g,&m,0,out,4,false,NULL,NULL));
        gen9_gtt_window_destroy(g);
        g=gen9_gtt_window_create(size);assert(g);readback=0x55;
        assert(!gen9_gtt_window_access(g,0x800000,8,false,&readback) && readback==0x55);
        gen9_gtt_window_destroy(g);
    }
    uint64_t value=0;
    assert(!gen9_gtt_window_access(NULL,0x800000,8,false,&value));
    assert(!gen9_gtt_window_transfer(NULL,&m,0,&value,4,false,allow,NULL));
    gen9_gtt_window_destroy(NULL);
    puts("Gen9 GGTT qword window, known-state backing and RAM transfers passed");
}

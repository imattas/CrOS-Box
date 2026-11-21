#include "gen9_fences.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void) {
    struct gen9_fences f;gen9_fences_reset(&f,true);
    assert(gen9_fences_untiled(&f,0,4096));
    for(unsigned i=0;i<32;i++) {
        uint64_t reg=0x100000+8*i;uint32_t v=77;
        assert(gen9_fences_access(&f,false,reg,4,false,&v) && v==0);
        v=0x3003;assert(gen9_fences_access(&f,true,reg+4,4,true,&v));
        v=0x2001;assert(gen9_fences_access(&f,true,reg,4,true,&v));
        assert(!gen9_fences_untiled(&f,0x1fff,2));
        assert(!gen9_fences_untiled(&f,0x3fff,2));
        assert(gen9_fences_untiled(&f,0x4000,1));
        assert(gen9_fences_untiled(&f,0x1fff,1));
        gen9_fences_reset(&f,false);
        assert(!gen9_fences_untiled(&f,0x2000,1));
        uint64_t saved=f.value[i];v=0;
        assert(!gen9_fences_access(&f,false,reg,4,true,&v) && f.value[i]==saved);
        v=0x2005;assert(!gen9_fences_access(&f,true,reg,4,true,&v) && f.value[i]==saved);
        v=0x3803;assert(!gen9_fences_access(&f,true,reg+4,4,true,&v) && f.value[i]==saved);
        v=0;assert(gen9_fences_access(&f,true,reg,4,true,&v));
        assert(gen9_fences_untiled(&f,0x2000,1));
        /* Driver disables first, so temporarily incomplete upper geometry is legal. */
        v=0;assert(gen9_fences_access(&f,true,reg+4,4,true,&v));
        v=1;assert(!gen9_fences_access(&f,true,reg,4,true,&v)); /* X pitch 128 */
        v=3;assert(gen9_fences_access(&f,true,reg,4,true,&v)); /* Y pitch 128 */
        v=0x2003;assert(!gen9_fences_access(&f,true,reg,4,true,&v)); /* end < start */
        gen9_fences_reset(&f,true);
    }
    assert(!gen9_fences_untiled(&f,0,0));
    assert(!gen9_fences_untiled(&f,UINT64_MAX,4));
    assert(!gen9_fences_untiled(&f,0xffffffff,2));
    assert(gen9_fences_untiled(&f,0xffffffff,1));
    uint32_t hi=3,lo=1;
    assert(gen9_fences_access(&f,true,0x100004,4,true,&hi));
    assert(gen9_fences_access(&f,true,0x100000,4,true,&lo));
    assert(gen9_fences_access(&f,true,0x10000c,4,true,&hi));
    assert(!gen9_fences_access(&f,true,0x100008,4,true,&lo)); /* overlap */
    assert(f.value[1]==((uint64_t)3<<32));
    gen9_fences_reset(&f,true);
    uint32_t v=77;
    assert(!gen9_fences_access(&f,true,0x100100,4,false,&v) && v==77);
    assert(!gen9_fences_access(&f,true,0x100002,4,false,&v));
    assert(!gen9_fences_access(&f,true,0x100000,8,false,&v));
    assert(!gen9_fences_access(NULL,true,0x100000,4,false,&v));
    assert(!gen9_fences_access(&f,true,0x100000,4,false,NULL));
    assert(!gen9_fences_access(&f,true,0x100000,4,false,(uint32_t *)&f));
    f.value[0]=5;assert(!gen9_fences_untiled(&f,0,1));
    uint64_t translated=77;
    assert(!gen9_fences_translate(&f,0,&translated) && translated==77);
    gen9_fences_reset(&f,true);
    assert(gen9_fences_translate(&f,123,&translated) && translated==123);
    hi=0x3007;lo=1; /* X, 1024-byte pitch, four pages */
    assert(gen9_fences_access(&f,true,0x100004,4,true,&hi));
    assert(gen9_fences_access(&f,true,0x100000,4,true,&lo));
    assert(gen9_fences_translate(&f,512,&translated) && translated==4096);
    assert(gen9_fences_translate(&f,1024,&translated) && translated==512);
    assert(gen9_fences_translate(&f,8192,&translated) && translated==8192);
    gen9_fences_reset(&f,true);hi=0x1001;lo=3; /* Y, 256-byte pitch */
    assert(gen9_fences_access(&f,true,0x100004,4,true,&hi));
    assert(gen9_fences_access(&f,true,0x100000,4,true,&lo));
    assert(gen9_fences_translate(&f,16,&translated) && translated==512);
    assert(gen9_fences_translate(&f,128,&translated) && translated==4096);
    assert(gen9_fences_translate(&f,256,&translated) && translated==16);
    assert(!gen9_fences_translate(&f,UINT64_C(0x100000000),&translated));
    assert(!gen9_fences_translate(&f,0,NULL));
    assert(!gen9_fences_translate(&f,0,&f.value[0]));
    puts("Gen9 fence dword transitions, bounds, quiescence and reset lifecycle passed");
}

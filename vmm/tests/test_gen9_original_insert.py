"""Pinned original GGTT insert/flush sequence against the host table window.

The flush service is a recording fixture, NOT hardware invalidation behavior.
"""
import hashlib
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
pins = {
    'intel_ggtt.c':'a9b297f32d57fa4109bb0ccef9bde6ce2c9025872577fb08653d08a98740a7d2',
    'intel_gtt.h':'f2bd43e576866708702d7ec4a7a38cbaddab0c3ee0e4a6654080694e40bdced5',
    'intel_gt_regs.h':'d067003e2414640863b0fda6a8654264b4f7682cb71d1093691c756284a87503',
}
sources = {}
for name,pin in pins.items():
    raw=(ROOT/'downloads'/('hatch-'+name)).read_bytes()
    if hashlib.sha256(raw).hexdigest()!=pin:
        raise ValueError('Unexpected source: '+name)
    sources[name]=raw.decode()
source=sources['intel_ggtt.c']
def function(prefix):
    start=source.index(prefix)
    return source[start:source.index('\n}',start)+2]
bodies='\n'.join(function(name) for name in [
    'static void gen8_ggtt_invalidate(', 'u64 gen8_ggtt_pte_encode(',
    'static void gen8_set_pte(', 'static void gen8_ggtt_insert_page('])
symbols=['GEN8_PAGE_PRESENT','PTE_LM','GEN12_GGTT_PTE_LM',
         'GFX_FLSH_CNTL_GEN6','GFX_FLSH_CNTL_EN']
definitions='\n'.join(next(line for text in sources.values() for line in text.splitlines()
                           if line.startswith('#define') and line.split()[1]==name)
                      for name in symbols)
shim=r'''
#include "gen9_gtt_window.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
typedef uint64_t u64;
typedef uint32_t u32;
typedef uint64_t dma_addr_t;
typedef uint64_t gen8_pte_t;
enum i915_cache_level { I915_CACHE_NONE };
#define BIT(n) (1u<<(n))
#define BIT_ULL(n) (1ULL<<(n))
#define _MMIO(n) (n)
#define __iomem
#define I915_GTT_PAGE_SIZE 4096
struct intel_uncore { unsigned unused; };
struct intel_gt { struct intel_uncore *uncore; };
struct i915_address_space { struct intel_gt *gt; };
struct i915_ggtt { struct i915_address_space vm; void *gsm; void (*invalidate)(struct i915_ggtt *); };
static struct i915_ggtt *i915_vm_to_ggtt(struct i915_address_space *vm) {
    return (struct i915_ggtt *)vm;
}
static struct gen9_gtt_window *window;
static uint8_t *mapping;
static bool drop;
static unsigned writes,flushes;
static uint64_t last_offset,last_value;
static void writeq(uint64_t value,void *address) {
    last_offset=0x800000+(uint64_t)((uint8_t *)address-mapping);last_value=value;
    ++writes;
    if(!drop)assert(gen9_gtt_window_access(window,last_offset,8,true,&value));
}
static void intel_uncore_write_fw(struct intel_uncore *u,unsigned reg,uint32_t value) {
    (void)u;
    assert(reg==0x101008 && value==1 && writes==flushes+1);
    ++flushes; /* Observe the request only; no fabricated device response. */
}
static bool allow(void *c,uint64_t a,size_t n,bool w) {
    (void)c;(void)a;(void)n;(void)w;return true;
}
'''
main=r'''
int main(int argc,char **argv) {
    (void)argv;drop=argc>1;
    window=gen9_gtt_window_create(8388608);mapping=malloc(8388608);
    assert(window && mapping);
    struct intel_uncore uncore={0};struct intel_gt gt={&uncore};
    struct i915_ggtt ggtt={{&gt},mapping,gen8_ggtt_invalidate};
    const uint64_t virtuals[]={0,4096,0xfffff000ULL};
    const uint64_t physicals[]={0x2000,0x1000,0x3000};
    uint8_t ram[16384]={0},payload[]={7,8,9};struct guest_memory m={ram,sizeof ram};
    for(unsigned i=0;i<3;i++) {
        gen8_ggtt_insert_page(&ggtt.vm,physicals[i],virtuals[i],I915_CACHE_NONE,0);
        uint64_t readback=0;
        if(!gen9_gtt_window_access(window,0x800000+(virtuals[i]/4096)*8,8,false,&readback) ||
           readback!=(physicals[i]|1) || last_value!=readback ||
           last_offset!=0x800000+(virtuals[i]/4096)*8 || flushes!=i+1)return 1;
        assert(gen9_gtt_window_transfer(window,&m,virtuals[i],payload,3,true,allow,NULL));
        assert(!memcmp(ram+physicals[i],payload,3));
    }
    gen9_gtt_window_destroy(window);free(mapping);
    puts("Original Hatch insert-page qword writes and flush requests verified against GGTT window");
}
'''
with tempfile.TemporaryDirectory(prefix='cros-gen9-insert-') as temp:
    cfile,exe=Path(temp)/'probe.c',Path(temp)/'probe.exe'
    cfile.write_text(source[:source.index('#include')]+shim+definitions+'\n'+bodies+main)
    subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror',
                    '-Wno-unused-parameter','-I'+str(ROOT/'vmm/include'),str(cfile),
                    str(ROOT/'vmm/src/gen9_gtt_window.c'),str(ROOT/'vmm/src/gen9_gtt.c'),
                    str(ROOT/'vmm/src/boot.c'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=10)
    if subprocess.run([str(exe),'--drop-write'],timeout=10).returncode!=1:
        raise AssertionError('Dropped PTE write not detected')
print('Dropped-write negative control rejected')

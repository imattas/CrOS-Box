"""Original Hatch i915 encoder against Gen9 client translation; host source test."""
import hashlib
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
pins = {
    'intel_ggtt.c': 'a9b297f32d57fa4109bb0ccef9bde6ce2c9025872577fb08653d08a98740a7d2',
    'intel_gtt.h': 'f2bd43e576866708702d7ec4a7a38cbaddab0c3ee0e4a6654080694e40bdced5',
}
sources = {}
for name, pin in pins.items():
    raw = (ROOT/'downloads'/('hatch-'+name)).read_bytes()
    if hashlib.sha256(raw).hexdigest() != pin:
        raise ValueError('Unexpected source: '+name)
    sources[name] = raw.decode()
source, header = sources['intel_ggtt.c'], sources['intel_gtt.h']
start = source.index('u64 gen8_ggtt_pte_encode(')
original = source[start:source.index('\n}', start)+2]
definitions = '\n'.join(next(line for line in header.splitlines()
                             if line.startswith('#define '+name+'\t'))
                        for name in ['GEN8_PAGE_PRESENT','PTE_LM','GEN12_GGTT_PTE_LM'])
shim = r'''
#include "gen9_gtt.h"
#include <stdio.h>
typedef uint64_t u64;
typedef uint32_t u32;
typedef uint64_t dma_addr_t;
typedef uint64_t gen8_pte_t;
enum i915_cache_level { I915_CACHE_NONE, I915_CACHE_LLC, I915_CACHE_L3_LLC, I915_CACHE_WT };
#define BIT(n) (1u<<(n))
#define BIT_ULL(n) (1ULL<<(n))
'''
main = r'''
int main(int argc,char **argv) {
    (void)argv;
    for(unsigned bit=12;bit<39;bit++)for(unsigned level=0;level<4;level++) {
        uint64_t page=1ULL<<bit,physical;
        uint64_t pte=gen8_ggtt_pte_encode(page,(enum i915_cache_level)level,0);
        if(argc>1)pte^=1ULL<<36;
        if(!gen9_gtt_decode(pte,4095,&physical) || physical!=page+4095)return 1;
    }
    puts("Pinned Hatch original i915 GGTT encoder/Gen9 decoder agreement passed");
}
'''
with tempfile.TemporaryDirectory(prefix='cros-gen9-pte-') as temp:
    cfile, exe = Path(temp)/'probe.c', Path(temp)/'probe.exe'
    cfile.write_text(source[:source.index('#include')]+shim+definitions+'\n'+original+main)
    subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror',
                    '-Wno-unused-parameter','-I'+str(ROOT/'vmm/include'),str(cfile),
                    str(ROOT/'vmm/src/gen9_gtt.c'),str(ROOT/'vmm/src/boot.c'),
                    '-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=10)
    if subprocess.run([str(exe),'--corrupt-address'],timeout=10).returncode != 1:
        raise AssertionError('Corrupt-address negative control was not rejected')
print('Corrupted physical address rejected')

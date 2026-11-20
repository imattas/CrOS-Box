"""Run the hash-pinned original i915 PTE encoder against our decoder.

Host source harness only: no original guest execution or DMA/cache proof.
"""
import hashlib
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
raw = (ROOT / 'downloads/link-i915_gem_gtt.c').read_bytes()
assert hashlib.sha256(raw).hexdigest() == '33dff4b3aa65a9c50bf90238e122d2f4e1289a1f2237f94445185ecb6678a5e4'
source = raw.decode()
license_text = source[:source.index('#include')]
original = source[source.index('typedef uint32_t gtt_pte_t;'):source.index('/* PPGTT support')]
prelude = r'''
#include "ivb_gtt.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
typedef uint64_t dma_addr_t;
struct drm_device {int unused;};
enum i915_cache_level {I915_CACHE_NONE,I915_CACHE_LLC,I915_CACHE_LLC_MLC};
#define IS_HASWELL(dev) ((void)(dev),false)
#define BUG() abort()
'''
harness = r'''
int main(int argc,char **argv) {
    (void)argv;struct drm_device dev={0};
    const uint64_t pages[]={0,0x1000,0x1234567000ULL,0xfffffff000ULL};
    const uint8_t flags[]={2,4,6};
    for(unsigned i=0;i<4;i++)for(unsigned level=0;level<3;level++) {
        uint32_t pte=pte_encode(&dev,pages[i],(enum i915_cache_level)level);
        if(argc>1)pte^=0x10; /* Corrupt a high physical-address bit. */
        struct ivb_gtt_address out;
        if(!ivb_gtt_decode(pte,4095,&out) || out.physical!=pages[i]+4095 ||
           out.attributes!=flags[level])return 1;
    }
    puts("Pinned original Ivy Bridge i915 PTE encoder/decoder agreement passed");
}
'''
build = ROOT / 'vmm/build'
build.mkdir(exist_ok=True)
cfile = build / 'ivb-original-pte.c'
exe = build / 'ivb-original-pte.exe'
cfile.write_text(license_text + prelude + original + harness)
subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                '-I'+str(ROOT/'vmm/include'), str(cfile), str(ROOT/'vmm/src/ivb_gtt.c'),
                str(ROOT/'vmm/src/boot.c'), '-o', str(exe)], check=True)
subprocess.run([str(exe)], check=True, timeout=10)
assert subprocess.run([str(exe), '--corrupt-encode'], timeout=10).returncode == 1
print('Corrupted high-address-bit negative control rejected')

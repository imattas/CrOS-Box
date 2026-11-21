"""Compare fence address translation with unchanged pinned Hatch i915 selftest code.
Host source oracle only, not guest execution or a physical GPU trace.
"""
import hashlib,json,subprocess,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
PINS={'i915_gem_mman-selftest.c':'585dd988d9ad8017591c9209920970454b04fd587a49fb09e845a2cf44760d42',
      'uapi-i915_drm.h':'439b0ed38f6946c361fe65f0bcc4d0dce499fd46bd89e3cc09833a13e6ce5abb'}
def run():
    texts={}
    for name,pin in PINS.items():
        data=(ROOT/'downloads'/('hatch-'+name)).read_bytes()
        if hashlib.sha256(data).hexdigest()!=pin: raise ValueError('Unexpected source '+name)
        texts[name]=data.decode()
    s=texts['i915_gem_mman-selftest.c'];a=s.index('struct tile {');b=s.index('static u64 tiled_offset(',a)
    bodies=s[a:s.index('\n}',b)+2]
    defs='\n'.join(l for l in texts['uapi-i915_drm.h'].splitlines()
                   if l.startswith('#define I915_TILING_') or l.startswith('#define I915_BIT_6_SWIZZLE_'))
    shim=r'''
#include <stdint.h>
#include <stdio.h>
#include "gen9_fences.h"
typedef uint64_t u64;
#define BIT_ULL(n) (UINT64_C(1)<<(n))
static u64 div64_u64_rem(u64 a,u64 b,u64 *rem){*rem=a%b;return a/b;}
'''
    main=r'''
int main(int argc,char **argv) {
 (void)argv;unsigned cases=0;
 const unsigned pitches[]={128,256,384,512,1024,1536,262144};
 for(unsigned mode=1;mode<=2;mode++)for(unsigned p=0;p<7;p++) {
  unsigned pitch=pitches[p];if(mode==1 && pitch%512)continue;
  struct tile tile={mode==1?512:128,mode==1?8:32,pitch,12,mode,I915_BIT_6_SWIZZLE_NONE};
  uint64_t size=(uint64_t)pitch*tile.height*2;
  for(unsigned bi=0;bi<3;bi++) {
   uint64_t base=bi==0?0:bi==1?0x100000:UINT64_C(0x100000000)-size;
   struct gen9_fences bank;gen9_fences_reset(&bank,true);
   uint32_t hi=(uint32_t)(base+size-4096)|(pitch/128-1),lo=(uint32_t)base|1|(mode==2?2:0);
   if(!gen9_fences_access(&bank,true,0x100004,4,true,&hi) ||
      !gen9_fences_access(&bank,true,0x100000,4,true,&lo))return 85;
   uint64_t step=size<=65536?1:127;
   for(uint64_t offset=0;offset<size;offset+=step) {
    uint64_t actual=0,expected=base+tiled_offset(&tile,offset);
    if(argc>1)expected^=1; /* independent comparison must reject corruption */
    if(!gen9_fences_translate(&bank,base+offset,&actual) || actual!=expected)return 87;
    cases++;
   }
   uint64_t actual;
   if(!gen9_fences_translate(&bank,base+size-1,&actual) || actual!=base+tiled_offset(&tile,size-1))return 87;
   cases++;
  }
 }
 printf("%u\n",cases);return 0;
}
'''
    with tempfile.TemporaryDirectory(prefix='cros-tiling-') as tmp:
        src,exe=Path(tmp)/'probe.c',Path(tmp)/'probe.exe'
        src.write_text(shim+defs+'\n'+bodies+main)
        subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'vmm/include'),
                        str(src),str(ROOT/'vmm/src/gen9_fences.c'),'-o',str(exe)],check=True)
        result=subprocess.run([str(exe)],capture_output=True,text=True,timeout=30)
        if result.returncode: raise AssertionError(result.returncode)
        negative=subprocess.run([str(exe),'corrupt'],capture_output=True,timeout=30)
        if negative.returncode!=87: raise AssertionError('Corruption control failed')
    return dict(scope=__doc__.strip(),revision='a4b7ca125cbd',source_sha256=PINS,
                cases_passed=int(result.stdout),negative_control='one-bit oracle corruption rejected')
if __name__=='__main__': print(json.dumps(run(),indent=2))

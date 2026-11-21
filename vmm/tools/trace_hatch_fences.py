"""Execute unchanged pinned i915 fence programming against recording services.

This proves driver transactions, not register reset/readback, detiling or guest GPU behavior.
"""
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[2]
PINS={
    'intel_ggtt_fencing.c':'0a07888fef7f120628b0cc84bc1786c8c370510faa4b0b55d6466531a5e9f2de',
    'intel_ggtt_fencing.h':'eeb1f6e039066badb1c0f3b4ee532010fb35f2db41d6270d6ae2cf7c106524b6',
    'i915_reg.h':'9f7a8fdae0a6d81e6eb88a8202d484c4056c211abd4811d2c9c4e7d50601efd4',
    'uapi-i915_drm.h':'439b0ed38f6946c361fe65f0bcc4d0dce499fd46bd89e3cc09833a13e6ce5abb',
}

def run(model=False):
    sources={}
    for name,pin in PINS.items():
        data=(ROOT/'downloads'/('hatch-'+name)).read_bytes()
        if hashlib.sha256(data).hexdigest()!=pin: raise ValueError('Unexpected source: '+name)
        sources[name]=data.decode()
    source=sources['intel_ggtt_fencing.c']
    start=source.index('static void i965_write_fence_reg(')
    body=source[start:source.index('\n}',start)+2]
    names={'FENCE_REG_GEN6_LO','FENCE_REG_GEN6_HI','GEN6_FENCE_PITCH_SHIFT',
           'FENCE_REG_965_LO','FENCE_REG_965_HI','I965_FENCE_PITCH_SHIFT',
           'I965_FENCE_TILING_Y_SHIFT','I965_FENCE_REG_VALID','I965_FENCE_PAGE','I915_TILING_Y'}
    definitions=[]
    for line in (sources['i915_reg.h']+'\n'+sources['intel_ggtt_fencing.h']+'\n'+sources['uapi-i915_drm.h']).splitlines():
        if line.startswith('#define') and line.split()[1].split('(')[0] in names:
            definitions.append(line)
    if len(definitions)!=len(names): raise ValueError('Missing/duplicate register definitions')
    shim=r'''
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
typedef uint64_t u64;
typedef uint32_t i915_reg_t;
#define _MMIO(x) (x)
#define BIT(x) (1u<<(x))
#define IS_ALIGNED(x,a) (!((x)&((a)-1)))
#define GEM_BUG_ON(x) do {if(x)exit(86);} while(0)
#define GRAPHICS_VER(x) 9
#define pipelined 0
#define upper_32_bits(x) ((uint32_t)((x)>>32))
#define lower_32_bits(x) ((uint32_t)(x))
struct intel_uncore { int unused; };
struct i915_fence_reg { int id; uint32_t tiling,stride,start,size; };
static struct intel_uncore uncore;
static struct intel_uncore *fence_to_uncore(struct i915_fence_reg *f) {(void)f;return &uncore;}
struct event {unsigned write,reg,value;};
static struct event events[5];static unsigned count;static int drop;
#ifdef DEVICE_MODEL
#include "gen9_fences.h"
static struct gen9_fences bank;
#endif
static void record(unsigned w,unsigned r,unsigned v) {
 if(count>=5)exit(87);
 events[count++]=(struct event){w,r,v};
}
static void intel_uncore_write_fw(struct intel_uncore *u,unsigned r,unsigned v) {
 (void)u;if(drop && count==0){drop=0;return;}
#ifdef DEVICE_MODEL
 if(!gen9_fences_access(&bank,true,r,4,true,&v))exit(89);
#endif
 record(1,r,v);
}
static void intel_uncore_posting_read_fw(struct intel_uncore *u,unsigned r) {
 (void)u;
#ifdef DEVICE_MODEL
 uint32_t v;if(!gen9_fences_access(&bank,true,r,4,false,&v))exit(89);
#endif
 record(0,r,0); /* caller discards the posting-read value */
}
'''
    main=r'''
int main(int argc,char **argv) {
 if(argc>1 && argv[1][0]=='b') {
  struct i915_fence_reg bad={0,1,129,0,4096};i965_write_fence_reg(&bad);return 88;
 }
 unsigned cases=0;
 const uint64_t bases[]={0,0x100000,0xffffe000};
 const unsigned pitches[]={128,512,262144};
 for(unsigned id=0;id<32;id++)for(unsigned tiling=0;tiling<3;tiling++)
 for(unsigned b=0;b<3;b++)for(unsigned p=0;p<3;p++)for(unsigned pages=1;pages<=2;pages++) {
#ifdef DEVICE_MODEL
  if(tiling==1 && pitches[p]%512)continue; /* hardware requires tile-X pitch multiple of 512 */
  gen9_fences_reset(&bank,true);
#endif
  struct i915_fence_reg f={id,tiling,pitches[p],bases[b],pages*4096};
  count=0;drop=argc>1 && argv[1][0]=='d';i965_write_fence_reg(&f);
  uint32_t lo=tiling?(uint32_t)f.start+1+(tiling==2?2:0):0;
  uint32_t hi=tiling?(uint32_t)(f.start+(pages-1)*4096)+(f.stride/128-1):0;
  unsigned reg=0x100000+8*id;
  struct event expected[5]={{1,reg,0},{0,reg,0},{1,reg+4,hi},{1,reg,lo},{0,reg,0}};
  if(count!=5)return 87;
  for(unsigned i=0;i<5;i++)if(events[i].write!=expected[i].write ||
     events[i].reg!=expected[i].reg || events[i].value!=expected[i].value)return 87;
#ifdef DEVICE_MODEL
  if(bank.value[id]!=(((uint64_t)hi<<32)|lo))return 89;
  if(gen9_fences_untiled(&bank,f.start,1)!=(tiling==0))return 89;
#endif
  cases++;
 }
 printf("%u\n",cases);return 0;
}
'''
    with tempfile.TemporaryDirectory(prefix='cros-fences-') as temp:
        src,exe=Path(temp)/'probe.c',Path(temp)/'probe.exe'
        src.write_text(shim+'\n'.join(definitions)+'\n'+body+main)
        args=['-DDEVICE_MODEL','-I'+str(ROOT/'vmm/include'),str(ROOT/'vmm/src/gen9_fences.c')] if model else []
        subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror',str(src),*args,'-o',str(exe)],check=True)
        result=subprocess.run([str(exe)],check=True,capture_output=True,text=True,timeout=10)
        cases=int(result.stdout.strip())
        if cases!=(1536 if model else 1728): raise AssertionError('Missing scenarios')
        for arg,expected in [('bad-stride',86),('drop-write',87)]:
            test=subprocess.run([str(exe),arg],capture_output=True,timeout=10)
            if test.returncode!=expected: raise AssertionError((arg,test.returncode))
    return dict(scope=__doc__.strip(),revision='a4b7ca125cbd',source_sha256=PINS,
                cases_passed=cases,device_model=model,negative_controls=['misaligned stride rejected','dropped disable write detected'],
                transaction_order=['write low=0','posting read low','write high','write low','posting read low'])

if __name__=='__main__': print(json.dumps(run(),indent=2))

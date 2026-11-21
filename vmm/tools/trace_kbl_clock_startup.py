"""Trace pinned i915 clock startup under scripted dependency failures.

The harness is deliberately not a PCODE or PLL emulator. Poll outcomes are
test inputs, and MMIO writes never create lock. No guest integration is claimed.
"""
import hashlib
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def checked(name, digest):
    raw = (ROOT / 'downloads' / name).read_bytes()
    if hashlib.sha256(raw).hexdigest() != digest:
        raise ValueError('Unexpected source: ' + name)
    return raw.decode()


def run():
    source = checked('hatch-intel_cdclk.c',
                     '9c4452ebf5d7ca4d11ccd794d15ebf97e89fa03ca500f44be9c8f626d87b446f')
    regs = checked('hatch-i915_reg.h',
                   '9f7a8fdae0a6d81e6eb88a8202d484c4056c211abd4811d2c9c4e7d50601efd4')
    start = source.index('static int skl_cdclk_decimal(')
    functions = source[start:source.index('static void skl_sanitize_cdclk(', start)]
    names = r'(CDCLK_CTL|CDCLK_FREQ_SEL_MASK|CDCLK_FREQ_450_432|CDCLK_FREQ_540|CDCLK_FREQ_337_308|CDCLK_FREQ_675_617|CDCLK_FREQ_DECIMAL_MASK|CDCLK_DIVMUX_CD_OVERRIDE|LCPLL1_CTL|LCPLL_PLL_ENABLE|LCPLL_PLL_LOCK|SKL_PCODE_CDCLK_CONTROL|SKL_CDCLK_\w+|DPLL_CTRL1\w*)'
    defines = '\n'.join(line for line in regs.splitlines()
                        if re.match(r'#define\s+' + names + r'\b', line))
    fixture = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint32_t u32;
enum pipe { INVALID_PIPE };
struct intel_cdclk_config { int cdclk,vco,bypass,voltage_level; };
struct drm_i915_private {
 int drm,uncore,skl_preferred_vco_freq;
 struct { struct { struct intel_cdclk_config hw; } cdclk; } display;
};
#define _MMIO(x) (x)
#define REG_GENMASK(h,l) ((UINT32_MAX>>(31-(h)))&(UINT32_MAX<<(l)))
#define REG_FIELD_PREP(mask,v) ((u32)(v)<<__builtin_ctz(mask))
#define DIV_ROUND_CLOSEST(n,d) (((n)+(d)/2)/(d))
#define SKL_DPLL0 0
#define IS_SKYLAKE(d) ((void)(d),false)
#define fallthrough __attribute__((fallthrough))
static unsigned errors,warnings,writes,posts,requests,notifications,readbacks,wait_set,wait_clear;
static int approval_result,lock_result,unlock_result;
static u32 lcpll,ctrl1,cdclk;
#define drm_WARN_ON(d,c) ((void)(d),(c)?(++warnings,true):false)
#define drm_WARN_ON_ONCE(d,c) drm_WARN_ON(d,c)
#define drm_err(d,...) ((void)(d),(void)++errors)
static u32 *reg(unsigned a) {
 switch(a) { case 0x46010:return &lcpll;case 0x46000:return &cdclk;case 0x6c058:return &ctrl1; }
 assert(!"unexpected register");return NULL;
}
static u32 intel_de_read(struct drm_i915_private *d,unsigned a) { (void)d;return *reg(a); }
static void intel_de_write(struct drm_i915_private *d,unsigned a,u32 v) {
 (void)d;assert(requests && !approval_result);*reg(a)=v;++writes;
}
static void intel_de_rmw(struct drm_i915_private *d,unsigned a,u32 clear,u32 set) {
 intel_de_write(d,a,(intel_de_read(d,a)&~clear)|set);
}
static void intel_de_posting_read(struct drm_i915_private *d,unsigned a) {
 (void)intel_de_read(d,a);++posts;
}
static int intel_de_wait_for_set(struct drm_i915_private *d,unsigned a,u32 mask,int timeout) {
 (void)d;assert(a==0x46010 && mask==(1u<<30) && timeout==5);
 assert(lcpll&(1u<<31));++wait_set;return lock_result;
}
static int intel_de_wait_for_clear(struct drm_i915_private *d,unsigned a,u32 mask,int timeout) {
 (void)d;assert(a==0x46010 && mask==(1u<<30) && timeout==1);
 assert(!(lcpll&(1u<<31)));++wait_clear;return unlock_result;
}
static int skl_pcode_request(int *u,unsigned command,u32 value,u32 mask,u32 reply,int timeout) {
 (void)u;assert(!writes && command==7 && value==3 && mask==1 && reply==1 && timeout==3);
 ++requests;return approval_result;
}
static void snb_pcode_write(int *u,unsigned command,int voltage) {
 (void)u;assert(command==7 && voltage==0);assert(!(cdclk&(1u<<19)));++notifications;
}
static void intel_update_max_cdclk(struct drm_i915_private *d) { (void)d; }
static void intel_update_cdclk(struct drm_i915_private *d) {
 assert(d->display.cdclk.hw.vco==8100000 || d->display.cdclk.hw.vco==8640000);
 ++readbacks; /* Deliberately do not invent physical readback. */
}
static void reset(void) {
 errors=warnings=writes=posts=requests=notifications=readbacks=wait_set=wait_clear=0;
 approval_result=lock_result=unlock_result=0;lcpll=ctrl1=cdclk=0;
}
'''
    exercise = r'''
int main(void) {
 struct intel_cdclk_config desired={337500,8100000,24000,0};
 struct drm_i915_private d={0};
 reset();approval_result=-110;
 skl_set_cdclk(&d,&desired,INVALID_PIPE);
 assert(requests==1 && errors==1 && writes==0 && posts==0 && wait_set==0);
 assert(notifications==0 && readbacks==0 && d.display.cdclk.hw.vco==0);
 puts("PCODE refusal: no clock-register writes, polling or notification");
 for(unsigned alternate=0;alternate<2;alternate++) {
  reset();memset(&d,0,sizeof d);lock_result=-110;
  desired.vco=alternate?8640000:8100000;desired.cdclk=alternate?308571:337500;
  skl_set_cdclk(&d,&desired,INVALID_PIPE);
  assert(errors==1 && warnings==0 && wait_set==1 && wait_clear==0);
  assert(!(lcpll&(1u<<30))); /* Harness never asserted lock. */
  assert(d.display.cdclk.hw.vco==desired.vco && d.skl_preferred_vco_freq==desired.vco);
  assert((ctrl1&15)==(alternate?9u:5u));
  assert(notifications==1 && readbacks==1 && writes==7 && posts==3);
 }
 puts("Both VCO paths: lock timeout still updates cached VCO and reaches notification/readback");
 reset();memset(&d,0,sizeof d);requests=1;unlock_result=-110;
 d.display.cdclk.hw.vco=8100000;lcpll=(1u<<31)|(1u<<30);
 skl_dpll0_disable(&d);
 assert(errors==1 && wait_clear==1 && d.display.cdclk.hw.vco==0);
 assert(lcpll&(1u<<30));
 puts("Unlock timeout: cached VCO clears while scripted lock bit remains set");
}
'''
    with tempfile.TemporaryDirectory(prefix='kbl-clock-startup-') as tmp:
        c = Path(tmp) / 'probe.c'
        exe = Path(tmp) / 'probe.exe'
        c.write_text(fixture + defines + '\n' + functions + exercise)
        subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                        '-Wno-unused-parameter', str(c), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True, timeout=30)


if __name__ == '__main__':
    run()

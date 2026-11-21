"""Execute pinned i915 DP clock arithmetic, not PLL/device emulation.

Run with Python and clang. Requires the three preserved Hatch source files in
downloads. Sources are hash-checked before extracting unchanged C functions.
"""
import hashlib
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PINS = {
    'hatch-intel_dpll_mgr.c': '9e0b5b52f7637202b508e3bb257e61f1c4106126caae47e706a4e3dc414f4441',
    'hatch-intel_display.c': 'fcd79f57b701abf39efb98b48fb008fa68f88dac0d945ac3a307052f98e30e3f',
    'hatch-i915_reg.h': '9f7a8fdae0a6d81e6eb88a8202d484c4056c211abd4811d2c9c4e7d50601efd4',
}


def between(source, start, end):
    first = source.index(start)
    return source[first:source.index(end, first)]


def run():
    sources = {}
    for name, expected in PINS.items():
        raw = (ROOT / 'downloads' / name).read_bytes()
        if hashlib.sha256(raw).hexdigest() != expected:
            raise ValueError(f'Unexpected pinned source: {name}')
        sources[name] = raw.decode()
    regs = sources['hatch-i915_reg.h']
    defines = '\n'.join(line for line in regs.splitlines() if re.match(
        r'#define\s+(DPLL_CTRL1_LINK_RATE_\w+|DATA_LINK_M_N_MASK|DATA_LINK_N_MAX)\b', line))
    display = sources['hatch-intel_display.c']
    functions = between(sources['hatch-intel_dpll_mgr.c'],
                        'static int skl_ddi_lcpll_get_freq(', '\nstatic int skl_compute_dpll(')
    functions += between(display, 'static void\nintel_reduce_m_n_ratio(',
                         '\nstatic void intel_panel_sanitize_ssc(')
    functions += between(display, 'int intel_dotclock_calculate(', '\nint intel_crtc_dotclock(')
    fixture = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
typedef uint32_t u32;
typedef uint16_t u16;
struct intel_dpll_hw_state { u32 ctrl1; };
struct intel_shared_dpll { int unused; };
struct drm_i915_private { int drm; };
struct intel_link_m_n { u32 tu, data_m, data_n, link_m, link_n; };
static unsigned warnings;
#define drm_WARN(d,c,...) ((void)(d), (void)((c) ? ++warnings : 0))
#define REG_GENMASK(h,l) ((UINT32_MAX >> (31-(h))) & (UINT32_MAX << (l)))
#define mul_u32_u32(a,b) ((uint64_t)(a)*(uint32_t)(b))
#define div_u64(a,b) ((a)/(b))
#define DIV_ROUND_UP_ULL(a,b) (((a)+(b)-1)/(b))
#define min_t(t,a,b) ((t)(a)<(t)(b)?(t)(a):(t)(b))
/* These branches are outside the fixed-N, non-FEC fixture. Never fake them. */
static u32 roundup_pow_of_two(u32 v) { (void)v; abort(); }
static u32 intel_dp_mode_to_fec_clock(u32 v) { (void)v; abort(); }
'''
    exercise = r'''
int main(void) {
    /* PRM DPLL_CTRL1 codes 0..5, converted to DP symbol-clock kHz. */
    const unsigned rates[]={540000,270000,162000,324000,216000,432000};
    const unsigned pixels[]={25175,40000,65000,148500};
    struct drm_i915_private i915={0};
    unsigned cases=0;
    for(unsigned code=0;code<8;code++) {
        struct intel_dpll_hw_state state={code<<1};
        unsigned rate=skl_ddi_lcpll_get_freq(&i915,NULL,&state);
        if(code>=6) { assert(rate==0); continue; }
        assert(rate==rates[code]);
        for(unsigned p=0;p<4;p++)for(unsigned lanes=1;lanes<=4;lanes*=2) {
            if(pixels[p]*24>rate*lanes*8)continue;
            struct intel_link_m_n mn={0};
            intel_link_compute_m_n(24,lanes,pixels[p],rate,&mn,false);
            assert(mn.tu==64 && mn.link_n==0x80000);
            assert(mn.link_m==((uint64_t)pixels[p]*0x80000/rate));
            unsigned decoded=intel_dotclock_calculate(rate,&mn);
            uint64_t product=(uint64_t)mn.link_m*rate;
            assert(decoded==product/mn.link_n+(product%mn.link_n!=0));
            assert(decoded<=pixels[p] && pixels[p]-decoded<=1);
            assert(decoded!=rate);
            assert(mn.data_m<=0xffffff && mn.data_n<=0xffffff);
            ++cases;
        }
        printf("DPLL code %u: symbol clock %u kHz\n",code,rate);
    }
    assert(warnings==2); /* Reserved codes warn; zero is not a working clock. */
    struct intel_link_m_n missing={.link_m=1};
    assert(intel_dotclock_calculate(270000,&missing)==0);
    printf("%u DP M/N fixtures passed; reserved rates and zero-N observed\n",cases);
}
'''
    with tempfile.TemporaryDirectory(prefix='crosbox-dp-clock-') as tmp:
        cfile = Path(tmp) / 'probe.c'
        exe = Path(tmp) / 'probe.exe'
        cfile.write_text(fixture + defines + '\n' + functions + exercise)
        subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra',
                        '-Werror', '-Wno-unused-parameter', str(cfile), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True, timeout=30)


if __name__ == '__main__':
    run()

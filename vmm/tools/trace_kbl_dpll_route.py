"""Run unchanged pinned i915 clock-routing writes against the host device model."""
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
    source = checked('hatch-intel_ddi.c',
                     'b28e61f03740894b9e9575c23d3cac7eca948b46c02d7c056804ad3a19f7390c')
    regs = checked('hatch-i915_reg.h',
                   '9f7a8fdae0a6d81e6eb88a8202d484c4056c211abd4811d2c9c4e7d50601efd4')
    start = source.index('static void skl_ddi_enable_clock(')
    functions = source[start:source.index('static bool skl_ddi_is_clock_enabled(', start)]
    defines = '\n'.join(line for line in regs.splitlines()
                        if re.match(r'#define\s+DPLL_CTRL2(?:\s|_DDI_)', line))
    fixture = r'''
#include "kbl_dpll_route.h"
#include <assert.h>
#include <stdio.h>
enum port { PORT_A, PORT_B, PORT_C, PORT_D, PORT_E };
struct drm_i915_private {
    int drm;
    struct { struct { int lock; } dpll; } display;
    struct kbl_dpll_route route;
};
struct pll_info { unsigned id; };
struct intel_shared_dpll { const struct pll_info *info; };
struct intel_crtc_state { const struct intel_shared_dpll *shared_dpll; };
struct intel_encoder { struct { struct drm_i915_private *dev; } base; enum port port; };
#define to_i915(x) (x)
#define drm_WARN_ON(d,c) ((void)(d),(c))
#define _MMIO(x) (x)
static void mutex_lock(int *l) { assert(!*l);*l=1; }
static void mutex_unlock(int *l) { assert(*l);*l=0; }
static void intel_de_rmw(struct drm_i915_private *i,unsigned a,unsigned clear,unsigned set) {
    assert(i->display.dpll.lock);
    uint32_t v=0;
    assert(kbl_dpll_route_access(&i->route,true,a,4,false,&v));
    v=(v&~clear)|set;
    assert(kbl_dpll_route_access(&i->route,true,a,4,true,&v));
}
'''
    exercise = r'''
int main(void) {
    struct drm_i915_private i={0};
    assert(kbl_dpll_route_reset(&i.route,KBL_ROUTE_GLOBAL));
    for(unsigned p=0;p<5;p++)for(unsigned id=0;id<4;id++) {
        struct intel_encoder e={{&i},(enum port)p};
        struct pll_info info={id};struct intel_shared_dpll pll={&info};
        struct intel_crtc_state state={&pll};
        uint32_t before=i.route.ctrl2,mask=(7u<<(p*3))|(1u<<(15+p));
        unsigned selected=99;bool off=true;
        skl_ddi_enable_clock(&e,&state);
        assert(kbl_dpll_route_port(&i.route,p,&selected,&off));assert(selected==id && !off);
        assert((before&~mask)==(i.route.ctrl2&~mask));
        skl_ddi_disable_clock(&e);
        assert(kbl_dpll_route_port(&i.route,p,&selected,&off));assert(selected==id && off);
        skl_ddi_enable_clock(&e,&state);
        assert(kbl_dpll_route_port(&i.route,p,&selected,&off));assert(selected==id && !off);
        assert(!i.display.dpll.lock);
    }
    puts("20 original i915 port/PLL enable-disable-reenable sequences passed");
}
'''
    with tempfile.TemporaryDirectory(prefix='kbl-route-source-') as tmp:
        c = Path(tmp) / 'probe.c'
        exe = Path(tmp) / 'probe.exe'
        c.write_text(fixture + defines + '\n' + functions + exercise)
        subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                        '-I', str(ROOT / 'vmm/include'), str(c),
                        str(ROOT / 'vmm/src/kbl_dpll_route.c'), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True, timeout=30)


if __name__ == '__main__':
    run()

"""Original i915 power-well query against the component's actual register state."""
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
    source = checked('hatch-intel_display_power_well.c',
                     '1e3a42a80d989fbe013e52f7ad97f05139b0bb2287a661db9c39fc2c41168df1')
    regs = checked('hatch-i915_reg.h',
                   '9f7a8fdae0a6d81e6eb88a8202d484c4056c211abd4811d2c9c4e7d50601efd4')
    start = source.index('static bool hsw_power_well_enabled(')
    function = source[start:source.index('\n}', start)+2]
    defines = '\n'.join(line for line in regs.splitlines()
                        if re.match(r'#define\s+HSW_PWR_WELL_CTL(?:1|2|_REQ|_STATE)\b', line))
    fixture = r'''
#include "kbl_power_well.h"
#include <assert.h>
#include <stdio.h>
typedef uint32_t u32;
struct drm_i915_private { struct kbl_power_well power; };
enum i915_power_well_id { SKL_DISP_PW_1,SKL_DISP_PW_MISC_IO,OTHER };
struct i915_power_well_regs { unsigned driver,bios; };
struct ops { const struct i915_power_well_regs *regs; };
struct desc { const struct ops *ops; };
struct instance { enum i915_power_well_id id; struct { int idx; } hsw; };
struct i915_power_well { const struct desc *desc;struct instance instance; };
#define i915_power_well_instance(w) (&(w)->instance)
#define DISPLAY_VER(d) ((void)(d),9)
#define IS_BROXTON(d) ((void)(d),false)
#define _MMIO(x) (x)
static u32 intel_de_read(struct drm_i915_private *d,unsigned a) {
    u32 v=0;assert(kbl_power_well_access(&d->power,a,4,false,&v));return v;
}
static void write_reg(struct drm_i915_private *d,unsigned a,u32 v) {
    assert(kbl_power_well_access(&d->power,a,4,true,&v));
}
'''
    exercise = r'''
int main(void) {
    const unsigned indices[]={0,1,2,3,4,14,15};
    const struct i915_power_well_regs regs={HSW_PWR_WELL_CTL2,HSW_PWR_WELL_CTL1};
    const struct ops ops={&regs};const struct desc desc={&ops};
    for(unsigned w=0;w<7;w++) {
        struct drm_i915_private d;
        kbl_power_well_init(&d.power);assert(kbl_power_well_fuses(&d.power,true,false));
        struct i915_power_well well={&desc,{w==KBL_PW1?SKL_DISP_PW_1:w==KBL_MISC?SKL_DISP_PW_MISC_IO:OTHER,{indices[w]}}};
        u32 base=0,request=HSW_PWR_WELL_CTL_REQ(indices[w]);
        if(w==KBL_PW2) {
            base=HSW_PWR_WELL_CTL_REQ(14);write_reg(&d,regs.bios,base);
            assert(kbl_power_well_complete(&d.power,KBL_PW1,true));
            assert(kbl_power_well_fuses(&d.power,true,true));
        }
        assert(!hsw_power_well_enabled(&d,&well));
        write_reg(&d,regs.driver,request);assert(!hsw_power_well_enabled(&d,&well));
        assert(kbl_power_well_complete(&d.power,w,true));assert(hsw_power_well_enabled(&d,&well));
        write_reg(&d,regs.bios,base|request);write_reg(&d,regs.driver,0);
        assert(hsw_power_well_enabled(&d,&well)==(w==KBL_MISC || w==KBL_PW1));
        assert(intel_de_read(&d,regs.driver)&HSW_PWR_WELL_CTL_STATE(indices[w]));
        assert(kbl_power_well_external(&d.power,1u<<w));write_reg(&d,regs.bios,base);
        assert(!hsw_power_well_enabled(&d,&well));
        assert(intel_de_read(&d,regs.driver)&HSW_PWR_WELL_CTL_STATE(indices[w]));
        assert(kbl_power_well_external(&d.power,0));assert(kbl_power_well_complete(&d.power,w,false));
        assert(!hsw_power_well_enabled(&d,&well));
    }
    puts("Original i915 queries: seven resources, pending state, BIOS workaround and external ownership passed");
}
'''
    with tempfile.TemporaryDirectory(prefix='kbl-well-source-') as tmp:
        c = Path(tmp) / 'probe.c'
        exe = Path(tmp) / 'probe.exe'
        c.write_text(fixture + defines + '\n' + function + exercise)
        subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                        '-I', str(ROOT / 'vmm/include'), str(c),
                        str(ROOT / 'vmm/src/kbl_power_well.c'), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True, timeout=30)


if __name__ == '__main__':
    run()

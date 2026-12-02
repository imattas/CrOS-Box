"""Eve source consumption of configured memory; not a KBL device/reset profile."""
import hashlib
import json
import re
import subprocess
import tempfile
from pathlib import Path
from trace_hatch_stolen import ROOT, run as stolen

PINS = {
    'intel_ggtt.c': '5462908bbe67314f621014bd90cb78e81a4d2f59d6eeb4e1a0ddc75035af971a',
    'i915_reg.h': 'c18cf02b0714207acb3487c7baa7c857091ec4b65af368a313b616de5c5b3f0f',
    'i915_drm.h': '1ab864d6ac8716f512e7db5333cdbb2653c08276ff952c7c3848a9d78075a5c0',
}


def run():
    sources = {}
    for name, digest in PINS.items():
        raw = (ROOT / 'downloads' / ('eve-' + name)).read_bytes()
        if hashlib.sha256(raw).hexdigest() != digest:
            raise ValueError('Unexpected source: ' + name)
        sources[name] = raw.decode()
    source = sources['intel_ggtt.c']
    funcs = '\n'.join(re.search(r'^static [^;{}]*?\b' + name + r'\(.*?^\}',
                              source, re.M | re.S)[0]
                      for name in ('gen8_get_total_gtt_size', 'gen8_ggtt_invalidate'))
    defines = []
    for name in ('BDW_GMCH_GGMS_SHIFT', 'BDW_GMCH_GGMS_MASK',
                 'GFX_FLSH_CNTL_GEN6', 'GFX_FLSH_CNTL_EN'):
        defines.append(next(line for text in sources.values() for line in text.splitlines()
                            if line.startswith('#define') and line.split()[1] == name))
    harness = r'''
#include <stdint.h>
#include <assert.h>
typedef uint16_t u16;
#define _MMIO(x) (x)
struct intel_uncore {unsigned writes,offset,value;};
struct intel_gt {struct intel_uncore *uncore;};
struct i915_ggtt {struct {struct intel_gt *gt;} vm;};
static void intel_uncore_write_fw(struct intel_uncore *u,unsigned reg,unsigned value) {
 u->writes++;u->offset=reg;u->value=value;
}
'''
    harness += '\n'.join(defines) + '\n' + funcs
    harness += r'''
int main(void) {
 for(unsigned ggc=0;ggc<65536;ggc++) {
  unsigned field=(ggc>>6)&3;
  unsigned expected=field ? (1u<<field)*1048576 : 0;
  assert(gen8_get_total_gtt_size((u16)ggc)==expected);
 }
 struct intel_uncore u={0};
 struct intel_gt gt={&u};
 struct i915_ggtt g={.vm={&gt}};
 gen8_ggtt_invalidate(&g);
 assert(u.writes==1 && u.offset==0x101008 && u.value==1);
 gen8_ggtt_invalidate(&g);
 assert(u.writes==2 && u.offset==0x101008 && u.value==1);
 return 0;
}
'''
    with tempfile.TemporaryDirectory(prefix='eve-memory-') as tmp:
        src, exe = Path(tmp) / 'probe.c', Path(tmp) / 'probe.exe'
        src.write_text(harness)
        subprocess.run(['clang', '-std=c17', '-Wall', '-Wextra', '-Werror', str(src), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
    return dict(scope=__doc__, source_revision='ca5ac6161115', source_sha256=PINS,
                stolen_decoder=stolen(False, 'eve'), configured_cml_owner=stolen(True, 'eve'),
                ggms_word_inputs_passed=65536,
                invalidate_requests={'calls': 2, 'writes': 2, 'offset': '0x101008', 'value': 1,
                                     'hardware_completion': 'not modeled or inferred'})


if __name__ == '__main__':
    print(json.dumps(run(), indent=2))

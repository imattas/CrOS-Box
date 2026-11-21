"""Execute pinned i915 mailbox acceptance logic with explicit response fixtures.

This is not a PCU emulator. Scripted responses test what the driver accepts,
not what real hardware is permitted to return.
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
    source = checked('hatch-intel_pcode.c',
                     '21be7349cab2993b9c4e6e4f72dd95fa942dd8f982a47bbff8d15f7f92743921')
    regs = checked('hatch-i915_reg.h',
                   '9f7a8fdae0a6d81e6eb88a8202d484c4056c211abd4811d2c9c4e7d50601efd4')
    functions = source[source.index('static int gen6_check_mailbox_status('):
                       source.index('int snb_pcode_read(')]
    start = source.index('static bool skl_pcode_try_request(')
    functions += source[start:source.index('/**', start)]
    defines = '\n'.join(line for line in regs.splitlines()
                        if re.match(r'#define\s+GEN(?:6|7|11)_PCODE_\w+', line))
    fixture = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <errno.h>
typedef uint32_t u32;
struct i915 { int sb_lock; };
struct intel_uncore { struct i915 *i915; };
#define _MMIO(x) (x)
#define GRAPHICS_VER(d) ((void)(d),9)
#define lockdep_assert_held(l) assert(*(l))
static unsigned unexpected,reads,writes,polls;
#define MISSING_CASE(v) ((void)(v),(void)++unexpected)
static u32 mailbox,data,data1,response,status;
static bool timeout;
static u32 intel_uncore_read_fw(struct intel_uncore *u,unsigned a) {
 (void)u;++reads;
 if(a==0x138124)return mailbox;
 assert(polls && !timeout);
 if(a==0x138128)return data;
 assert(a==0x13812c);return data1;
}
static void intel_uncore_write_fw(struct intel_uncore *u,unsigned a,u32 v) {
 (void)u;assert(!(mailbox&(1u<<31)));
 switch(writes++) {
 case 0: assert(a==0x138128 && v==3);data=v;break;
 case 1: assert(a==0x13812c && v==0);data1=v;break;
 case 2: assert(a==0x138124 && v==0x80000007);mailbox=v;break;
 default: assert(!"unexpected write");
 }
}
static int __intel_wait_for_register_fw(struct intel_uncore *u,unsigned a,u32 mask,u32 expected,
                                       int fast,int slow,u32 *out) {
 (void)u;assert(writes==3 && a==0x138124 && mask==(1u<<31) && expected==0);
 assert(fast==500 && slow==0);++polls;
 if(timeout)return 1;
 /* Explicit fault/response injection, never a modeled hardware completion. */
 mailbox=status;data=response;*out=mailbox;return 0;
}
static void reset(void) {
 unexpected=reads=writes=polls=0;mailbox=data=data1=response=status=0;timeout=false;
}
'''
    exercise = r'''
int main(void) {
 struct i915 device={1};struct intel_uncore u={&device};u32 result=0;
 reset();mailbox=1u<<31;
 assert(!skl_pcode_try_request(&u,7,3,1,1,&result));
 assert((int32_t)result==-EAGAIN && writes==0 && polls==0);
 reset();timeout=true;
 assert(!skl_pcode_try_request(&u,7,3,1,1,&result));
 assert((int32_t)result==-ETIMEDOUT && writes==3 && reads==1 && mailbox==0x80000007);
 reset();response=0;
 assert(!skl_pcode_try_request(&u,7,3,1,1,&result));assert(result==0 && writes==3);
 reset();response=1;
 assert(skl_pcode_try_request(&u,7,3,1,1,&result));assert(result==0);
 reset();response=3;
 assert(skl_pcode_try_request(&u,7,3,1,1,&result));assert(result==0);
 puts("Busy and timeout reject; transport success alone does not acknowledge; echoed request passes mask");
 reset();response=1;status=3;
 assert(!skl_pcode_try_request(&u,7,3,1,1,&result));assert((int32_t)result==-EINVAL);
 reset();response=1;status=7;
 assert(skl_pcode_try_request(&u,7,3,1,1,&result));assert(result==0 && unexpected==1);
 puts("Known illegal-data status rejects; unknown status warns but can still be accepted");
}
'''
    with tempfile.TemporaryDirectory(prefix='kbl-pcode-source-') as tmp:
        c = Path(tmp) / 'probe.c'
        exe = Path(tmp) / 'probe.exe'
        c.write_text(fixture + defines + '\n' + functions + exercise)
        subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                        str(c), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True, timeout=30)


if __name__ == '__main__':
    run()

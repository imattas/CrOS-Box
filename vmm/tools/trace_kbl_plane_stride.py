"""Compare pinned i915 linear stride encoding with actual plane-row fetches.

Host source execution with explicit linear-framebuffer fixtures, not a guest boot.
Run with Python and clang; needs downloads/hatch-skl_universal_plane.c.
"""
import hashlib
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PIN = 'dcbb9ff32102ce3f21032815666b3e8ebaa0e6ca6d1d0b99e83db308168a5d26'


def run():
    raw = (ROOT / 'downloads/hatch-skl_universal_plane.c').read_bytes()
    if hashlib.sha256(raw).hexdigest() != PIN:
        raise ValueError('Unexpected pinned i915 plane source')
    source = raw.decode()
    start = source.index('static unsigned int skl_plane_stride_mult(')
    stop = source.index('\nstatic void\nskl_plane_disable_arm', start)
    functions = source[start:stop]
    fixture = r'''
#include "kbl_plane_fetch.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
typedef uint32_t u32;
struct format { uint8_t num_planes; };
struct drm_framebuffer { const struct format *format; bool linear; };
struct intel_plane_state {
    struct { const struct drm_framebuffer *fb; unsigned rotation; } hw;
    struct { struct { u32 scanout_stride; } color_plane[1]; } view;
};
static bool is_surface_linear(const struct drm_framebuffer *f,int c) { assert(c==0);return f->linear; }
static bool drm_rotation_90_or_270(unsigned r) { assert(r==0);return false; }
static unsigned intel_tile_height(const struct drm_framebuffer *f,int c) { (void)f;(void)c;abort(); }
static unsigned intel_tile_width_bytes(const struct drm_framebuffer *f,int c) { (void)f;(void)c;abort(); }
'''
    exercise = r'''
static bool policy(void *c,uint64_t a,size_t n,bool w) { (void)c;assert(!w);return a+n<=65536; }
int main(void) {
    struct gen9_gtt_window *g=gen9_gtt_window_create(2097152);assert(g);
    static unsigned char ram[65536],out[64];
    struct guest_memory m={ram,sizeof ram};
    for(unsigned j=0;j<65536;j++)ram[j]=(unsigned char)(j*13+(j>>9));
    for(unsigned j=0;j<10;j++) {
        uint64_t pte=(uint64_t)(10-j)*4096+1;
        assert(gen9_gtt_window_access(g,0x800000+(64+j)*8,8,true,&pte));
    }
    const struct format format={1};const struct drm_framebuffer fb={&format,true};
    struct intel_plane_state state={.hw={&fb,0}};
    for(unsigned i=1;i<=512;i++) {
        state.view.color_plane[0].scanout_stride=i*64;
        u32 encoded=skl_plane_stride(&state,0);assert(encoded==i);
        struct kbl_plane_snapshot s={0x84002000,encoded,0x1000f,0,0x40000};
        assert(kbl_plane_fetch_line(&s,g,&m,1,out,sizeof out,policy,NULL));
        for(unsigned j=0;j<64;j++) {
            unsigned a=i*64+j;
            assert(out[j]==ram[(10-a/4096)*4096+a%4096]);
        }
    }
    gen9_gtt_window_destroy(g);
    puts("512 original i915 stride encodings drove correct GGTT-backed pixel rows");
}
'''
    with tempfile.TemporaryDirectory(prefix='crosbox-plane-stride-') as tmp:
        cfile = Path(tmp) / 'probe.c'
        exe = Path(tmp) / 'probe.exe'
        cfile.write_text(fixture + functions + exercise)
        subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                        '-I', str(ROOT / 'vmm/include'), str(cfile),
                        *[str(ROOT / 'vmm/src' / f) for f in
                          ('kbl_plane_fetch.c', 'gen9_gtt_window.c', 'gen9_gtt.c', 'boot.c')],
                        '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True, timeout=30)


if __name__ == '__main__':
    run()

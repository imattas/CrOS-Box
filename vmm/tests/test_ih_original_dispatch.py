"""Unchanged original IH decoder/dispatcher/SDMA handler, host ABI fixture.

Kernel allocation, tracing, KFD and fence scheduling are not emulated here.
The fence callback observes actual model-written memory and records its route.
"""
import hashlib
from pathlib import Path
import subprocess
import unittest
from test_ih_original_decoder import ROOT, SOURCE, SHA256

PINS = {
    'amdgpu_ih.c': SHA256,
    'sdma_v4_0.c': '26fabc51a9925945dfa2332888b81dd59046b144b4433cabb9c2319c6dd5d7a9',
    'amdgpu_irq.c': '78a685ab141a3bd99bec460fc8c67becc49552271fdf449cbf173419342ee258',
    'soc15_ih_clientid.h': '2dd2345bebcdaffb055620ba05dbdb577b26b694fce34744b4e3319eec236575',
    'irqsrcs_sdma0_4_0.h': 'c0215fa8740e4f7a7bfe6708bd45ea07b860fe954091fd698b07a85569b44137',
}

PRELUDE = r'''
#include "amd_ih_transport.h"
#include "amd_sdma.h"
#include "zork-kernel-soc15_ih_clientid.h"
#include "zork-kernel-irqsrcs_sdma0_4_0.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
typedef uint32_t u32;typedef uint64_t u64;
#define DRM_DEBUG(...) ((void)0)
#define DRM_ERROR(...) ((void)0)
#define trace_amdgpu_iv(...) ((void)0)
#define IP_VERSION(a,b,c) (((a)<<16)|((b)<<8)|(c))
#define SDMA0_HWIP 0
#define AMDGPU_IRQ_CLIENTID_MAX 32
#define AMDGPU_MAX_IRQ_SRC_ID 256
#define AMDGPU_IRQ_CLIENTID_LEGACY 0
struct amdgpu_ih_ring { uint32_t *ring,rptr;uint64_t processed_timestamp; };
struct amdgpu_iv_entry {
    struct amdgpu_ih_ring *ih;const uint32_t *iv_entry;
    uint32_t client_id,src_id,ring_id,vmid,vmid_src;
    uint64_t timestamp;uint32_t timestamp_src,pasid,node_id,src_data[4];
};
struct amdgpu_device;struct amdgpu_irq_src;
struct amdgpu_irq_src_funcs {
    int (*process)(struct amdgpu_device *,struct amdgpu_irq_src *,struct amdgpu_iv_entry *);
};
struct amdgpu_irq_src { const struct amdgpu_irq_src_funcs *funcs; };
struct amdgpu_ring { uint8_t *fence;unsigned calls; };
struct amdgpu_device {
    struct { struct amdgpu_ih_ring ih;unsigned virq[256];void *domain;
        struct { struct amdgpu_irq_src **sources; } client[32]; } irq;
    struct { struct { struct amdgpu_ring ring,page; } instance[8]; } sdma;
    uint32_t version;
};
static uint32_t le32_to_cpu(uint32_t v) {
    uint8_t *p=(uint8_t *)&v;return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static uint32_t amdgpu_ip_version(struct amdgpu_device *d,unsigned ip,unsigned instance) { return d->version; }
/* Observers/stubs for kernel services outside the isolated contract. */
static void generic_handle_domain_irq(void *d,unsigned id) { assert(0); }
static void amdgpu_amdkfd_interrupt(struct amdgpu_device *d,const uint32_t *iv) { }
static bool amdgpu_ih_ts_after(uint64_t a,uint64_t b) { return false; }
static void amdgpu_fence_process(struct amdgpu_ring *r) {
    assert(r->fence && r->fence[0]==0x44 && r->fence[1]==0x33 &&
        r->fence[2]==0x22 && r->fence[3]==0x11);r->calls++;
}
void amdgpu_ih_decode_iv_helper(struct amdgpu_device *,struct amdgpu_ih_ring *,struct amdgpu_iv_entry *);
static void amdgpu_ih_decode_iv(struct amdgpu_device *d,struct amdgpu_iv_entry *e) {
    amdgpu_ih_decode_iv_helper(d,e->ih,e);
}
'''

HARNESS = r'''
struct fixture {
    uint32_t backing[256];struct amdgpu_device dev;
    struct amd_ih_transport transport;struct amd_ih_event event;unsigned corrupt;
};
static bool write_dma(void *ctx,uint64_t a,const void *in,size_t n) {
    struct fixture *f=ctx;if(a>=sizeof f->backing || n>sizeof f->backing-a)return false;
    memcpy((uint8_t *)f->backing+a,in,n);return true;
}
static bool read_dma(void *ctx,uint64_t a,void *out,size_t n) {
    struct fixture *f=ctx;if(a>=sizeof f->backing || n>sizeof f->backing-a)return false;
    memcpy(out,(uint8_t *)f->backing+a,n);return true;
}
static bool deliver(void *ctx) {
    struct fixture *f=ctx;assert(f->backing[192]==32);
    amdgpu_irq_dispatch(&f->dev,&f->dev.irq.ih);return true;
}
static bool trap(void *ctx,uint32_t context) {
    struct fixture *f=ctx;uint8_t bytes[32];
    if(!amd_ih_sdma41_gfx_route(&f->event,context))return false;
    if(f->corrupt==1)f->event.client_id=31;
    if(f->corrupt==2)f->event.source_id=223;
    if(f->corrupt==3)f->event.ring_id=1;
    return amd_ih_event_encode(&f->event,bytes) &&
        amd_ih_transport_publish(&f->transport,bytes,true)==AMD_IH_OK;
}
int main(int argc,char **argv) {
    for(unsigned revision=0;revision<2;revision++) {
        struct fixture f={0};f.corrupt=argc>1?(unsigned)(argv[1][0]-'0'):0;
        f.dev.version=IP_VERSION(4,1,revision);
        f.dev.irq.ih.ring=f.backing+64;
        f.dev.sdma.instance[0].ring.fence=(uint8_t *)f.backing+128;
        f.dev.sdma.instance[0].page.fence=(uint8_t *)f.backing+128;
        const struct amdgpu_irq_src_funcs funcs={sdma_v4_0_process_trap_irq};
        struct amdgpu_irq_src source={&funcs};struct amdgpu_irq_src *sources[256]={0};
        /* Registration selected by original sdma_v4_0_sw_init. */
        sources[SDMA0_4_0__SRCID__SDMA_TRAP]=&source;
        f.dev.irq.client[SOC15_IH_CLIENTID_SDMA0].sources=sources;
        f.event.timestamp=1234;f.event.pasid=42; /* explicit host fixture */
        assert(amd_ih_transport_init(&f.transport,256,256,768,0,0,&f,write_dma,deliver));
        struct amd_sdma d={.context=&f,.read=read_dma,.write=write_dma,.trap_context=&f,.trap=trap};
        const uint8_t commands[]={5,0,0,0,128,0,0,0,0,0,0,0,0x44,0x33,0x22,0x11,6,0,0,0,0x78,0x56,0x34,0x02};
        size_t done=0;assert(amd_sdma_execute(&d,commands,sizeof commands,&done)==AMD_SDMA_OK && done==24);
        assert(f.dev.irq.ih.rptr==32 && f.event.source_data[0]==0x02345678);
        if(f.dev.sdma.instance[0].ring.calls!=1 || f.dev.sdma.instance[0].page.calls) {
            fputs("original SDMA dispatch route mismatch\n",stderr);return 1;
        }
        for(unsigned i=1;i<8;i++)assert(!f.dev.sdma.instance[i].ring.calls && !f.dev.sdma.instance[i].page.calls);
    }
    puts("Original IH dispatcher selects SDMA0 GFX fence after real model DMA (4.1.0/4.1.1)");return 0;
}
'''


def function(text, signature):
    start = text.index(signature)
    end = text.index('\n}', start) + 2
    return text[start:end] + '\n'


class OriginalIhDispatch(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        sources = {}
        for name, digest in PINS.items():
            raw = (ROOT / 'downloads' / ('zork-kernel-' + name)).read_bytes()
            if hashlib.sha256(raw).hexdigest() != digest:
                raise AssertionError('Pinned source changed: ' + name)
            sources[name] = raw.decode()
        code = PRELUDE
        for filename, signature in [
            ('amdgpu_ih.c', 'void amdgpu_ih_decode_iv_helper('),
            ('sdma_v4_0.c', 'static int sdma_v4_0_irq_id_to_seq('),
            ('sdma_v4_0.c', 'static int sdma_v4_0_process_trap_irq('),
            ('amdgpu_irq.c', 'void amdgpu_irq_dispatch('),
        ]:
            code += function(sources[filename], signature)
        build = ROOT / 'vmm/build'
        build.mkdir(exist_ok=True)
        probe = build / 'ih-original-dispatch.c'
        probe.write_text(code + HARNESS)
        cls.exe = build / 'ih-original-dispatch.exe'
        subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                        '-Wno-unused-parameter', '-I' + str(ROOT / 'vmm/include'),
                        '-I' + str(ROOT / 'downloads'), str(probe),
                        str(ROOT / 'vmm/src/amd_ih_transport.c'), str(ROOT / 'vmm/src/amd_sdma.c'),
                        '-o', str(cls.exe)], check=True, timeout=30)

    def test_original_dispatch(self):
        subprocess.run([str(self.exe)], check=True, timeout=5)

    def test_wrong_client_source_and_ring(self):
        for corruption in ('1', '2', '3'):
            with self.subTest(corruption=corruption):
                result = subprocess.run([str(self.exe), corruption], capture_output=True, timeout=5)
                self.assertEqual(result.returncode, 1)
                self.assertIn(b'original SDMA dispatch route mismatch', result.stderr)


if __name__ == '__main__':
    unittest.main()

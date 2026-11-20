"""Host-side oracle: original pinned IH decoder consumes our event encoding.

The extracted function is unchanged. This is not execution of the guest driver
in ChromeOS, nor validation of a physical GPU event's metadata provenance.
"""
import hashlib
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'downloads/zork-kernel-amdgpu_ih.c'
SHA256 = '3a68d06ccbc7447f86b2aac4b24c90aa5d1fa509f4f033abd77eae73a03205b3'

PRELUDE = r'''
#include "amd_ih_transport.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>
typedef uint32_t u32;
typedef uint64_t u64;
struct amdgpu_device { int unused; };
struct amdgpu_ih_ring { uint32_t *ring; uint32_t rptr; };
struct amdgpu_iv_entry {
    uint32_t client_id,src_id,ring_id,vmid,vmid_src;
    uint64_t timestamp;
    uint32_t timestamp_src,pasid,node_id,src_data[4];
};
static uint32_t le32_to_cpu(uint32_t value) {
    const uint8_t *p=(const uint8_t *)&value;
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
'''
HARNESS = r'''
static uint32_t random_word(uint32_t *s) { *s^=*s<<13;*s^=*s>>17;*s^=*s<<5;return *s; }
int main(int argc,char **argv) {
    (void)argv;
    uint32_t seed=0x198ad57;
    for(unsigned i=0;i<4096;i++) {
        struct amd_ih_event e={0};
        e.client_id=random_word(&seed)&255;e.source_id=random_word(&seed)&255;
        e.ring_id=random_word(&seed)&255;e.vmid=random_word(&seed)&15;
        e.vmid_source=i&1;e.timestamp_source=(i>>1)&1;
        e.timestamp=((uint64_t)(random_word(&seed)&65535)<<32)|random_word(&seed);
        e.pasid=random_word(&seed)&65535;e.node_id=random_word(&seed)&255;
        for(unsigned j=0;j<4;j++)e.source_data[j]=random_word(&seed);
        uint32_t backing[24];memset(backing,0xcc,sizeof backing);
        uint8_t *encoded=(uint8_t *)backing+32;
        assert(amd_ih_event_encode(&e,encoded));
        if(argc>1)encoded[0]^=1;
        struct amdgpu_ih_ring ring={backing,32};struct amdgpu_iv_entry got={0};
        amdgpu_ih_decode_iv_helper(NULL,&ring,&got);
        if(got.client_id!=e.client_id || got.src_id!=e.source_id ||
           got.ring_id!=e.ring_id || got.vmid!=e.vmid || got.vmid_src!=e.vmid_source ||
           got.timestamp!=e.timestamp || got.timestamp_src!=e.timestamp_source ||
           got.pasid!=e.pasid || got.node_id!=e.node_id ||
           memcmp(got.src_data,e.source_data,sizeof e.source_data) || ring.rptr!=64) {
            fputs("original IH decoder mismatch\n",stderr);return 1;
        }
        for(unsigned j=0;j<8;j++)assert(backing[j]==0xcccccccc && backing[j+16]==0xcccccccc);
    }
    /* Independent exact-byte endpoint vector and rejection atomicity. */
    struct amd_ih_event max={255,255,255,15,1,UINT64_C(0xffffffffffff),1,65535,255,{0,1,0x80000000,UINT32_MAX}};
    const uint8_t expected[32]={255,255,255,0x8f,255,255,255,255,255,255,0,0x80,
        255,255,255,0,0,0,0,0,1,0,0,0,0,0,0,0x80,255,255,255,255};
    uint8_t out[32];assert(amd_ih_event_encode(&max,out) && !memcmp(out,expected,32));
    uint32_t *fields[]={&max.client_id,&max.source_id,&max.ring_id,&max.vmid,
        &max.vmid_source,&max.timestamp_source,&max.pasid,&max.node_id};
    for(unsigned i=0;i<8;i++) {
        uint32_t saved=*fields[i];*fields[i]=saved+1;
        assert(!amd_ih_event_encode(&max,out) && !memcmp(out,expected,32));*fields[i]=saved;
    }
    max.timestamp=UINT64_C(1)<<48;
    assert(!amd_ih_event_encode(&max,out) && !memcmp(out,expected,32));
    assert(!amd_ih_event_encode(NULL,out) && !memcmp(out,expected,32));
    assert(!amd_ih_event_encode(&max,NULL));
    puts("4096 original IH decoder cases and encoding boundaries passed");return 0;
}
'''


class OriginalIhDecoder(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        raw = SOURCE.read_bytes()
        if hashlib.sha256(raw).hexdigest() != SHA256:
            raise AssertionError('Pinned original IH source hash mismatch')
        text = raw.decode()
        start = text.index('void amdgpu_ih_decode_iv_helper(')
        end = text.index('\n}', start) + 2
        build = ROOT / 'vmm/build'
        build.mkdir(exist_ok=True)
        probe = build / 'ih-original-decoder.c'
        probe.write_text(PRELUDE + text[start:end] + HARNESS)
        cls.exe = build / 'ih-original-decoder.exe'
        subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                        '-Wno-unused-parameter', '-I' + str(ROOT / 'vmm/include'),
                        str(probe), str(ROOT / 'vmm/src/amd_ih_transport.c'),
                        '-o', str(cls.exe)], check=True, timeout=30)

    def test_original_decoder(self):
        subprocess.run([str(self.exe)], check=True, timeout=5)

    def test_corruption_is_detected(self):
        result = subprocess.run([str(self.exe), '--corrupt'], capture_output=True, timeout=5)
        self.assertEqual(result.returncode, 1)
        self.assertIn(b'original IH decoder mismatch', result.stderr)


if __name__ == '__main__':
    unittest.main()

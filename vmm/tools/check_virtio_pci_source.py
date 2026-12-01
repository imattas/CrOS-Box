"""Execute selected pinned Eve PCI driver helpers against the host model.

This compiles original source functions, not the original guest kernel. It is
source-contract evidence only. Downloads are hash checked and kept untracked.
"""
import base64
import hashlib
from pathlib import Path
import subprocess
import tempfile
import urllib.request

ROOT = Path(__file__).resolve().parents[2]
PINS = {
    'eve-virtio_pci_modern.c': ('drivers/virtio/virtio_pci_modern.c',
        '7594134e4fd0ee53889d90e734cb0191f4716ac32da69bd1580648d82d735008'),
    'eve-virtio_pci.h': ('include/uapi/linux/virtio_pci.h',
        '41a13306fe5066dd197a6cd52b2dc67b5ac98379fc6225a8e95e50596ea45ad2'),
}


def source(name):
    path = ROOT / 'downloads' / name
    remote, expected = PINS[name]
    if not path.exists():
        url = 'https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/' + remote + '?format=TEXT'
        raw = base64.b64decode(urllib.request.urlopen(url, timeout=30).read())
        if hashlib.sha256(raw).hexdigest() != expected:
            raise ValueError('Downloaded source hash mismatch: ' + name)
        path.parent.mkdir(exist_ok=True)
        path.write_bytes(raw)
    raw = path.read_bytes()
    if hashlib.sha256(raw).hexdigest() != expected:
        raise ValueError('Cached source hash mismatch: ' + name)
    return raw.decode()


def block(text, start):
    a = text.index(start)
    b = text.index('{', a)
    depth = 1
    i = b + 1
    while depth:
        depth += (text[i] == '{') - (text[i] == '}')
        i += 1
    return text[a:i]


header = block(source('eve-virtio_pci.h'), 'struct virtio_pci_common_cfg {') + ';'
driver = source('eve-virtio_pci_modern.c')
functions = '\n'.join(block(driver, start) for start in (
    'static void vp_iowrite64_twopart(', 'static u64 vp_get_features(',
    'static u8 vp_get_status(', 'static void vp_set_status('))
adapter = r'''
#include "virtio_common.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
typedef uint32_t __le32; typedef uint16_t __le16; typedef uint8_t __u8;
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;
#define __iomem
#define BUG_ON(x) assert(!(x))
''' + header + r'''
static struct virtio_pci_common_cfg mapping;
static struct virtio_common *model;
struct virtio_pci_device { struct virtio_pci_common_cfg *common; };
struct virtio_device { struct virtio_pci_device *pci; };
#define to_vp_device(v) ((v)->pci)
static uint64_t read_field(const void *p,unsigned n) {
    uint64_t v=0;assert(virtio_common_read(model,(unsigned)((uintptr_t)p-(uintptr_t)&mapping),n,&v));return v;
}
static void write_field(void *p,unsigned n,uint64_t v) {
    assert(virtio_common_write(model,(unsigned)((uintptr_t)p-(uintptr_t)&mapping),n,v));
}
static u8 vp_ioread8(u8 *p) { return (u8)read_field(p,1); }
static u32 vp_ioread32(__le32 *p) { return (u32)read_field(p,4); }
static void vp_iowrite8(u8 v,u8 *p) { write_field(p,1,v); }
static void vp_iowrite32(u32 v,__le32 *p) { write_field(p,4,v); }
''' + functions + r'''
static bool allow(void *ctx,uint64_t a,size_t n,bool w) {
    (void)ctx;(void)a;(void)n;(void)w;return true;
}
int main(void) {
    unsigned char ram[8192]={0};
    model=virtio_common_create((struct guest_memory){ram,sizeof(ram)},allow,NULL);assert(model);
    struct virtio_pci_device pci={&mapping};struct virtio_device guest={&pci};
    assert(sizeof(mapping)==56);
    assert(offsetof(struct virtio_pci_common_cfg,device_status)==20);
    assert(offsetof(struct virtio_pci_common_cfg,queue_enable)==28);
    assert(offsetof(struct virtio_pci_common_cfg,queue_used_hi)==52);
    assert(vp_get_features(&guest)==(UINT64_C(1)<<32));
    vp_set_status(&guest,1);vp_set_status(&guest,3);assert(vp_get_status(&guest)==3);
    vp_iowrite32(1,&mapping.guest_feature_select);vp_iowrite32(1,&mapping.guest_feature);
    vp_set_status(&guest,11);assert(vp_get_status(&guest)==11);
    vp_iowrite64_twopart(UINT64_C(0x123456789),&mapping.queue_desc_lo,&mapping.queue_desc_hi);
    assert(read_field(&mapping.queue_desc_lo,8)==UINT64_C(0x123456789));
    vp_iowrite64_twopart(0,&mapping.queue_desc_lo,&mapping.queue_desc_hi);
    vp_iowrite64_twopart(4096,&mapping.queue_avail_lo,&mapping.queue_avail_hi);
    vp_iowrite64_twopart(5120,&mapping.queue_used_lo,&mapping.queue_used_hi);
    write_field(&mapping.queue_size,2,8);write_field(&mapping.queue_enable,2,1);
    vp_set_status(&guest,15);assert(vp_get_status(&guest)==15);
    virtio_common_destroy(model);
    puts("Pinned Eve PCI feature/status/address helpers and common layout passed (host source test)");
}
'''
with tempfile.TemporaryDirectory(prefix='cros-virtio-source-') as directory:
    c = Path(directory) / 'adapter.c'
    exe = Path(directory) / 'adapter.exe'
    c.write_text(adapter)
    subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
        '-I' + str(ROOT / 'devices/virtio_gpu'), '-I' + str(ROOT / 'vmm/include'), str(c), str(ROOT / 'devices/virtio_gpu/virtio_common.c'),
        str(ROOT / 'devices/virtio_gpu/virtio_split.c'), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True, timeout=10)

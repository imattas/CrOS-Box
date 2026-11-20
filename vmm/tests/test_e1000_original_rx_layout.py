"""Pinned original descriptor declaration decodes real host DMA output.

No kernel execution or claim of running the original receive routine.
"""
import hashlib
from pathlib import Path
import re
import subprocess

root = Path(__file__).resolve().parents[2]
raw = (root / 'downloads/zork-kernel-e1000_hw.h').read_bytes()
assert hashlib.sha256(raw).hexdigest() == 'e3c8b99f42b640c98560341017474978ca0c23452dc0754eb63fc67009380ea3'
text = raw.decode()
descriptor = re.search(r'struct e1000_rx_desc \{.*?\n\};', text, re.S).group()
constants = []
for name in ('E1000_RXD_STAT_DD', 'E1000_RXD_STAT_EOP', 'E1000_RXD_STAT_VP',
             'E1000_RXD_STAT_IXSM'):
    constants.append(re.search(r'^#define ' + name + r'\s+\S+', text, re.M).group())
code = r'''
#include "e1000_rx_dma.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef uint64_t __le64;
typedef uint16_t __le16;
typedef uint8_t u8;
'''+descriptor+'\n'+'\n'.join(constants)+r'''
int main(int argc,char **argv) {
    (void)argv;
    _Static_assert(sizeof(struct e1000_rx_desc)==16,"original descriptor size");
    uint8_t ram[2048]={0},packet[60];
    for(unsigned i=0;i<60;i++)packet[i]=(uint8_t)(i+1);
    struct guest_memory memory={ram,sizeof ram};
    struct e1000_rx_ring ring={128,128,256,0,1};
    struct e1000_rx_desc descriptor={.buffer_addr=513};
    memcpy(ram+128,&descriptor,sizeof descriptor);
    struct e1000_rx_metadata metadata={0x1234,0xb123,
        E1000_RXD_STAT_IXSM|E1000_RXD_STAT_VP,0};
    assert(e1000_rx_dma(&memory,&ring,true,true,packet,sizeof packet,&metadata));
    if(argc>1){uint8_t byte=ram[136];ram[136]=ram[137];ram[137]=byte;}
    memcpy(&descriptor,ram+128,sizeof descriptor);
    if(descriptor.length!=sizeof packet)return 1;
    assert(descriptor.buffer_addr==513 && descriptor.csum==0x1234);
    assert(descriptor.status==(E1000_RXD_STAT_DD|E1000_RXD_STAT_EOP|
                               E1000_RXD_STAT_IXSM|E1000_RXD_STAT_VP));
    assert(descriptor.errors==0 && descriptor.special==0xb123);
    assert(!memcmp(ram+descriptor.buffer_addr,packet,descriptor.length));
    puts("Pinned original e1000 descriptor decodes real receive DMA output");
}
'''
build = root / 'vmm/build'
build.mkdir(exist_ok=True)
cfile = build / 'e1000-original-rx-layout.c'
exe = build / 'e1000-original-rx-layout.exe'
cfile.write_text(code)
subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                '-I', str(root / 'vmm/include'), str(cfile),
                str(root / 'vmm/src/e1000_rx_dma.c'), str(root / 'vmm/src/boot.c'),
                '-o', str(exe)], check=True)
subprocess.run([str(exe)], check=True, timeout=10)
negative = subprocess.run([str(exe), '--wrong-length-endian'], timeout=10)
assert negative.returncode == 1, negative.returncode
print('Incorrect descriptor length byte-order negative control rejected')

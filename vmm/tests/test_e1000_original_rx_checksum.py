"""Original checksum-result consumer with real host-generated IPv4 flags.

Extracted function execution only; not a ChromeOS kernel/module boot.
"""
import hashlib
from pathlib import Path
import re
import subprocess

root = Path(__file__).resolve().parents[2]
raw = (root / 'downloads/zork-kernel-e1000_main.c').read_bytes()
assert hashlib.sha256(raw).hexdigest() == 'e677297aa44d53737a31bbcb3fba61abb9a1dbad416812c86c9b7df8b9876b26'
text = raw.decode()
match = re.search(r'static void e1000_rx_checksum\([^;]*?\)\n\{', text)
assert match
end, depth = match.end(), 1
while depth:
    depth += (text[end] == '{') - (text[end] == '}')
    end += 1
function = text[match.start():end]
header = (root / 'downloads/zork-kernel-e1000_hw.h').read_bytes()
assert hashlib.sha256(header).hexdigest() == 'e3c8b99f42b640c98560341017474978ca0c23452dc0754eb63fc67009380ea3'
constants = []
for name in ('E1000_RXD_STAT_IXSM','E1000_RXD_STAT_TCPCS','E1000_RXD_ERR_TCPE'):
    constants.append(re.search(r'^#define '+name+r'\s+\S+',header.decode(),re.M).group())
prelude = r'''
#include "e1000_checksum.h"
#include "e1000_rx_dma.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef uint32_t u32;typedef uint16_t u16;typedef uint8_t u8;
struct e1000_hw {int mac_type;};
struct e1000_adapter {struct e1000_hw hw;unsigned hw_csum_good,hw_csum_err;};
struct sk_buff {int ip_summed;};
enum {e1000_82543,e1000_82540}; /* Host branch selectors, not hardware IDs. */
enum {CHECKSUM_NONE,CHECKSUM_UNNECESSARY};
#define likely(x) (x)
#define unlikely(x) (x)
#define skb_checksum_none_assert(skb) assert((skb)->ip_summed==CHECKSUM_NONE)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-parameter"
'''
harness = r'''
#pragma clang diagnostic pop
int main(int argc,char **argv) {
    (void)argv;
    u8 ip[]={0x45,0,0,0x1f,0x12,0x34,0x40,0,0x40,0x11,0x3c,0x63,
        0xc0,0,2,1,0xc6,0x33,0x64,2,0x30,0x39,0,0x35,0,0xb,0xdf,0x30,1,2,3};
    struct e1000_adapter adapter={.hw={e1000_82540}};
    struct sk_buff skb={0};struct e1000_checksum_flags flags;
    assert(e1000_ipv4_checksums(ip,sizeof ip,true,&flags));
    e1000_rx_checksum(&adapter,flags.status|((u32)flags.errors<<24),0,&skb);
    assert(skb.ip_summed==CHECKSUM_UNNECESSARY && adapter.hw_csum_good==1);
    ip[30]^=1;skb.ip_summed=CHECKSUM_NONE;
    assert(e1000_ipv4_checksums(ip,sizeof ip,true,&flags));
    if(argc>1)flags.errors=0;
    e1000_rx_checksum(&adapter,flags.status|((u32)flags.errors<<24),0,&skb);
    if(skb.ip_summed!=CHECKSUM_NONE || adapter.hw_csum_err!=1)return 1;
    assert(adapter.hw_csum_good==1);
    assert(e1000_ipv4_checksums(ip,sizeof ip,false,&flags));
    e1000_rx_checksum(&adapter,flags.status|((u32)flags.errors<<24),0,&skb);
    assert(skb.ip_summed==CHECKSUM_NONE && adapter.hw_csum_good==1 && adapter.hw_csum_err==1);
    u8 ip6[51]={0};
    const char *hex="60000000000b114020010db800000000000000000000000120010db800000000000000000000000230390035000b6ff3010203";
    for(unsigned i=0;i<sizeof ip6;i++){unsigned v;assert(sscanf(hex+2*i,"%2x",&v)==1);ip6[i]=(u8)v;}
    u8 frame[65]={0};frame[0]=2;frame[12]=0x86;frame[13]=0xdd;memcpy(frame+14,ip6,sizeof ip6);
    struct e1000_checksum_control control={0x8100,true,true,true};
    assert(e1000_frame_checksums(frame,sizeof frame,&control,&flags));
    /* Fixture owns acceptance/gates; checksum flags and DMA bytes are real. */
    uint16_t packet_checksum;assert(e1000_packet_checksum(frame,sizeof frame,0,&packet_checksum));
    struct e1000_rx_metadata metadata={packet_checksum,0,flags.status,flags.errors};
    u8 ram[2048]={0};ram[128]=1;ram[129]=2;
    struct guest_memory memory={ram,sizeof ram};
    struct e1000_rx_ring ring={128,128,256,0,1};
    assert(e1000_rx_dma(&memory,&ring,true,true,frame,sizeof frame,&metadata));
    assert(!memcmp(ram+513,frame,sizeof frame) && ring.head==1);
    e1000_rx_checksum(&adapter,ram[140]|((u32)ram[141]<<24),packet_checksum,&skb);
    assert(skb.ip_summed==CHECKSUM_UNNECESSARY && adapter.hw_csum_good==2);
    frame[64]^=1;skb.ip_summed=CHECKSUM_NONE;
    assert(e1000_frame_checksums(frame,sizeof frame,&control,&flags));
    e1000_rx_checksum(&adapter,flags.status|((u32)flags.errors<<24),0,&skb);
    assert(skb.ip_summed==CHECKSUM_NONE && adapter.hw_csum_err==2);
    puts("Pinned checksum consumer distinguishes valid/corrupt IPv6 UDP through Ethernet dispatch");
    puts("Pinned e1000 checksum consumer accepts checked UDP, rejects corruption and defers unchecked transport");
}
'''
build = root / 'vmm/build'
build.mkdir(exist_ok=True)
cfile = build / 'e1000-original-rx-checksum.c'
exe = build / 'e1000-original-rx-checksum.exe'
cfile.write_text(prelude+'\n'+'\n'.join(constants)+'\n'+function+'\n'+harness)
subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror',
                '-I',str(root/'vmm/include'),str(cfile),
                str(root/'vmm/src/e1000_checksum.c'),str(root/'vmm/src/e1000_rx_dma.c'),
                str(root/'vmm/src/boot.c'),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True,timeout=10)
negative = subprocess.run([str(exe),'--hide-checksum-error'],timeout=10)
assert negative.returncode == 1,negative.returncode
print('Suppressed checksum-error negative control rejected')

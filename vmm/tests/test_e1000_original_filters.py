"""Pinned original receive-address programming against the host filter model.

This executes extracted original C functions, not the ChromeOS kernel/module.
"""
import hashlib
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]
source = (ROOT / 'downloads/zork-kernel-e1000_hw.c').read_bytes()
assert hashlib.sha256(source).hexdigest() == 'ef8b207d22cac4560e71196077a9e1f50f697ad86e4f79bf1e68caf57d96a298'
header = (ROOT / 'downloads/zork-kernel-e1000_hw.h').read_bytes()
assert hashlib.sha256(header).hexdigest() == 'e3c8b99f42b640c98560341017474978ca0c23452dc0754eb63fc67009380ea3'
text = source.decode()
functions = []
for name in ('e1000_rar_set', 'e1000_init_rx_addrs', 'e1000_hash_mc_addr',
             'e1000_write_vfta', 'e1000_clear_vfta'):
    match = re.search(r'(?:static )?(?:void|u32) ' + name + r'\([^;]*?\)\n\{', text)
    assert match, name
    depth, end = 1, match.end()
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    functions.append(text[match.start():end])
constants = []
for name in ('E1000_RAR_ENTRIES', 'E1000_RAH_AV', 'E1000_VLAN_FILTER_TBL_SIZE',
             'E1000_RA', 'E1000_VFTA'):
    match = re.search(r'^#define ' + name + r'\s+\S+', header.decode(), re.M)
    assert match, name
    constants.append(match.group())
prelude = r'''
#include "e1000_filter.h"
#include "e1000_receive.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef uint32_t u32;
typedef uint16_t u16;
typedef uint8_t u8;
struct e1000_hw {int mac_type;u8 mac_addr[6];unsigned mc_filter_type;};
enum {e1000_82540,e1000_82544}; /* Host branch selectors, not PCI identities. */
static struct e1000_filter filters;
static int wrong;
static void write_array(u32 base,unsigned i,u32 value) {
    if(wrong && base==0x5400 && !(i&1))value=(value<<24)|((value&0xff00)<<8)|
        ((value>>8)&0xff00)|(value>>24);
    assert(e1000_filter_write(&filters,base+i*4,4,value));
}
static u32 read_array(u32 base,unsigned i) {
    u32 value;assert(e1000_filter_read(&filters,base+i*4,4,&value));return value;
}
#define E1000_WRITE_REG_ARRAY(hw,reg,i,v) ((void)(hw),write_array(E1000_##reg,i,v))
#define E1000_READ_REG_ARRAY(hw,reg,i) ((void)(hw),read_array(E1000_##reg,i))
/* Synchronous host writes are complete; no posted-PCI timing claim. */
#define E1000_WRITE_FLUSH() ((void)0)
#define e_dbg(...) ((void)0)
'''
harness = r'''
int main(int argc,char **argv) {
    (void)argv;wrong=argc>1;
    e1000_filter_power_on(&filters);
    assert(e1000_filter_write(&filters,0x5478,4,0x76543210));
    assert(e1000_filter_write(&filters,0x547c,4,0x0000ba98));
    struct e1000_hw hw={.mac_addr={2,0x11,0x22,0x33,0x44,0x55}};
    e1000_init_rx_addrs(&hw);
    bool matched=false;u32 value;
    assert(e1000_filter_exact(&filters,hw.mac_addr,hw.mac_addr,&matched));
    if(!matched)return 1;
    struct e1000_address_control control={0};
    u8 frame[14]={0};memcpy(frame,hw.mac_addr,6);
    assert(e1000_filter_address(&filters,&control,frame,sizeof frame,&matched) && matched);
    for(unsigned i=1;i<15;i++) {
        assert(e1000_filter_read(&filters,0x5400+8*i,4,&value) && value==0);
        assert(e1000_filter_read(&filters,0x5404+8*i,4,&value) && value==0);
    }
    assert(e1000_filter_read(&filters,0x5478,4,&value) && value==0x76543210);
    e1000_filter_reset(&filters);
    assert(e1000_filter_exact(&filters,hw.mac_addr,hw.mac_addr,&matched) && !matched);
    assert(e1000_filter_address(&filters,&control,frame,sizeof frame,&matched) && !matched);
    e1000_init_rx_addrs(&hw);
    assert(e1000_filter_exact(&filters,hw.mac_addr,hw.mac_addr,&matched) && matched);
    /* Exhaust every bit combination that can affect any of the four hashes. */
    u8 multicast[6]={1,0xaa,0,0x12,0,0};
    for(unsigned mode=0;mode<4;mode++)for(unsigned tail=0;tail<65536;tail++) {
        hw.mc_filter_type=mode;multicast[4]=(u8)tail;multicast[5]=(u8)(tail>>8);
        u32 index=e1000_hash_mc_addr(&hw,multicast);
        assert(index<4096);
        assert(e1000_filter_write(&filters,0x5200+(index/32)*4,4,1u<<(index%32)));
        assert(e1000_filter_multicast_lookup(&filters,multicast,mode,&matched) && matched);
        control.multicast_mode=mode;memcpy(frame,multicast,6);
        assert(e1000_filter_address(&filters,&control,frame,sizeof frame,&matched) && matched);
        assert(e1000_filter_write(&filters,0x5200+(index/32)*4,4,~(1u<<(index%32))));
        assert(e1000_filter_multicast_lookup(&filters,multicast,mode,&matched) && !matched);
        assert(e1000_filter_address(&filters,&control,frame,sizeof frame,&matched) && !matched);
    }
    puts("Original e1000 address initialization, exact match and reset/reprogram oracle passed");
    puts("Original multicast hash: all 262144 mode/address combinations matched table lookup");
    puts("Address-stage decisions agree with original-programmed RAR and multicast hash selection");
    e1000_clear_vfta(&hw);
    struct e1000_receive_control receive={.address={.unicast_promiscuous=true},
        .vlan_ethertype=0x8100,.vlan_filter=true,.vlan_strip=true};
    struct e1000_receive_prepared prepared;
    for(unsigned id=0;id<4096;id++) {
        assert(e1000_filter_vlan_lookup(&filters,id,&matched) && !matched);
        e1000_write_vfta(&hw,id/32,1u<<(id%32));
        assert(e1000_filter_vlan_lookup(&filters,id,&matched) && matched);
        assert(e1000_filter_vlan_lookup(&filters,id^1,&matched) && !matched);
        u8 tagged[18]={2,0,0,0,0,1,2,0,0,0,0,2,0x81,0,0,0,8,0};
        tagged[14]=(u8)(id>>8);tagged[15]=(u8)id;
        assert(e1000_receive_prepare(&filters,&receive,tagged,sizeof tagged,sizeof tagged,&prepared));
        assert(prepared.passes_filters && prepared.vlan_present && prepared.vlan_tci==id);
        assert(prepared.length==14 && tagged[12]==8 && tagged[13]==0);
        e1000_write_vfta(&hw,id/32,0);
    }
    puts("Original VLAN table clear/program oracle passed for all 4096 VID indices");
    puts("Receive VLAN filtering and stripping agree with all original-programmed VID selections");
}
'''
build = ROOT / 'vmm/build'
build.mkdir(exist_ok=True)
cfile = build / 'e1000-original-filters.c'
exe = build / 'e1000-original-filters.exe'
cfile.write_text(prelude + '\n' + '\n'.join(constants + functions) + harness)
subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                '-I', str(ROOT / 'vmm/include'), str(cfile),
                str(ROOT / 'vmm/src/e1000_filter.c'),
                str(ROOT / 'vmm/src/e1000_receive.c'), '-o', str(exe)], check=True)
subprocess.run([str(exe)], check=True, timeout=10)
negative = subprocess.run([str(exe), '--wrong-byte-order'], timeout=10)
assert negative.returncode == 1, negative.returncode
print('Incorrect address byte-order negative control rejected')

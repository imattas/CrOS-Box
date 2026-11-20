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
for name in ('e1000_rar_set', 'e1000_init_rx_addrs'):
    match = re.search(r'(?:static )?void ' + name + r'\([^;]*?\)\n\{', text)
    assert match, name
    depth, end = 1, match.end()
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    functions.append(text[match.start():end])
constants = []
for name in ('E1000_RAR_ENTRIES', 'E1000_RAH_AV'):
    match = re.search(r'^#define ' + name + r'\s+\S+', header.decode(), re.M)
    assert match, name
    constants.append(match.group())
prelude = r'''
#include "e1000_filter.h"
#include <assert.h>
#include <stdio.h>
typedef uint32_t u32;
typedef uint8_t u8;
struct e1000_hw {int mac_type;u8 mac_addr[6];};
static struct e1000_filter filters;
static int wrong;
static void write_ra(unsigned i,u32 value) {
    if(wrong && !(i&1))value=(value<<24)|((value&0xff00)<<8)|
        ((value>>8)&0xff00)|(value>>24);
    assert(e1000_filter_write(&filters,0x5400+i*4,4,value));
}
#define E1000_WRITE_REG_ARRAY(hw,reg,i,v) write_ra(i,v)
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
    for(unsigned i=1;i<15;i++) {
        assert(e1000_filter_read(&filters,0x5400+8*i,4,&value) && value==0);
        assert(e1000_filter_read(&filters,0x5404+8*i,4,&value) && value==0);
    }
    assert(e1000_filter_read(&filters,0x5478,4,&value) && value==0x76543210);
    e1000_filter_reset(&filters);
    assert(e1000_filter_exact(&filters,hw.mac_addr,hw.mac_addr,&matched) && !matched);
    e1000_init_rx_addrs(&hw);
    assert(e1000_filter_exact(&filters,hw.mac_addr,hw.mac_addr,&matched) && matched);
    puts("Original e1000 address initialization, exact match and reset/reprogram oracle passed");
}
'''
build = ROOT / 'vmm/build'
build.mkdir(exist_ok=True)
cfile = build / 'e1000-original-filters.c'
exe = build / 'e1000-original-filters.exe'
cfile.write_text(prelude + '\n' + '\n'.join(constants + functions) + harness)
subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                '-I', str(ROOT / 'vmm/include'), str(cfile),
                str(ROOT / 'vmm/src/e1000_filter.c'), '-o', str(exe)], check=True)
subprocess.run([str(exe)], check=True, timeout=10)
negative = subprocess.run([str(exe), '--wrong-byte-order'], timeout=10)
assert negative.returncode == 1, negative.returncode
print('Incorrect address byte-order negative control rejected')

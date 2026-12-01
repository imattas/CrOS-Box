"""Execute pinned bus-info C against host STATUS signals, not a guest driver."""
import hashlib
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]
source = (ROOT / 'downloads/zork-kernel-e1000_hw.c').read_bytes()
header = (ROOT / 'downloads/zork-kernel-e1000_hw.h').read_bytes()
assert hashlib.sha256(source).hexdigest() == 'ef8b207d22cac4560e71196077a9e1f50f697ad86e4f79bf1e68caf57d96a298'
assert hashlib.sha256(header).hexdigest() == 'e3c8b99f42b640c98560341017474978ca0c23452dc0754eb63fc67009380ea3'
text = source.decode()
start = text.index('void e1000_get_bus_info(struct e1000_hw *hw)\n{')
end = text.index('{', start) + 1
depth = 1
while depth:
    depth += (text[end] == '{') - (text[end] == '}')
    end += 1
function = text[start:end]
constants = []
for name in sorted(set(re.findall(r'\bE1000_\w+', function))):
    match = re.search(r'^#define ' + name + r'\s+\S+', header.decode(), re.M)
    assert match, name
    constants.append(match.group())
selectors = sorted(set(re.findall(r'\be1000_\w+', function)) - {'e1000_hw', 'e1000_get_bus_info'} | {'e1000_82540'})
prelude = r'''
#include "e1000_bus.h"
#include <assert.h>
#include <stdio.h>
typedef uint32_t u32;
struct e1000_hw {int mac_type,bus_type,bus_speed,bus_width;unsigned device_id;};
static struct e1000_bus bus;
static int wrong;
static void irq(void *ctx,bool level) {(void)ctx;(void)level;}
static u32 status_read(void) {
    u32 value;assert(e1000_bus_mmio_read(&bus,0xd2000008,4,&value)==E1000_BUS_OK);
    return wrong?value^0x800:value;
}
#define er32(reg) status_read()
'''
harness = r'''
int main(int argc,char **argv) {
    (void)argv;wrong=argc>1;
    uint16_t words[64]={0};words[10]=0x6000;words[15]=0x80;
    struct e1000_eecd e;
    struct e1000_interrupt intr;
    const struct e1000_ids ids={0x8086,0x100e,0,0};
    for(unsigned pci66=0;pci66<2;pci66++) {
        assert(e1000_eecd_init(&e,words,64,true));
        assert(e1000_interrupt_init(&intr,0,irq,NULL));
        assert(e1000_bus_init(&bus,&e,&intr,&ids,0xd2000000,0xc000));
        assert(e1000_bus_config_write(&bus,4,2,2));
        for(unsigned speed=0;speed<4;speed++)for(unsigned asd=0;asd<4;asd++) {
            struct e1000_status_inputs s={.pci66=pci66!=0,.speed_code=speed,.asd_code=asd};
            assert(e1000_bus_status_inputs(&bus,&s));
            struct e1000_hw hw={.mac_type=e1000_82540,.device_id=0x100e};
            e1000_get_bus_info(&hw);
            if(hw.bus_type!=e1000_bus_type_pci || hw.bus_width!=e1000_bus_width_32 ||
               hw.bus_speed!=(pci66?e1000_bus_speed_66:e1000_bus_speed_33))return 1;
        }
    }
    puts("Pinned original e1000 bus-info STATUS interpretation passed");
}
'''
build = ROOT / 'vmm/build'
build.mkdir(exist_ok=True)
cfile = build / 'original-e1000-status.c'
exe = build / 'original-e1000-status.exe'
# Enum values only select original source branches, not virtual PCI identities.
cfile.write_text(prelude + '\nenum {' + ','.join(selectors) + '};\n' +
                 '\n'.join(constants) + '\n' + function + '\n' + harness)
sources = ['e1000_bus', 'e1000_rx_control', 'e1000_rx_completion', 'e1000_rx_dma',
           'e1000_tx_completion', 'e1000_tx_dma', 'boot',
           'e1000_mdic', 'e1000_filter', 'e1000_identity', 'e1000_eecd', 'microwire93',
           'e1000_interrupt', 'pci_memory_bar']
subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                '-Ivmm/include', str(cfile), *['vmm/src/' + s + '.c' for s in sources],
                '-o', str(exe)], cwd=ROOT, check=True)
subprocess.run([str(exe)], check=True, timeout=10)
negative = subprocess.run([str(exe), '--invert-pci66'], timeout=10)
assert negative.returncode == 1, negative.returncode
print('Inverted PCI66 negative control rejected')

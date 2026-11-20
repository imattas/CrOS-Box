"""Original pinned e1000 bit-shifting functions against the EEPROM pin model.

Host oracle only: synthetic EECD wiring, no grant/reset controller, no guest.
"""
import hashlib
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]
source = (ROOT/'downloads/zork-kernel-e1000_hw.c').read_bytes()
assert hashlib.sha256(source).hexdigest() == 'ef8b207d22cac4560e71196077a9e1f50f697ad86e4f79bf1e68caf57d96a298'
text = source.decode()
functions = []
for name in ('e1000_raise_ee_clk', 'e1000_lower_ee_clk', 'e1000_shift_out_ee_bits', 'e1000_shift_in_ee_bits'):
    match = re.search(r'static (?:void|u16) ' + name + r'\([^;]*?\)\n\{', text)
    assert match, name
    # These pinned functions contain no brace characters in comments/strings.
    depth, end = 1, match.end()
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    functions.append(text[match.start():end])
prelude = r'''
#include "microwire93.h"
#include <assert.h>
#include <stdio.h>
typedef uint32_t u32;
typedef uint16_t u16;
enum {e1000_eeprom_microwire,e1000_eeprom_spi};
struct e1000_eeprom_info {int type;unsigned delay_usec;};
struct e1000_hw {struct e1000_eeprom_info eeprom;};
#define E1000_EECD_SK 1
#define E1000_EECD_CS 2
#define E1000_EECD_DI 4
#define E1000_EECD_DO 8
static struct microwire93 chip;
static u32 pins;
static int invert;
/* Explicit synthetic pull-down when undriven; not a NIC EECD reset model. */
static u32 read_pins(void) {return pins | ((chip.driven && (chip.output ^ invert))?8:0);}
static void write_pins(u32 v) {
    pins=v&7;assert(microwire93_pins(&chip,pins&2,pins&1,pins&4));
}
#define er32(reg) read_pins()
#define ew32(reg,v) write_pins(v)
#define E1000_WRITE_FLUSH() ((void)0)
#define udelay(v) ((void)(v))
'''
harness = r'''
int main(int argc,char **argv) {
    (void)argv;invert=argc>1;
    uint16_t words[64];for(unsigned i=0;i<64;i++)words[i]=(uint16_t)(0xb501+i*371);
    assert(microwire93_init(&chip,words,64));
    struct e1000_hw hw={.eeprom={e1000_eeprom_microwire,50}};
    for(unsigned i=0;i<64;i++) {
        write_pins(0);write_pins(2);
        e1000_shift_out_ee_bits(&hw,6,3);
        e1000_shift_out_ee_bits(&hw,(u16)i,6);
        if(e1000_shift_in_ee_bits(&hw,16)!=words[i])return 1;
    }
    puts("Original e1000 serial shift functions read all 64 explicit EEPROM words");return 0;
}
'''
build = ROOT/'vmm/build'
build.mkdir(exist_ok=True)
path = build/'original-e1000-microwire.c'
path.write_text(prelude + '\n'.join(functions) + harness)
exe = build/'original-e1000-microwire.exe'
subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'vmm/include'),
                str(path),str(ROOT/'vmm/src/microwire93.c'),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True,timeout=5)
negative = subprocess.run([str(exe),'--invert-do'],timeout=5)
assert negative.returncode == 1, 'DO corruption was not detected'
print('Original e1000 Microwire oracle and corrupted-DO control passed')

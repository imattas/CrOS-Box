"""Original pinned e1000 bit-shifting functions against the EEPROM pin model.

Host oracle only. Default uses synthetic pins; --controller exercises real
EECD ownership. Neither mode supplies a full NIC reset model or boots a guest.
"""
import hashlib
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
source = (ROOT/'downloads/zork-kernel-e1000_hw.c').read_bytes()
assert hashlib.sha256(source).hexdigest() == 'ef8b207d22cac4560e71196077a9e1f50f697ad86e4f79bf1e68caf57d96a298'
text = source.decode()
controller = '--controller' in sys.argv
functions = []
names = ['e1000_raise_ee_clk', 'e1000_lower_ee_clk', 'e1000_shift_out_ee_bits', 'e1000_shift_in_ee_bits']
if controller: names += ['e1000_acquire_eeprom', 'e1000_standby_eeprom', 'e1000_release_eeprom', 'e1000_validate_eeprom_checksum']
for name in names:
    match = re.search(r'(?:static )?(?:void|u16|s32) ' + name + r'\([^;]*?\)\n\{', text)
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
if controller:
    prelude = prelude.replace('#include "microwire93.h"', '#include "e1000_eecd.h"')
    prelude = prelude.replace('typedef uint32_t u32;', 'typedef uint32_t u32; typedef int32_t s32;')
    prelude = prelude.replace('struct e1000_hw {', 'struct e1000_hw { int mac_type;')
    start, end = prelude.index('static struct microwire93 chip;'), prelude.index('#define er32')
    prelude = prelude[:start] + r'''
#define E1000_EECD_REQ 64
#define E1000_EECD_GNT 128
#define E1000_EEPROM_GRANT_ATTEMPTS 1000
#define E1000_ERR_EEPROM 1
#define E1000_SUCCESS 0
#define EEPROM_CHECKSUM_REG 63
#define EEPROM_SUM 0xbaba
static s32 e1000_read_eeprom(struct e1000_hw *,u16,u16,u16 *);
#define e1000_82544 0
#define e_dbg(...) ((void)0)
static struct e1000_eecd device;
static int invert;
static u32 read_pins(void) {
    u32 v;assert(e1000_eecd_read(&device,0x10,4,&v));
    return v ^ ((invert && device.chip.driven)?8:0);
}
static void write_pins(u32 v) {assert(e1000_eecd_write(&device,0x10,4,v));}
''' + prelude[end:]
    harness = harness.replace('microwire93_init(&chip,words,64)', 'e1000_eecd_init(&device,words,64,false)')
    harness = harness.replace('.eeprom={e1000_eeprom_microwire,50}', '.mac_type=1,.eeprom={e1000_eeprom_microwire,50}')
    harness = harness.replace('    for(unsigned i=0;i<64;i++) {', r'''
    assert(e1000_eecd_hardware_begin(&device));
    assert(e1000_acquire_eeprom(&hw)==-E1000_ERR_EEPROM);
    assert(!device.request && device.hardware_busy);
    assert(e1000_eecd_hardware_end(&device));
    assert(e1000_acquire_eeprom(&hw)==E1000_SUCCESS);
    for(unsigned i=0;i<64;i++) {
''')
    harness = harness.replace('write_pins(0);write_pins(2);', 'e1000_standby_eeprom(&hw);')
    harness = harness.replace('    puts(', '    e1000_release_eeprom(&hw);assert(!device.request && !device.chip.selected);\n    puts(')
    # A host shim connects the unchanged checksum validator to the already
    # validated original acquire/shift/release functions, with real device data.
    functions.append(r'''
static s32 e1000_read_eeprom(struct e1000_hw *hw,u16 offset,u16 count,u16 *out) {
    if(count!=1 || offset>=64)return -E1000_ERR_EEPROM;
    if(e1000_acquire_eeprom(hw)!=E1000_SUCCESS)return -E1000_ERR_EEPROM;
    e1000_shift_out_ee_bits(hw,6,3);e1000_shift_out_ee_bits(hw,offset,6);
    *out=e1000_shift_in_ee_bits(hw,16);e1000_release_eeprom(hw);return E1000_SUCCESS;
}
''')
    harness = harness.replace('    assert(e1000_eecd_init', r'''
    uint16_t sum=0;for(unsigned i=0;i<63;i++)sum=(uint16_t)(sum+words[i]);
    words[63]=(uint16_t)(0xbaba-sum);
    assert(e1000_eecd_init''',1)
    harness = harness.replace('    puts(', r'''
    assert(e1000_validate_eeprom_checksum(&hw)==E1000_SUCCESS);
    words[0]^=1;assert(e1000_eecd_init(&device,words,64,false));
    assert(e1000_validate_eeprom_checksum(&hw)==-E1000_ERR_EEPROM);
    puts(''')

build = ROOT/'vmm/build'
build.mkdir(exist_ok=True)
stem = 'original-e1000-eecd' if controller else 'original-e1000-microwire'
path = build/(stem+'.c')
path.write_text(prelude + '\n'.join(functions) + harness)
exe = build/(stem+'.exe')
subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'vmm/include'),
                str(path),str(ROOT/'vmm/src/microwire93.c'),str(ROOT/'vmm/src/e1000_eecd.c'),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True,timeout=5)
negative = subprocess.run([str(exe),'--invert-do'],timeout=5)
assert negative.returncode == 1, 'DO corruption was not detected'
print('Original e1000 Microwire oracle and corrupted-DO control passed')
if controller: print('Original acquire/read/release and valid/corrupt checksum checks passed against EECD')

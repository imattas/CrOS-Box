"""Original i8042 AUX discovery against the host model, not a WHP guest boot."""
import hashlib
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PINS = {
    'eve-i8042.c': 'e1f7c59dd509b249ef049ba9396b0c2c846db0f2af300360bb4e877b1e27ed5a',
    'eve-i8042.h': '877065d712cf7588f6cd6c1cc1a92ecb5c744153ec7c678c75d001af0922e7e5',
    'eve-include-linux-i8042.h': '1618cbb5ec55e05e4c8647a1ae1eb2044ce57acd1449fb70e150c259252b4a0e',
}


def run():
    sources = {}
    for name, digest in PINS.items():
        raw = (ROOT / 'downloads' / name).read_bytes()
        assert hashlib.sha256(raw).hexdigest() == digest, name
        sources[name] = raw.decode()
    definitions = '\n'.join(line for text in sources.values() for line in text.splitlines()
                            if re.match(r'^#define I8042_(CMD_|STR_|CTR_|CTL_TIMEOUT\b|BUFFER_SIZE\b)', line))
    names = ('i8042_wait_read', 'i8042_wait_write', 'i8042_flush', '__i8042_command',
             'i8042_command', 'i8042_enable_aux_port', 'i8042_aux_test_irq',
             'i8042_toggle_aux', 'i8042_check_aux')
    functions = []
    for name in names:
        matches = re.findall(r'^(?:static )?(?:int|irqreturn_t) ' + name + r'\([^;{]*\{.*?^\}',
                             sources['eve-i8042.c'], re.M | re.S)
        assert len(matches) == 1, name
        functions.append(matches[0])
    prefix = r'''
#include "ps2_keyboard.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
typedef int irqreturn_t;
static struct ps2_keyboard controller;
static int i8042_lock,i8042_mutex,depth;
static bool i8042_present=true,i8042_noloop,i8042_bypass_aux_irq_test,i8042_kbdreset;
static bool i8042_irq_being_tested,irq_level,drop_irq;
static unsigned deliveries,loop5a,loopa5;
static unsigned char i8042_ctr;
static void *i8042_platform_device;
struct completion {bool done;};
static struct completion i8042_aux_irq_delivered;
static int (*handler)(int,void *);
static void drain(void){if(!depth&&handler&&irq_level&&!drop_irq){deliveries++;handler(12,NULL);}}
static void lock(int *p,unsigned long *flags){(void)p;*flags=(unsigned long)depth;depth++;}
static void unlock(int *p,unsigned long flags){(void)p;assert(depth==(int)flags+1);depth--;drain();}
#define spin_lock_irqsave(p,f) lock(p,&(f))
#define spin_unlock_irqrestore(p,f) unlock(p,f)
static void mutex_lock(int *p){(void)p;}
static void mutex_unlock(int *p){(void)p;}
static void udelay(unsigned n){(void)n;drain();}
#define msecs_to_jiffies(n) (n)
#define IRQF_SHARED 1
#define I8042_AUX_IRQ 12
#define IRQ_RETVAL(n) (n)
static char message[256];
#define dbg(...) ((void)snprintf(message,sizeof message,__VA_ARGS__))
#define pr_warn(...) dbg(__VA_ARGS__)
#define pr_err(...) dbg(__VA_ARGS__)
static void init_completion(struct completion *c){c->done=false;}
static void complete(struct completion *c){c->done=true;}
static int wait_for_completion_timeout(struct completion *c,unsigned timeout){assert(timeout==250);drain();return c->done;}
static int request_irq(int irq,int (*h)(int,void *),int flags,const char *name,void *ctx){
 assert(irq==12&&flags==IRQF_SHARED&&name&&!ctx&&!handler);handler=h;return 0;
}
static void free_irq(int irq,void *ctx){assert(irq==12&&!ctx);handler=NULL;}
static uint8_t i8042_read_status(void){uint8_t v;assert(ps2_keyboard_read(&controller,0x64,&v));return v;}
static uint8_t i8042_read_data(void){uint8_t v;assert(ps2_keyboard_read(&controller,0x60,&v));return v;}
static void i8042_write_command(uint8_t b){assert(ps2_keyboard_write(&controller,0x64,b));}
static void i8042_write_data(uint8_t b){
 if(controller.pending==0xd3){loop5a+=b==0x5a;loopa5+=b==0xa5;}
 assert(ps2_keyboard_write(&controller,0x60,b));
}
static int i8042_kbd_write(void *p,uint8_t b){(void)p;(void)b;assert(!"Unconfigured keyboard reset path");return -1;}
static void irq(void *p,bool level){(void)p;irq_level=level;drain();}
'''
    main = r'''
int main(void){
 for(unsigned missing=0;missing<2;missing++) {
  ps2_keyboard_init(&controller,NULL,NULL);assert(ps2_keyboard_attach_aux(&controller,irq,NULL));
  i8042_ctr=controller.ctr;drop_irq=missing;deliveries=loop5a=loopa5=0;
  i8042_irq_being_tested=false;
  assert(i8042_check_aux()==(missing?-1:0));
  assert(loop5a==1&&loopa5==1&&deliveries==(missing?0u:1u));
  assert(!controller.count&&!irq_level&&!handler&&controller.ctr==0x24);
  assert(!i8042_noloop&&!i8042_bypass_aux_irq_test);
 }
 puts("Original Eve AUX discovery: real model loopback and host IRQ callback; missing-IRQ control rejected");
 return 0;
}
'''
    with tempfile.TemporaryDirectory(prefix='eve-aux-') as temp:
        src = Path(temp) / 'original.c';exe = Path(temp) / 'original.exe'
        src.write_text(prefix + definitions + '\n' + '\n'.join(functions) + main)
        subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
                        '-I' + str(ROOT / 'vmm/include'), str(src), str(ROOT / 'vmm/src/ps2_keyboard.c'),
                        '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True, timeout=10)


if __name__ == '__main__':
    run()

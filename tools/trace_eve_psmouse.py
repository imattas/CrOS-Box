"""Execute pinned original mouse-driver helpers on the host; not guest integration."""
import hashlib
import json
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REV = 'ca5ac6161115'
PINS = {
    'psmouse-base.c': ('drivers/input/mouse/psmouse-base.c', 'e19dd91909fbe4c3b20d9132556a3a7763a660ed629ef12852f4b52a232da150'),
    'psmouse.h': ('drivers/input/mouse/psmouse.h', '8d65fe6d5c03d87da2aa63a0e3931db6667bc460868656b90214498aa8efe7b8'),
    'libps2.c': ('drivers/input/serio/libps2.c', '03f2a79b1ef9eb42c38e06fb3452a8bc135234245cd342fd918fc28735e5d5d2'),
}


def function(source, name):
    matches = re.findall(r'^(?:static )?(?:void|int|bool) ' + name + r'\([^;{]*\{.*?^\}', source, re.M | re.S)
    if len(matches) != 1:
        raise ValueError('Expected one original function: ' + name)
    return matches[0]


def run():
    sources = {}
    for name, (_, digest) in PINS.items():
        raw = (ROOT / 'downloads' / ('eve-' + name)).read_bytes()
        if hashlib.sha256(raw).hexdigest() != digest:
            raise ValueError('Unexpected original source: ' + name)
        sources[name] = raw.decode()
    config = (ROOT / 'downloads/eve-original.config').read_bytes()
    if hashlib.sha256(config).hexdigest() != '97b99c96c97e9fe6803c417056bc7903e203fb9ae29e9a335804d7f3915ffc98':
        raise ValueError('Unexpected original kernel configuration')
    for setting in (b'CONFIG_MOUSE_PS2=y', b'CONFIG_SERIO_I8042=y', b'# CONFIG_VIRTIO_INPUT is not set'):
        assert setting in config.splitlines(), setting
    mouse = sources['psmouse-base.c']
    assert re.search(r'\.type\s*=\s*PSMOUSE_PS2,\s*\.name\s*=\s*"PS/2",\s*\.alias\s*=\s*"bare"', mouse)
    defs = '\n'.join(line for src in (sources['psmouse.h'], sources['libps2.c'])
                     for line in src.splitlines()
                     if line.startswith(('#define PSMOUSE_CMD_', '#define PSMOUSE_RET_', '#define PS2_CMD_')))
    helpers = '\n'.join(function(mouse, name) for name in (
        'psmouse_report_standard_buttons', 'psmouse_report_standard_motion',
        'psmouse_report_standard_packet', 'psmouse_probe', 'psmouse_initialize', 'psmouse_activate', 'psmouse_reset'))
    helpers += '\n' + '\n'.join(function(sources['libps2.c'], name)
                                for name in ('ps2_is_keyboard_id', 'ps2_adjust_timeout'))
    prefix = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
typedef uint8_t u8;
#define BIT(n) (1u<<(n))
enum {BTN_LEFT,BTN_RIGHT,BTN_MIDDLE,REL_X,REL_Y};
enum {PSMOUSE_PS2=1,PSMOUSE_SCALE11,PSMOUSE_ACTIVATED};
struct input_dev {int values[5];unsigned calls;};
static void input_report_key(struct input_dev *d,int code,int value){d->values[code]=!!value;d->calls++;}
static void input_report_rel(struct input_dev *d,int code,int value){d->values[code]=value;d->calls++;}
struct ps2dev {u8 cmdbuf[2];unsigned flags,cmdcnt;void *serio;};
struct psmouse {struct ps2dev ps2dev;unsigned rate,resolution,state;
 void (*set_rate)(struct psmouse *,unsigned);
 void (*set_resolution)(struct psmouse *,unsigned);
 void (*set_scale)(struct psmouse *,unsigned);};
static unsigned psmouse_max_proto,commands[8],count,warnings,fail_cmd,id,settings,bat,reset_id;
static void psmouse_set_state(struct psmouse *p,unsigned state){p->state=state;}
#define psmouse_warn(...) ((void)warnings++)
static void setting(struct psmouse *p,unsigned value){assert(p);(void)value;settings++;}
static int ps2_command(struct ps2dev *p,u8 *param,unsigned command) {
 assert(p&&count<8);commands[count++]=command;
 if(command==fail_cmd)return -EIO;
 if(command==0x02f2){assert(param);param[0]=(u8)id;}
 if(command==0x02ff){assert(param);param[0]=(u8)bat;param[1]=(u8)reset_id;}
 return 0;
}
static unsigned pauses,resumes;
static void serio_pause_rx(void *p){(void)p;pauses++;}
static void serio_continue_rx(void *p){(void)p;resumes++;}
#define msecs_to_jiffies(n) (n)
'''
    main = r'''
int main(void) {
 unsigned cases=0;
 for(int x=-255;x<=255;x++)for(int y=-255;y<=255;y++)for(unsigned b=0;b<8;b++) {
  u8 packet[3]={(u8)(8|b|(x<0?16:0)|(y<0?32:0)),(u8)x,(u8)y};
  struct input_dev d={0};psmouse_report_standard_packet(&d,packet);
  assert(d.calls==5&&d.values[REL_X]==x&&d.values[REL_Y]==-y);
  assert(d.values[BTN_LEFT]==!!(b&1)&&d.values[BTN_RIGHT]==!!(b&2)&&d.values[BTN_MIDDLE]==!!(b&4));
  cases++;
 }
 assert(cases==2088968);
 /* The original decoder treats a zero data byte as zero even with sign set.
  * Therefore a future producer must split -256, not encode it as sign+0. */
 for(unsigned header=0;header<256;header++) {
  u8 packet[3]={(u8)header,0,0};struct input_dev d={0};
  psmouse_report_standard_packet(&d,packet);
  assert(d.values[REL_X]==0&&d.values[REL_Y]==0);
 }
 struct psmouse p={.rate=100,.resolution=200,.set_rate=setting,.set_resolution=setting,.set_scale=setting};
 for(id=0;id<256;id++) {
  count=warnings=fail_cmd=0;
  int rc=psmouse_probe(&p);
  bool accepted=id==0||id==3||id==4||id==255;
  assert(rc==(accepted?0:-ENODEV));
  assert(count==(accepted?2u:1u)&&commands[0]==PSMOUSE_CMD_GETID);
  if(accepted)assert(commands[1]==PSMOUSE_CMD_RESET_DIS);
 }
 id=0;count=warnings=0;fail_cmd=PSMOUSE_CMD_GETID;
 assert(psmouse_probe(&p)==-EIO&&count==1&&!warnings);
 count=warnings=0;fail_cmd=PSMOUSE_CMD_RESET_DIS;
 assert(psmouse_probe(&p)==0&&count==2&&warnings==1);
 psmouse_max_proto=PSMOUSE_PS2;settings=0;psmouse_initialize(&p);assert(settings==0);
 psmouse_max_proto=99;psmouse_initialize(&p);assert(settings==3);
 count=warnings=fail_cmd=0;p.state=0;
 assert(psmouse_activate(&p)==0&&p.state==PSMOUSE_ACTIVATED&&count==1&&commands[0]==PSMOUSE_CMD_ENABLE);
 count=warnings=0;fail_cmd=PSMOUSE_CMD_ENABLE;p.state=0;
 assert(psmouse_activate(&p)==-1&&p.state==0&&warnings==1);
 fail_cmd=0;
 for(bat=0;bat<256;bat++)for(reset_id=0;reset_id<256;reset_id++) {
  count=0;
  assert(psmouse_reset(&p)==((bat==0xaa||reset_id==0)?0:-EIO));
  assert(count==1&&commands[0]==PSMOUSE_CMD_RESET_BAT);
 }
 count=0;fail_cmd=PSMOUSE_CMD_RESET_BAT;assert(psmouse_reset(&p)==-EIO);
 /* GETID's encoded receive count is two, but standard mouse ID 00 completes
  * after one byte. Retain keyboard IDs and the rejected AA special case. */
 for(unsigned first=0;first<256;first++) {
  struct ps2dev q={.cmdbuf={0,(u8)first},.flags=15,.cmdcnt=1};
  pauses=resumes=0;
  int t=ps2_adjust_timeout(&q,PS2_CMD_GETID,500);
  bool keyboard=first==0xab||first==0xac||first==0x2b||first==0x5d||first==0x60||first==0x47;
  assert(t==(keyboard?500:0));assert(q.cmdcnt==(keyboard?1u:0u));
  assert(q.flags==(keyboard?15u:0u)&&pauses==resumes);
 }
 return 0;
}
'''
    code = prefix + defs + '\n' + helpers + main
    mutations = {
        'wrong_y_direction': ('input_report_rel(dev, REL_Y, -y);', 'input_report_rel(dev, REL_Y, y);'),
        'lost_x_sign': ('((packet[0] << 4) & 0x100)', '0'),
        'lost_short_id_completion': ('ps2dev->flags = ps2dev->cmdcnt = 0;', 'ps2dev->flags = 0;'),
    }
    with tempfile.TemporaryDirectory(prefix='eve-psmouse-') as tmp:
        root = Path(tmp)
        for name, edit in [('original', None), *mutations.items()]:
            body = code
            if edit:
                assert edit[0] in body
                body = body.replace(*edit, 1)
            src = root / (name + '.c');exe = root / (name + '.exe')
            src.write_text(body)
            subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror', str(src), '-o', str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, timeout=15)
            if (result.returncode == 0) != (name == 'original'):
                raise AssertionError((name, result.returncode, result.stderr.decode(errors='replace')))
    return {
        'scope': __doc__, 'kernel_revision': REV,
        'sources': {name: {'sha256': digest, 'url': 'https://chromium.googlesource.com/chromiumos/third_party/kernel/+/' + REV + '/' + path}
                    for name, (path, digest) in PINS.items()},
        'config_sha256': hashlib.sha256(config).hexdigest(),
        'motion_button_cases': 2088968, 'zero_data_header_cases': 256,
        'probe_id_cases': 256, 'short_id_cases': 256, 'reset_response_cases': 65536,
        'probe_commands': ['0x02f2 GETID', '0x00f6 RESET_DIS'],
        'bare_initialize_callbacks': 0, 'activation_command': '0x00f4 ENABLE',
        'reset_command': '0x02ff RESET_BAT; bare protocol does not bypass the extension-path reset',
        'mutations_rejected': list(mutations),
        'controller_aux_implemented': False, 'mouse_device_implemented': False,
        'original_guest_pointer_events': False,
    }


if __name__ == '__main__':
    evidence = run()
    (ROOT / 'logs/eve-psmouse-contract.json').write_text(json.dumps(evidence, indent=2) + '\n')
    print(json.dumps(evidence, indent=2))

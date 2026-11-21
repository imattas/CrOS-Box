"""Pinned Eve PCI matching and revision mapping, not GPU initialization."""
import hashlib
import json
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PINS = {
    'i915_pciids.h': '9cb4f029a455b23233c56b547c6a63f9b32f65c1c95dc54909690aad31d08b93',
    'i915_pci.c': '643477d16f5edf7191ef296dcb2f09461fb2a244d186605d37e9e3ecd279b3b7',
    'i915_drv.h': 'd937d1b8925ecdde5ee841f1edffc88ad47ee297b0e3de6713e852b48b4a20ea',
    'intel_workarounds.c': '3c58fcc1c579e61263a23c6c364f49bf960acb928b1307343f39195452f6629d',
    'intel_sseu.c': '93fac1e3a700b603a9469553f05cbb7ba5ac7e2b366f0d7ae5c4bd9b0f925760',
    'intel_device_info.c': 'f087e5a4c79473b1597d964d6760348142400fe3c7c38d3881a4c3d5e125d631',
    'i915_reg.h': 'c18cf02b0714207acb3487c7baa7c857091ec4b65af368a313b616de5c5b3f0f',
}


def run():
    texts = {}
    for name, digest in PINS.items():
        raw = (ROOT / 'downloads' / ('eve-' + name)).read_bytes()
        if hashlib.sha256(raw).hexdigest() != digest:
            raise ValueError('Unexpected source: ' + name)
        texts[name] = raw.decode()
    pci = texts['i915_pci.c']
    if 'INTEL_KBL_GT2_IDS(&kbl_gt2_info)' not in pci:
        raise ValueError('Changed PCI mapping')
    if not re.search(r'kbl_gt2_info\s*=\s*\{\s*KBL_PLATFORM,\s*\.gt\s*=\s*2,\s*\}', pci):
        raise ValueError('Changed platform')
    drv = texts['i915_drv.h']
    enum = re.search(r'enum\s*\{\s*KBL_REVID_A0,.*?\};', drv, re.S)[0]
    layout = re.search(r'struct i915_rev_steppings \{.*?\};', drv, re.S)[0]
    table = re.search(r'const struct i915_rev_steppings kbl_revids\[\] = \{.*?\n\};',
                      texts['intel_workarounds.c'], re.S)[0]
    harness = '''
#include <stdint.h>
#include <stdio.h>
typedef uint8_t u8;
struct entry {uint32_t vendor,device,subvendor,subdevice,cls,mask;unsigned long data;};
static const struct entry ids[]={INTEL_KBL_ULX_GT2_IDS(2)};
static int matches(unsigned vendor,unsigned device,unsigned cls) {
 for(unsigned i=0;i<sizeof ids/sizeof ids[0];i++)
  if(ids[i].vendor==vendor && ids[i].device==device && (cls&ids[i].mask)==ids[i].cls)return 1;
 return 0;
}
'''
    harness += enum + '\n' + layout + '\n' + table
    harness += '''
int main(void) {
 if(sizeof ids/sizeof ids[0]!=1)return 1;
 for(unsigned d=0;d<65536;d++)
  if(matches(0x8086,d,0x030000)!=(d==0x591e) ||
     matches(0x8086,d,0x038000)!=(d==0x591e) ||
     matches(0x1002,d,0x030000) || matches(0x8086,d,0x020000))return 2;
 if(ids[0].subvendor!=UINT32_MAX || ids[0].subdevice!=UINT32_MAX || ids[0].data!=2)return 3;
 if(sizeof kbl_revids/sizeof kbl_revids[0]!=8)return 4;
 if(kbl_revids[2].gt_stepping!=KBL_REVID_C0 || kbl_revids[2].disp_stepping!=KBL_REVID_B0)return 5;
 /* PCI revision is an index, not a shared GT/display stepping ordinal. */
 if(kbl_revids[2].gt_stepping==KBL_REVID_B1 || kbl_revids[2].disp_stepping==KBL_REVID_B1)return 6;
 puts("262144 PCI comparisons; subsystem wildcards; original revision-2 mapping passed");
 return 0;
}
'''
    with tempfile.TemporaryDirectory(prefix='eve-identity-') as tmp:
        src, exe = Path(tmp) / 'probe.c', Path(tmp) / 'probe.exe'
        src.write_text(texts['i915_pciids.h'] + '\n' + harness)
        subprocess.run(['clang', '-std=c17', '-Wall', '-Wextra', '-Werror', str(src), '-o', str(exe)], check=True)
        output = subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout.strip()
    return dict(scope=__doc__, source_revision='ca5ac6161115', source_sha256=PINS,
                host_test=output, device='8086:591e', platform='INTEL_KABYLAKE', gt=2,
                reported_pci_revision=2, driver_gt_stepping='C0', driver_display_stepping='B0',
                observation_url='https://www.reddit.com/r/chromeos/comments/luzubq/anyone_else_ever_had_vanishing_hardware_wifi/',
                observation_limits='First-person lspci report with Google_Eve.9584.201.0; no raw config, subsystem or fuse dump; different firmware from retained AP',
                missing=['raw GEN8_FUSE2', 'enabled-slice GEN9_EU_DISABLE values', 'SKL_DFSM',
                         'coherent KBL memory/chipset profile', 'PCI and firmware attachment',
                         'power/clock and command execution', 'original guest GPU initialization'])


if __name__ == '__main__':
    print(json.dumps(run(), indent=2))

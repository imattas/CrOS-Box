"""Audit original driver matching; this does not select or fabricate a physical GPU identity."""
import hashlib,json,re,subprocess,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
PINS={
 'i915_pciids.h':'ebb9d052c104d0e72497b4e31e533644e909395fc3e8df6072576066a01aa27e',
 'i915_pci.c':'714b6258e6354a78fca2d9754434679b7d5a7a4b42acbae86ec518d04fb7149a',
 'intel_step.c':'ef03f758af7ad755833cf4cc1975a56dc6293a340c55f798a9f9809461aa9efb',
}
def run():
 texts={}
 for name,pin in PINS.items():
  raw=(ROOT/'downloads'/('hatch-'+name)).read_bytes()
  if hashlib.sha256(raw).hexdigest()!=pin: raise ValueError('Unexpected source '+name)
  texts[name]=raw.decode()
 pci=texts['i915_pci.c']
 if 'INTEL_CML_U_GT2_IDS(&cml_gt2_info)' not in pci:raise AssertionError('Unexpected device mapping')
 a=pci.index('#define CML_PLATFORM'); b=pci.index('#define GEN11_DEFAULT_PAGE_SIZES',a)
 if 'GEN9_FEATURES' not in pci[a:b] or 'PLATFORM(INTEL_COMETLAKE)' not in pci[a:b]:
  raise AssertionError('Unexpected CML platform')
 if not re.search(r'cml_gt2_info\s*=\s*\{\s*CML_PLATFORM,\s*\.gt\s*=\s*2,\s*\}',pci):
  raise AssertionError('Unexpected GT2 definition')
 if 'IS_COMETLAKE' in texts['intel_step.c'] or 'cml_revid' in texts['intel_step.c']:
  raise AssertionError('Review changed stepping mapping')
 harness=r'''
#include <stdint.h>
#include <stdio.h>
struct entry {uint32_t vendor,device,subvendor,subdevice,cls,mask;unsigned long data;};
static const struct entry ids[]={INTEL_CML_U_GT2_IDS(2)};
static int matches(unsigned vendor,unsigned device,unsigned cls) {
 for(unsigned i=0;i<sizeof ids/sizeof ids[0];i++)
  if(ids[i].vendor==vendor && ids[i].device==device && (cls&ids[i].mask)==ids[i].cls)return 1;
 return 0;
}
int main(void) {
 if(sizeof ids/sizeof ids[0]!=3)return 1;
 for(unsigned d=0;d<65536;d++) {
  int expected=d==0x9b41 || d==0x9bca || d==0x9bcc;
  if(matches(0x8086,d,0x030000)!=expected || matches(0x8086,d,0x038000)!=expected ||
     matches(0x1002,d,0x030000) || matches(0x8086,d,0x020000))return 2;
 }
 for(unsigned i=0;i<3;i++) {
  const struct entry *e=&ids[i];
  if(e->subvendor!=UINT32_MAX || e->subdevice!=UINT32_MAX || e->data!=2)return 3;
  printf("%u %u %u %u %u %u\n",e->vendor,e->device,e->subvendor,e->subdevice,e->cls,e->mask);
 }
 return 0;
}
'''
 with tempfile.TemporaryDirectory(prefix='cros-pci-id-') as tmp:
  src,exe=Path(tmp)/'probe.c',Path(tmp)/'probe.exe'
  src.write_text(texts['i915_pciids.h']+'\n'+harness,encoding='utf-8')
  subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror',str(src),'-o',str(exe)],check=True,timeout=60)
  output=subprocess.run([str(exe)],check=True,capture_output=True,text=True,timeout=10).stdout
 return dict(scope=__doc__,revision='a4b7ca125cbd',source_sha256=PINS,
             match_cases=65536*4,columns=['vendor','device','subvendor','subdevice','class','class_mask'],
             entries=[list(map(int,line.split())) for line in output.splitlines()],
             static_source_findings={'platform':'INTEL_COMETLAKE','features':'GEN9_FEATURES','gt':2,
                                     'dedicated_cml_stepping_table':False},
             missing=['physical Helios PCI revision/subsystem profile','applicable fuse and topology state',
                      'matching ROM/VBT and chipset integration'])
if __name__=='__main__':print(json.dumps(run(),indent=2))

"""Original Eve FLASH_INFO geometry versus the native read-only command model.
No flash programming, protection state, EC reset or firmware execution claim.
"""
from pathlib import Path
import hashlib,json,struct,subprocess,tempfile,unittest,zipfile
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_PROT_READ,UC_PROT_EXEC
from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_SP,UC_ARM_REG_LR,UC_ARM_REG_PC
from test_ec_dispatch_original import ROOT,BASE,ARGS,STOP,MEMBER,SECTIONS,inspect
HARNESS=r'''
#include "ec_read_commands.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static bool forbidden(void *c,uint32_t o,uint8_t *p,size_t n){(void)c;(void)o;(void)p;(void)n;abort();}
int main(int argc,char **argv){
 if(argc!=4)return 1;unsigned v=(unsigned)strtoul(argv[1],0,0),banks=(unsigned)strtoul(argv[2],0,0),fill=(unsigned)strtoul(argv[3],0,0);
 struct ec_read_backend b={forbidden,0,0};struct ec_packet_reply r;memset(&r,(int)fill,sizeof r);
 uint8_t p[]={(uint8_t)banks,(uint8_t)(banks>>8),0xff,0xa5};
 if(!ec_read_commands(&b,16,(uint8_t)v,p,4,&r))return 2;
 printf("%u %zu ",r.result,r.size);for(unsigned i=0;i<248;i++)printf("%02x",r.data[i]);puts("");return 0;
}
'''
class FlashInfo(unittest.TestCase):
 def test_original_geometry(self):
  package=ROOT/'downloads/eve-firmwareupdate';inspect(package)
  with zipfile.ZipFile(package) as archive:raw=archive.read(MEMBER)
  records=[]
  with tempfile.TemporaryDirectory() as temporary:
   directory=Path(temporary);source=directory/'model.c';binary=directory/'model.exe';source.write_text(HARNESS)
   subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'vmm/include'),str(source),str(ROOT/'vmm/src/ec_read_commands.c'),str(ROOT/'vmm/src/ec_flash_protect.c'),'-o',str(binary)],check=True,timeout=30)
   for section in SECTIONS:
    code=raw[section['offset']:section['offset']+0x38000]
    handler,_,mask=next(entry for entry in struct.iter_unpack('<III',code[section['table']-BASE:section['end']-BASE]) if entry[1]==16)
    self.assertEqual(mask,7)
    for version,banks in [(0,0),(1,0)]+[(2,n) for n in (0,1,256,65535)]:
     for fill in (0,0x5a,255):
      u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(BASE,0x38000);u.mem_write(BASE,code);u.mem_protect(BASE,0x38000,UC_PROT_READ|UC_PROT_EXEC);u.mem_map(ARGS,0x100000)
      u.mem_write(ARGS+6,bytes([version]));u.mem_write(ARGS+8,struct.pack('<I',ARGS+0x100));u.mem_write(ARGS+16,struct.pack('<I',ARGS+0x200));u.mem_write(ARGS+20,struct.pack('<H',248))
      params=struct.pack('<HBB',banks,255,0xa5);u.mem_write(ARGS+0x100,params);u.mem_write(ARGS+0x200,bytes([fill])*248)
      u.reg_write(UC_ARM_REG_R0,ARGS);u.reg_write(UC_ARM_REG_SP,ARGS+0xf000);u.reg_write(UC_ARM_REG_LR,STOP|1);u.emu_start(handler,STOP,count=10000)
      self.assertEqual(u.reg_read(UC_ARM_REG_PC),STOP);self.assertEqual(u.reg_read(UC_ARM_REG_R0),0)
      size=struct.unpack('<H',u.mem_read(ARGS+22,2))[0];self.assertEqual(size,24 if version==1 or version==2 and banks else 16)
      payload=bytes(u.mem_read(ARGS+0x200,248));self.assertEqual(bytes(u.mem_read(ARGS+0x100,4)),params)
      expected=f'0 {size} {payload.hex()}'
      actual=subprocess.check_output([str(binary),str(version),str(banks),str(fill)],timeout=5).decode().strip()
      self.assertEqual(actual,expected,(section['name'],version,banks,fill))
      self.assertEqual(bytes(u.mem_read(BASE,len(code))),code)
      records.append(dict(section=section['name'],handler=handler,mask=mask,version=version,banks=banks,fill=fill,size=size,payload=payload.hex()))
  (ROOT/'logs/eve-ec-flash-info-original.json').write_text(json.dumps(dict(scope=__doc__,ec_sha256=hashlib.sha256(raw).hexdigest(),comparisons=len(records),records=records),indent=2)+'\n')
if __name__=='__main__':unittest.main()

"""Original Eve zero-sample DUMP execution, including original mutex code.
Synthetic task/RAM fixtures; not full EC boot, sensor sampling or scheduler proof.
"""
from pathlib import Path
import json,struct,subprocess,tempfile,unittest,zipfile
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_PROT_READ,UC_PROT_EXEC
from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_SP,UC_ARM_REG_LR,UC_ARM_REG_PC
from test_ec_dispatch_original import ROOT,BASE,ARGS,STOP,MEMBER,SECTIONS,inspect
HARNESS=r"""
#include "ec_motion.h"
#include <stdio.h>
int main(void){
 struct ec_motion m;struct ec_packet_reply r;unsigned char p[13]={0};
 for(unsigned s=0;s<256;s++){
  ec_motion_init(&m);m.status=(unsigned char)s;
  if(!ec_motion_command(&m,43,1,p,sizeof p,&r))return 1;
  printf("%u %zu %02x%02x\n",r.result,r.size,r.data[0],r.data[1]);
 }
 return 0;
}
"""
class Motion(unittest.TestCase):
 def test_original_dump(self):
  package=ROOT/'downloads/eve-firmwareupdate';inspect(package)
  with zipfile.ZipFile(package) as z:raw=z.read(MEMBER)
  records=[]
  with tempfile.TemporaryDirectory() as d:
   source=Path(d)/'model.c';source.write_text(HARNESS);exe=Path(d)/'model.exe'
   subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'vmm/include'),str(source),str(ROOT/'vmm/src/ec_motion.c'),'-o',str(exe)],check=True,timeout=30)
   modeled=subprocess.check_output([str(exe)],timeout=5).decode().splitlines();self.assertEqual(len(modeled),256)
   for section,lock,dump in zip(SECTIONS,(0x1009c3c4,0x100a0d30),(0x10096c6e,0x100971fe)):
    code=raw[section['offset']:section['offset']+0x38000]
    handler,_,versions=next(e for e in struct.iter_unpack('<III',code[section['table']-BASE:section['end']-BASE]) if e[1]==43)
    self.assertEqual(versions,14)
    def literal(pc):
     op=struct.unpack_from('<H',code,pc-BASE)[0];self.assertEqual(op&0xf800,0x4800)
     return struct.unpack_from('<I',code,((pc+4)&~3)+(op&255)*4-BASE)[0]
    current=literal(lock+2);tasks=literal(lock+4);status=literal(dump)+0x90
    cases=[]
    for value in range(256):
     u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(BASE,0x38000);u.mem_write(BASE,code);u.mem_protect(BASE,0x38000,UC_PROT_READ|UC_PROT_EXEC);u.mem_map(ARGS,0x100000)
     # The original lock derives a task ID from this pointer. A valid synthetic
     # task slot and an uncontended zero mutex suffice; no function is stubbed.
     u.mem_write(current,struct.pack('<I',tasks+24));u.mem_write(status,bytes([value]))
     u.mem_write(ARGS+6,b'\x01');u.mem_write(ARGS+8,struct.pack('<I',ARGS+0x100));u.mem_write(ARGS+16,struct.pack('<I',ARGS+0x200));u.mem_write(ARGS+0x200,b'\x5a'*8)
     u.reg_write(UC_ARM_REG_R0,ARGS);u.reg_write(UC_ARM_REG_SP,ARGS+0xf000);u.reg_write(UC_ARM_REG_LR,STOP|1)
     u.emu_start(handler,STOP,count=1000);self.assertEqual(u.reg_read(UC_ARM_REG_PC),STOP)
     result=u.reg_read(UC_ARM_REG_R0);size=struct.unpack('<H',u.mem_read(ARGS+22,2))[0];self.assertEqual(size,2)
     payload=bytes(u.mem_read(ARGS+0x200,size)).hex();self.assertEqual(modeled[value],f'{result} {size} {payload}')
     self.assertEqual(bytes(u.mem_read(status,1)),bytes([value]));self.assertEqual(bytes(u.mem_read(ARGS+0x202,6)),b'\x5a'*6)
     cases.append(dict(status=value,result=result,size=size,payload=payload))
    records.append(dict(section=section['name'],handler=handler,versions=versions,current_task_pointer=current,task_array=tasks,status_address=status,cases=cases))
  (ROOT/'logs/eve-ec-motion-original.json').write_text(json.dumps(dict(scope=__doc__,comparisons=512,records=records),indent=2)+'\n')
if __name__=='__main__':unittest.main()

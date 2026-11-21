"""Original Eve panic reads and OLD_HOSTCMD mutation in synthetic retained RAM.
Not original panic generation, EC reset, sysjump or complete firmware boot.
"""
from pathlib import Path
import json,struct,subprocess,tempfile,unittest,zipfile
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_PROT_READ,UC_PROT_EXEC
from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_SP,UC_ARM_REG_LR,UC_ARM_REG_PC
from test_ec_dispatch_original import ROOT,BASE,ARGS,STOP,MEMBER,SECTIONS,inspect
HARNESS=r"""
#include "ec_panic.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void put32(unsigned char *p,unsigned n){for(unsigned i=0;i<4;i++)p[i]=(unsigned char)(n>>(8*i));}
int main(int argc,char **argv){
 if(argc!=4)return 2;unsigned size=(unsigned)strtoul(argv[1],0,0),flags=(unsigned)strtoul(argv[2],0,0),magic=(unsigned)strtoul(argv[3],0,0);
 struct ec_panic p;ec_panic_init(&p);for(unsigned i=0;i<116;i++)p.record[i]=(unsigned char)(i*13);
 p.record[2]=(unsigned char)flags;put32(p.record+108,size);put32(p.record+112,magic);
 for(unsigned round=0;round<2;round++){
  struct ec_packet_reply r={0};memset(r.data,0x5a,sizeof r.data);
  if(!ec_panic_command(&p,0xd3,0,NULL,0,&r))return 3;
  printf("%u %zu ",r.result,r.size);for(unsigned i=0;i<116;i++)printf("%02x",r.data[i]);printf(" ");for(unsigned i=0;i<116;i++)printf("%02x",p.record[i]);puts("");
 }return 0;
}
"""
class Panic(unittest.TestCase):
 def test_original_reads(self):
  package=ROOT/'downloads/eve-firmwareupdate';inspect(package)
  with zipfile.ZipFile(package) as z:raw=z.read(MEMBER)
  records=[]
  with tempfile.TemporaryDirectory() as d:
   source=Path(d)/'model.c';source.write_text(HARNESS);exe=Path(d)/'model.exe'
   subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'vmm/include'),str(source),str(ROOT/'vmm/src/ec_panic.c'),'-o',str(exe)],check=True,timeout=30)
   for section in SECTIONS:
    code=raw[section['offset']:section['offset']+0x38000]
    handler,_,versions=next(e for e in struct.iter_unpack('<III',code[section['table']-BASE:section['end']-BASE]) if e[1]==0xd3);self.assertEqual(versions,1)
    pc=(handler&~1)+2;op=struct.unpack_from('<H',code,pc-BASE)[0];self.assertEqual(op&0xff00,0x4c00)
    state=struct.unpack_from('<I',code,((pc+4)&~3)+(op&255)*4-BASE)[0];self.assertEqual(state,0x200c778c)
    cases=[]
    for size in (0,1,2,3,4,108,112,116):
     for flags in (0,4,128,255):
      for magic in (0,0x21636e50):
       u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(BASE,0x38000);u.mem_write(BASE,code);u.mem_protect(BASE,0x38000,UC_PROT_READ|UC_PROT_EXEC);u.mem_map(ARGS,0x100000)
       data=bytearray((i*13)&255 for i in range(116));data[2]=flags;struct.pack_into('<II',data,108,size,magic);u.mem_write(state,bytes(data))
       modeled=subprocess.check_output([str(exe),str(size),str(flags),str(magic)],timeout=5).decode().splitlines();self.assertEqual(len(modeled),2)
       rounds=[]
       for turn in range(2):
        u.mem_write(ARGS,bytes(0x300));u.mem_write(ARGS+16,struct.pack('<I',ARGS+0x100));u.mem_write(ARGS+20,struct.pack('<H',248));u.mem_write(ARGS+0x100,b'\x5a'*120)
        u.reg_write(UC_ARM_REG_R0,ARGS);u.reg_write(UC_ARM_REG_SP,ARGS+0xf000);u.reg_write(UC_ARM_REG_LR,STOP|1);u.emu_start(handler,STOP,count=1000);self.assertEqual(u.reg_read(UC_ARM_REG_PC),STOP)
        result=u.reg_read(UC_ARM_REG_R0);length=struct.unpack('<H',u.mem_read(ARGS+22,2))[0];payload=bytes(u.mem_read(ARGS+0x100,116)).hex();after=bytes(u.mem_read(state,116)).hex()
        self.assertEqual(modeled[turn],f'{result} {length} {payload} {after}');self.assertEqual(bytes(u.mem_read(ARGS+0x174,4)),b'\x5a'*4)
        rounds.append(dict(result=result,size=length,response=payload,state_after=after))
       cases.append(dict(size=size,flags=flags,magic=magic,rounds=rounds))
    records.append(dict(section=section['name'],handler=handler,state=state,cases=cases))
  (ROOT/'logs/eve-ec-panic-original.json').write_text(json.dumps(dict(scope=__doc__,comparisons=256,records=records),indent=2)+'\n')
if __name__=='__main__':unittest.main()

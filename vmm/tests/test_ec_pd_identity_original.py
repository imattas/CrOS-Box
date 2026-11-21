"""Bounded original Eve accessory handler with synthetic per-port identity state.
No VDM exchange, PD controller lifecycle or full EC firmware boot is claimed.
"""
from pathlib import Path
import json,struct,subprocess,tempfile,unittest,zipfile
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_PROT_READ,UC_PROT_EXEC
from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_SP,UC_ARM_REG_LR,UC_ARM_REG_PC
from test_ec_dispatch_original import ROOT,BASE,ARGS,STOP,MEMBER,SECTIONS,inspect
HARNESS=r"""
#include "ec_pd_identity.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv){
 if(argc!=5)return 2;unsigned port=(unsigned)strtoul(argv[1],0,0),id=(unsigned)strtoul(argv[2],0,0),image=(unsigned)strtoul(argv[3],0,0),seed=(unsigned)strtoul(argv[4],0,0);
 struct ec_pd_identity e;ec_pd_identity_init(&e);unsigned char hash[20],p=(unsigned char)port;
 for(unsigned i=0;i<20;i++)hash[i]=(unsigned char)(i*11);
 for(unsigned i=0;i<2;i++)if(!ec_pd_identity_store(&e,i,(uint16_t)id,hash,(uint8_t)image))return 3;
 struct ec_packet_reply r={0};memset(r.data,(int)seed,sizeof r.data);
 if(!ec_pd_identity_command(&e,0x112,0,&p,1,&r))return 4;
 printf("%u %zu ",r.result,r.size);for(unsigned i=0;i<32;i++)printf("%02x",r.data[i]);puts("");return 0;
}
"""
class Identity(unittest.TestCase):
 def test_original_handler(self):
  package=ROOT/'downloads/eve-firmwareupdate';inspect(package)
  with zipfile.ZipFile(package) as z:raw=z.read(MEMBER)
  records=[]
  with tempfile.TemporaryDirectory() as d:
   source=Path(d)/'model.c';source.write_text(HARNESS);exe=Path(d)/'model.exe'
   subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'vmm/include'),str(source),str(ROOT/'vmm/src/ec_pd_identity.c'),'-o',str(exe)],check=True,timeout=30)
   for section in SECTIONS:
    code=raw[section['offset']:section['offset']+0x38000]
    handler,_,versions=next(e for e in struct.iter_unpack('<III',code[section['table']-BASE:section['end']-BASE]) if e[1]==0x112);self.assertEqual(versions,1)
    pc=(handler&~1)+14;op=struct.unpack_from('<H',code,pc-BASE)[0];self.assertEqual(op&0xff00,0x4d00)
    state=struct.unpack_from('<I',code,((pc+4)&~3)+(op&255)*4-BASE)[0]
    self.assertEqual(code[pc+2-BASE:pc+4-BASE],bytes.fromhex('9821'))
    cases=[]
    for port in (0,1,2,255):
     for identity in (0,0xbeef):
      for image in (0,1,2,255):
       for seed in (0,0x5a):
        u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(BASE,0x38000);u.mem_write(BASE,code);u.mem_protect(BASE,0x38000,UC_PROT_READ|UC_PROT_EXEC);u.mem_map(ARGS,0x100000)
        for i in range(2):
         address=state+i*0x98;u.mem_write(address+0x7c,struct.pack('<H',identity));u.mem_write(address+0x80,bytes((j*11)&255 for j in range(20)));u.mem_write(address+0x94,bytes([image]))
        before=bytes(u.mem_read(state,0x130))
        u.mem_write(ARGS+8,struct.pack('<I',ARGS+0x100));u.mem_write(ARGS+0x100,bytes([port]));u.mem_write(ARGS+16,struct.pack('<I',ARGS+0x200));u.mem_write(ARGS+0x200,bytes([seed])*32)
        u.reg_write(UC_ARM_REG_R0,ARGS);u.reg_write(UC_ARM_REG_SP,ARGS+0xf000);u.reg_write(UC_ARM_REG_LR,STOP|1);u.emu_start(handler,STOP,count=1000)
        self.assertEqual(u.reg_read(UC_ARM_REG_PC),STOP);self.assertEqual(bytes(u.mem_read(state,0x130)),before)
        result=u.reg_read(UC_ARM_REG_R0);size=struct.unpack('<H',u.mem_read(ARGS+22,2))[0];payload=bytes(u.mem_read(ARGS+0x200,32)).hex()
        observed=subprocess.check_output([str(exe),str(port),str(identity),str(image),str(seed)],timeout=5).decode().split();self.assertEqual(observed,[str(result),str(size),payload])
        cases.append(dict(port=port,device_id=identity,image=image,seed=seed,result=result,size=size,memory=payload))
    records.append(dict(section=section['name'],handler=handler,state=state,stride=0x98,cases=cases))
  (ROOT/'logs/eve-ec-pd-identity-original.json').write_text(json.dumps(dict(scope=__doc__,comparisons=128,records=records),indent=2)+'\n')
if __name__=='__main__':unittest.main()

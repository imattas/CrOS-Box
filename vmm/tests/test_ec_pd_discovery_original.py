"""Original Eve PD discovery over retained identity fixtures, not VDM negotiation."""
from pathlib import Path
import json,struct,subprocess,tempfile,unittest,zipfile
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_PROT_READ,UC_PROT_EXEC
from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_SP,UC_ARM_REG_LR,UC_ARM_REG_PC
from test_ec_dispatch_original import ROOT,BASE,ARGS,STOP,MEMBER,SECTIONS,inspect
HARNESS=r'''
#include "ec_pd_discovery.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv){
 if(argc!=5)return 2;uint8_t port=(uint8_t)strtoul(argv[1],0,0);struct ec_pd_discovery d;ec_pd_discovery_init(&d);
 if(port<2){d.identity[port][0]=(uint32_t)strtoul(argv[2],0,0);d.identity[port][2]=(uint32_t)strtoul(argv[3],0,0);}
 struct ec_pd_discovery saved=d;struct ec_packet_reply r;memset(&r,atoi(argv[4]),sizeof r);
 if(!ec_pd_discovery_command(&d,0x113,0,&port,1,&r)||memcmp(&saved,&d,sizeof d))return 3;
 printf("%u %zu ",r.result,r.size);for(unsigned i=0;i<248;i++)printf("%02x",r.data[i]);puts("");return 0;
}
'''
class DiscoveryOriginal(unittest.TestCase):
 def test_original_identity(self):
  package=ROOT/'downloads/eve-firmwareupdate';inspect(package)
  with zipfile.ZipFile(package) as z:raw=z.read(MEMBER)
  records=[];total=0
  with tempfile.TemporaryDirectory() as d:
   src=Path(d)/'model.c';src.write_text(HARNESS);exe=Path(d)/'model.exe'
   subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'vmm/include'),str(src),str(ROOT/'vmm/src/ec_pd_discovery.c'),'-o',str(exe)],check=True,timeout=30)
   for section in SECTIONS:
    code=raw[section['offset']:section['offset']+0x38000]
    handler,_,mask=next(e for e in struct.iter_unpack('<III',code[section['table']-BASE:section['end']-BASE]) if e[1]==0x113);self.assertEqual(mask,1)
    pc=(handler&~1)+12;op=struct.unpack_from('<H',code,pc-BASE)[0];self.assertEqual(op&0xff00,0x4900)
    state=struct.unpack_from('<I',code,((pc+4)&~3)+(op&255)*4-BASE)[0]
    u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(BASE,0x38000);u.mem_write(BASE,code);u.mem_protect(BASE,0x38000,UC_PROT_READ|UC_PROT_EXEC);u.mem_map(ARGS,0x100000)
    cases=[]
    for port in (0,1,2,255):
     for vid in (0,0x18d1):
      for kind in range(8):
       for seed in (0,0x5a):
        header=vid|(kind<<27)|0xc4000000;product=0xbeef1234
        u.mem_write(state,bytes(0x23c*2))
        if port<2:u.mem_write(state+port*0x23c+8,struct.pack('<III',header,0,product))
        before=bytes(u.mem_read(state,0x23c*2))
        u.mem_write(ARGS,bytes(0x300));u.mem_write(ARGS+8,struct.pack('<I',ARGS+0x80));u.mem_write(ARGS+0x80,bytes([port]));u.mem_write(ARGS+16,struct.pack('<I',ARGS+0x100));u.mem_write(ARGS+20,struct.pack('<H',248));u.mem_write(ARGS+0x100,bytes([seed])*252)
        u.reg_write(UC_ARM_REG_R0,ARGS);u.reg_write(UC_ARM_REG_SP,ARGS+0xf000);u.reg_write(UC_ARM_REG_LR,STOP|1);u.emu_start(handler,STOP,count=1000);self.assertEqual(u.reg_read(UC_ARM_REG_PC),STOP)
        result=u.reg_read(UC_ARM_REG_R0);size=struct.unpack('<H',u.mem_read(ARGS+22,2))[0];payload=bytes(u.mem_read(ARGS+0x100,248))
        modeled=subprocess.check_output([str(exe),str(port),str(header),str(product),str(seed)],timeout=5).decode().strip()
        self.assertEqual(modeled,f'{result} {size} {payload.hex()}');self.assertEqual(before,bytes(u.mem_read(state,0x23c*2)));self.assertEqual(bytes(u.mem_read(ARGS+0x1f8,4)),bytes([seed])*4)
        cases.append(dict(port=port,header=header,product=product,seed=seed,result=result,size=size,payload=payload[:size].hex()));total+=1
    records.append(dict(section=section['name'],handler=hex(handler),policy=hex(state),cases=cases))
  (ROOT/'logs/eve-ec-pd-discovery-original.json').write_text(json.dumps(dict(scope=__doc__,comparisons=total,records=records),indent=2)+'\n')
if __name__=='__main__':unittest.main()

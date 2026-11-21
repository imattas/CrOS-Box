"""Original Eve no-supplier power-info queries; synthetic PD state, no electrical negotiation."""
from pathlib import Path
import hashlib,json,struct,subprocess,tempfile,unittest,zipfile
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_PROT_READ,UC_PROT_EXEC
from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_SP,UC_ARM_REG_LR,UC_ARM_REG_PC
from test_ec_dispatch_original import ROOT,BASE,ARGS,STOP,MEMBER,SECTIONS,inspect
HARNESS=r'''
#include "ec_pd_power.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv){
 if(argc!=7)return 2;unsigned port=(unsigned)strtoul(argv[1],0,0);
 if(port>1)return 3;struct ec_pd_power p;ec_pd_power_init(&p);
 p.port[port].rp=(uint8_t)strtoul(argv[2],0,0);p.port[port].capability=(uint8_t)strtoul(argv[3],0,0);
 p.port[port].connected=atoi(argv[4])!=0;p.port[port].source=atoi(argv[5])!=0;
 struct ec_pd_power before=p;struct ec_packet_reply r;memset(&r,atoi(argv[6]),sizeof r);uint8_t param=(uint8_t)port;
 if(!ec_pd_power_command(&p,0x103,0,&param,1,&r)||memcmp(&p,&before,sizeof p))return 4;
 printf("%u %zu ",r.result,r.size);for(unsigned i=0;i<248;i++)printf("%02x",r.data[i]);puts("");return 0;
}
'''
class PowerOriginal(unittest.TestCase):
 def test_original_no_supplier(self):
  package=ROOT/'downloads/eve-firmwareupdate';inspect(package)
  with zipfile.ZipFile(package) as z:raw=z.read(MEMBER)
  records=[];total=0
  with tempfile.TemporaryDirectory() as d:
   source=Path(d)/'model.c';source.write_text(HARNESS);exe=Path(d)/'model.exe'
   subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'vmm/include'),str(source),str(ROOT/'vmm/src/ec_pd_power.c'),'-o',str(exe)],check=True,timeout=30)
   for section,fill,connection,ready_sink,ready_source in [(SECTIONS[0],0x1008f59c,0x1009e880,9,25),(SECTIONS[1],0x1008f850,0x1009d450,8,23)]:
    code=raw[section['offset']:section['offset']+0x38000]
    handler,_,mask=next(e for e in struct.iter_unpack('<III',code[section['table']-BASE:section['end']-BASE]) if e[1]==0x103);self.assertEqual(mask,1)
    def literal(pc):
     op=struct.unpack_from('<H',code,pc-BASE)[0];self.assertEqual(op&0xf800,0x4800)
     return struct.unpack_from('<I',code,((pc+4)&~3)+(op&255)*4-BASE)[0]
    selected=literal(fill+4);available=literal(fill+0x1a);manager=literal(fill+0x90);pd=literal(connection)
    self.assertEqual(available,manager+4)
    op=struct.unpack_from('<H',code,connection+8-BASE)[0];self.assertEqual(op&0xf800,0x7800);state_offset=(op>>6)&31
    self.assertEqual(state_offset,6 if section['name']=='RO' else 4)
    cap_offset=struct.unpack_from('<H',code,fill+0x98-BASE)[0]&0xfff
    rp_offset=struct.unpack_from('<H',code,fill+0xda-BASE)[0]&0xfff
    self.assertEqual(cap_offset,0x84 if section['name']=='RO' else 0x94)
    self.assertEqual(rp_offset,0xa0 if section['name']=='RO' else 0xb0)
    supplier_bytes=cap_offset-4
    self.assertEqual(supplier_bytes,128 if section['name']=='RO' else 144)
    u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(BASE,0x38000);u.mem_write(BASE,code);u.mem_protect(BASE,0x38000,UC_PROT_READ|UC_PROT_EXEC);u.mem_map(ARGS,0x100000)
    cases=[]
    for port in (0,1):
     for rp in (0,1,2):
      for cap in (0,1,2):
       for connected in (0,1):
        for source_role in (0,1):
         for seed in (0,0x5a):
          u.mem_write(selected,b'\xff'*4);u.mem_write(available,b'\xff'*supplier_bytes)
          u.mem_write(manager+cap_offset,bytes([cap,cap]));u.mem_write(manager+rp_offset,bytes([rp,rp]));u.mem_write(pd,bytes(0x98*2))
          u.mem_write(pd+port*0x98,bytes([source_role]));state=(ready_source if source_role else ready_sink) if connected else 0
          u.mem_write(pd+port*0x98+state_offset,bytes([state]))
          regions=[(selected,4),(available,supplier_bytes),(manager+cap_offset,2),(manager+rp_offset,2),(pd,0x98*2)];before=[bytes(u.mem_read(a,n)) for a,n in regions]
          u.mem_write(ARGS,bytes(0x300));u.mem_write(ARGS+8,struct.pack('<I',ARGS+0x80));u.mem_write(ARGS+0x80,bytes([port]));u.mem_write(ARGS+16,struct.pack('<I',ARGS+0x100));u.mem_write(ARGS+20,struct.pack('<H',248));u.mem_write(ARGS+0x100,bytes([seed])*252)
          u.reg_write(UC_ARM_REG_R0,ARGS);u.reg_write(UC_ARM_REG_SP,ARGS+0xf000);u.reg_write(UC_ARM_REG_LR,STOP|1);u.emu_start(handler,STOP,count=10000);self.assertEqual(u.reg_read(UC_ARM_REG_PC),STOP)
          result=u.reg_read(UC_ARM_REG_R0);size=struct.unpack('<H',u.mem_read(ARGS+22,2))[0];payload=bytes(u.mem_read(ARGS+0x100,248))
          modeled=subprocess.check_output([str(exe),str(port),str(rp),str(cap),str(connected),str(source_role),str(seed)],timeout=5).decode().strip()
          self.assertEqual(modeled,f'{result} {size} {payload.hex()}',(section['name'],port,rp,cap,connected,source_role,seed))
          self.assertEqual(before,[bytes(u.mem_read(a,n)) for a,n in regions]);self.assertEqual(bytes(u.mem_read(ARGS+0x1f8,4)),bytes([seed])*4)
          cases.append(dict(port=port,rp=rp,capability=cap,connected=connected,source=source_role,seed=seed,result=result,size=size,payload=payload[:size].hex()));total+=1
    records.append(dict(section=section['name'],handler=hex(handler),selected=hex(selected),manager=hex(manager),pd=hex(pd),task_state_offset=state_offset,capability_offset=cap_offset,rp_offset=rp_offset,suppliers=supplier_bytes//16,cases=cases))
  (ROOT/'logs/eve-ec-pd-power-original.json').write_text(json.dumps(dict(scope=__doc__,comparisons=total,records=records),indent=2)+'\n')
if __name__=='__main__':unittest.main()

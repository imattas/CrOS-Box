"""Execute bounded original Eve Thumb dispatch/lookup code against the C model.
This is a host harness, not EC firmware boot or whole-device emulation.
"""
from pathlib import Path
import hashlib,json,struct,subprocess,sys,tempfile,unittest,zipfile
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_PROT_READ,UC_PROT_EXEC
from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_R4,UC_ARM_REG_R6,UC_ARM_REG_R7,UC_ARM_REG_PC,UC_ARM_REG_SP,UC_ARM_REG_LR
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'vmm/tools'))
from inspect_eve_ec import inspect,MEMBER
BASE=0x10088000
ARGS=0x20000000
STOP=ARGS+0x8000
SECTIONS=[dict(name='RO',offset=0x40,table=0x100a3478,end=0x100a3814,load_end=0x10091052,lookup=0x1009114c,dispatch_stop=0x10091176,versions=0x10090ac8),
          dict(name='RW',offset=0x40000,table=0x100a3bbc,end=0x100a3f64,load_end=0x10091fbe,lookup=0x100920b8,dispatch_stop=0x100920e2,versions=0x10091950)]
HARNESS=r"""
#include "ec_read_commands.h"
#include <stdio.h>
#include <stdlib.h>
static bool read_back(void *ctx,uint32_t off,uint8_t *p,size_t n){(void)ctx;(void)off;(void)p;(void)n;abort();}
int main(int argc,char **argv){
 if(argc!=4)return 2;unsigned cmd=(unsigned)strtoul(argv[1],0,0),v=(unsigned)strtoul(argv[2],0,0),target=(unsigned)strtoul(argv[3],0,0);
 uint8_t p[2]={(uint8_t)target,(uint8_t)(target>>8)};struct ec_packet_reply r={0};struct ec_read_backend b={read_back,0,0};
 bool ok=ec_read_commands(&b,(uint16_t)cmd,(uint8_t)v,p,cmd==8?(v?2:1):0,&r);
 printf("%u %u %zu ",ok,r.result,r.size);for(size_t i=0;i<r.size;i++)printf("%02x",r.data[i]);puts("");return 0;
}
"""
class Dispatch(unittest.TestCase):
 def test_original_machine_code(self):
  package=ROOT/'downloads/eve-firmwareupdate';inspect(package)
  with zipfile.ZipFile(package) as z:raw=z.read(MEMBER)
  records=[]
  with tempfile.TemporaryDirectory() as d:
   source=Path(d)/'model.c';source.write_text(HARNESS);exe=Path(d)/'model.exe'
   subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'vmm/include'),str(source),str(ROOT/'vmm/src/ec_read_commands.c'),str(ROOT/'vmm/src/ec_flash_protect.c'),'-o',str(exe)],check=True,timeout=30)
   for section in SECTIONS:
    code=raw[section['offset']:section['offset']+0x38000]
    table=code[section['table']-BASE:section['end']-BASE]
    entries=list(struct.iter_unpack('<III',table));self.assertEqual(len(entries),77 if section['name']=='RO' else 78)
    self.assertEqual(len({c for _,c,_ in entries}),len(entries));self.assertNotIn(0x400b,[c for _,c,_ in entries]);self.assertNotIn(0x105,[c for _,c,_ in entries]);self.assertNotIn(0x134,[c for _,c,_ in entries]);self.assertNotIn(0xa9,[c for _,c,_ in entries]);self.assertNotIn(0x121,[c for _,c,_ in entries])
    self.assertTrue(all(BASE<=p<BASE+len(code) and p&1 and v for p,c,v in entries))
    self.assertEqual(next(p for p,c,v in entries if c==8),section['versions']|1)
    u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(BASE,0x38000);u.mem_write(BASE,code);u.mem_protect(BASE,0x38000,UC_PROT_READ|UC_PROT_EXEC);u.mem_map(ARGS,0x10000)
    # Execute the actual literal load of the command-table end, not a guessed bound.
    u.emu_start(section['load_end']|1,section['load_end']+2,count=1)
    self.assertEqual(u.reg_read(UC_ARM_REG_R6),section['end'])
    cases=[]
    for command,version,target in [(c,v,0) for c in (0x400b,0x105,0x134,0xa9,0x121) for v in (0,1,31,255)]+[(8,v,t) for v in (0,1) for t in (1,8,11,13,16,17,0x67,0x98,0xa9)]+[(13,0,0),(8,1,0x102),(0x102,0,0)]:
     u.mem_write(ARGS,bytes(0x300));u.mem_write(ARGS+4,struct.pack('<HB',command,version));u.mem_write(ARGS+8,struct.pack('<I',ARGS+0x100));u.mem_write(ARGS+16,struct.pack('<I',ARGS+0x200));u.mem_write(ARGS+0x100,struct.pack('<H',target));u.reg_write(UC_ARM_REG_SP,ARGS+0xf000)
     if command in (0x400b,0x105,0x134,0xa9,0x121):
      u.reg_write(UC_ARM_REG_R4,ARGS);u.emu_start(section['lookup']|1,section['dispatch_stop'],count=1000)
      self.assertEqual(u.reg_read(UC_ARM_REG_PC),section['dispatch_stop']);result=u.reg_read(UC_ARM_REG_R7);size=0;payload=b''
     else:
      handler=section['versions'] if command==8 else (next(p for p,c,v in entries if c==command)&~1)
      u.mem_write(ARGS+0x200,b'\x5a'*8)
      u.reg_write(UC_ARM_REG_R0,ARGS);u.reg_write(UC_ARM_REG_LR,STOP|1);u.emu_start(handler|1,STOP,count=1000)
      self.assertEqual(u.reg_read(UC_ARM_REG_PC),STOP);result=u.reg_read(UC_ARM_REG_R0);size=struct.unpack('<H',u.mem_read(ARGS+22,2))[0];self.assertLessEqual(size,8);payload=bytes(u.mem_read(ARGS+0x200,size))
     out=subprocess.check_output([str(exe),str(command),str(version),str(target)],timeout=5).decode().strip().split()
     expected=['1',str(result),str(size)]+([payload.hex()] if size else [])
     self.assertEqual(out,expected,(section['name'],command,version,target))
     cases.append(dict(command=command,version=version,target=target,result=result,size=size,payload=payload.hex()))
    records.append(dict(section=section,table_sha256=hashlib.sha256(table).hexdigest(),code_sha256=hashlib.sha256(code).hexdigest(),entries=[dict(handler=p,command=c,versions=v) for p,c,v in entries],cases=cases))
  (ROOT/'logs/eve-ec-dispatch-original.json').write_text(json.dumps(dict(scope=__doc__,ec_sha256=hashlib.sha256(raw).hexdigest(),records=records),indent=2)+'\n')
if __name__=='__main__':unittest.main()

"""Compare mutable mask readback with original Eve RO/RW Thumb handlers."""
from pathlib import Path
import hashlib,json,struct,subprocess,tempfile,unittest,zipfile
from capstone import Cs,CS_ARCH_ARM,CS_MODE_THUMB
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_PROT_READ,UC_PROT_EXEC
from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_LR,UC_ARM_REG_PC,UC_ARM_REG_SP
from test_ec_dispatch_original import ROOT,BASE,ARGS,STOP,SECTIONS,inspect,MEMBER
HARNESS=r"""
#include "ec_events.h"
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char **argv){
 if(argc!=3)return 2;unsigned cmd=(unsigned)strtoul(argv[1],0,0);uint32_t mask=(uint32_t)strtoul(argv[2],0,0);
 struct ec_events e;ec_events_init(&e);uint8_t p[4];for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(mask>>(8*i));
 struct ec_packet_reply r;uint16_t set=cmd==0x88?0x8a:cmd==0x89?0x8b:0x8e;
 if(cmd==0x67){if(!ec_events_set_pending(&e,mask))return 3;}
 else if(!ec_event_commands(&e,set,0,p,4,&r)||r.result||r.size)return 3;
 if(!ec_event_commands(&e,(uint16_t)cmd,0,NULL,0,&r))return 4;
 printf("%u %zu ",r.result,r.size);for(size_t i=0;i<r.size;i++)printf("%02x",r.data[i]);puts("");return 0;
}
"""
class EventReadback(unittest.TestCase):
 def test_original_getters(self):
  package=ROOT/'downloads/eve-firmwareupdate';inspect(package)
  with zipfile.ZipFile(package) as z:raw=z.read(MEMBER)
  decoder=Cs(CS_ARCH_ARM,CS_MODE_THUMB);decoder.detail=True;records=[]
  with tempfile.TemporaryDirectory() as d:
   source=Path(d)/'model.c';source.write_text(HARNESS);exe=Path(d)/'model.exe'
   subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'vmm/include'),str(source),str(ROOT/'vmm/src/ec_events.c'),'-o',str(exe)],check=True,timeout=30)
   for section in SECTIONS:
    code=raw[section['offset']:section['offset']+0x38000]
    entries=list(struct.iter_unpack('<III',code[section['table']-BASE:section['end']-BASE]))
    u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(BASE,0x38000);u.mem_write(BASE,code);u.mem_protect(BASE,0x38000,UC_PROT_READ|UC_PROT_EXEC);u.mem_map(ARGS,0x10000);u.mem_map(0x200c0000,0x10000)
    for command in (0x88,0x89,0x8d):
     handler,_,versions=next(x for x in entries if x[1]==command);self.assertEqual(versions,1);address=handler&~1
     instructions=list(decoder.disasm(code[address-BASE:address-BASE+6],address));self.assertEqual(len(instructions),3)
     self.assertEqual(instructions[0].mnemonic,'ldr');self.assertTrue(instructions[0].op_str.startswith('r3, [pc,'));self.assertTrue(instructions[2].op_str.startswith('r3, [r3,'))
     literal=((address+4)&~3)+instructions[0].operands[1].mem.disp
     field=struct.unpack_from('<I',code,literal-BASE)[0]+instructions[2].operands[1].mem.disp
     self.assertTrue(0x200c0000<=field<=0x200cffff-3)
     cases=[]
     for mask in (0,1,2,0x2000,0x12345678,0x80000000,0xffffffff):
      u.mem_write(ARGS,bytes(0x300));u.mem_write(ARGS+16,struct.pack('<I',ARGS+0x100));u.mem_write(field,struct.pack('<I',mask));u.reg_write(UC_ARM_REG_R0,ARGS);u.reg_write(UC_ARM_REG_LR,STOP|1)
      u.emu_start(handler,STOP,count=100);self.assertEqual(u.reg_read(UC_ARM_REG_PC),STOP)
      result=u.reg_read(UC_ARM_REG_R0);size=struct.unpack('<H',u.mem_read(ARGS+22,2))[0];self.assertEqual(size,4);payload=bytes(u.mem_read(ARGS+0x100,size)).hex()
      observed=subprocess.check_output([str(exe),str(command),str(mask)],timeout=5).decode().split()
      self.assertEqual(observed,[str(result),str(size),payload]);cases.append(dict(mask=mask,result=result,payload=payload))
     records.append(dict(section=section['name'],command=command,handler=handler,state_address=field,cases=cases))
    # Empty MKBP state is independent of host-event pending bits. Execute the
    # original handler without function stubs or fabricated payloads.
    handler,_,versions=next(x for x in entries if x[1]==0x67);self.assertEqual(versions,1)
    u.mem_write(0x200c0000,bytes(0x10000));cases=[]
    for host_pending in (0,0x2000):
     u.mem_write(ARGS,bytes(0x300));u.mem_write(ARGS+16,struct.pack('<I',ARGS+0x100));u.mem_write(ARGS+0x100,b'\x5a'*8)
     u.reg_write(UC_ARM_REG_R0,ARGS);u.reg_write(UC_ARM_REG_LR,STOP|1);u.reg_write(UC_ARM_REG_SP,ARGS+0xf000)
     u.emu_start(handler,STOP,count=1000);self.assertEqual(u.reg_read(UC_ARM_REG_PC),STOP)
     result=u.reg_read(UC_ARM_REG_R0);size=struct.unpack('<H',u.mem_read(ARGS+22,2))[0]
     self.assertEqual((result,size),(9,0));self.assertEqual(bytes(u.mem_read(ARGS+0x100,8)),b'\x5a'*8)
     observed=subprocess.check_output([str(exe),'103',str(host_pending)],timeout=5).decode().split()
     self.assertEqual(observed,[str(result),str(size)])
     cases.append(dict(native_host_pending=host_pending,mkbp_state='zero-initialized synthetic RAM',result=result,size=size))
    records.append(dict(section=section['name'],command=0x67,handler=handler,cases=cases))
  (ROOT/'logs/eve-ec-events-original.json').write_text(json.dumps(dict(scope=__doc__,ec_sha256=hashlib.sha256(raw).hexdigest(),records=records),indent=2)+'\n')
if __name__=='__main__':unittest.main()

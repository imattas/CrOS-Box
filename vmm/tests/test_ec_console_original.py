"""Original Eve console ring handlers in synthetic RAM; not EC firmware boot."""
from pathlib import Path
import hashlib,json,random,struct,subprocess,tempfile,unittest,zipfile
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_PROT_READ,UC_PROT_EXEC
from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_SP,UC_ARM_REG_LR,UC_ARM_REG_PC
from test_ec_dispatch_original import ROOT,BASE,ARGS,STOP,MEMBER,SECTIONS,inspect
HARNESS=r'''
#include "ec_console.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <io.h>
#include <fcntl.h>
_Static_assert(sizeof(struct ec_console)==1048,"fixture layout");
_Static_assert(offsetof(struct ec_console,head)==0x40c,"head layout");
int main(void){
 _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
 struct ec_console c;uint32_t op[3];
 while(fread(&c,sizeof c,1,stdin)==1){
  if(fread(op,sizeof op,1,stdin)!=1)return 2;
  struct ec_packet_reply r;memset(&r,0x5a,sizeof r);r.result=0;r.size=0;
  uint8_t sub=(uint8_t)op[2];int status;
  if(op[0]==0)status=ec_console_putc(&c,sub);
  else status=ec_console_command(&c,(uint16_t)op[0],(uint8_t)op[1],&sub,1,&r)?0:-1;
  uint32_t result[3]={(uint32_t)status,r.result,(uint32_t)r.size};
  if(fwrite(result,sizeof result,1,stdout)!=1||fwrite(&c,sizeof c,1,stdout)!=1||fwrite(r.data,sizeof r.data,1,stdout)!=1)return 3;
  fflush(stdout);
 }return ferror(stdin)?4:0;
}
'''
class ConsoleOriginal(unittest.TestCase):
 def test_original_state_and_bytes(self):
  package=ROOT/'downloads/eve-firmwareupdate';inspect(package)
  with zipfile.ZipFile(package) as z:raw=z.read(MEMBER)
  records=[];comparisons=0
  with tempfile.TemporaryDirectory() as d:
   source=Path(d)/'harness.c';source.write_text(HARNESS);exe=Path(d)/'harness.exe'
   subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'vmm/include'),str(source),str(ROOT/'vmm/src/ec_console.c'),'-o',str(exe)],check=True,timeout=30)
   for section in SECTIONS:
    code=raw[section['offset']:section['offset']+0x38000]
    table={cmd:(handler,mask) for handler,cmd,mask in struct.iter_unpack('<III',code[section['table']-BASE:section['end']-BASE])}
    self.assertEqual(table[0x97][1],1);self.assertEqual(table[0x98][1],3)
    snapshot=table[0x97][0]&~1
    # Original LDR literal provides the start of the compact global block.
    op=struct.unpack_from('<H',code,snapshot-BASE)[0];self.assertEqual(op&0xff00,0x4a00)
    state=struct.unpack_from('<I',code,((snapshot+4)&~3)+(op&255)*4-BASE)[0]
    producer=snapshot+0x44;self.assertEqual(code[producer-BASE:producer-BASE+2],b'\x10\xb5')
    u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(BASE,0x38000);u.mem_write(BASE,code);u.mem_protect(BASE,0x38000,UC_PROT_READ|UC_PROT_EXEC);u.mem_map(ARGS,0x100000)
    digest=hashlib.sha256();count=0
    with subprocess.Popen([str(exe)],stdin=subprocess.PIPE,stdout=subprocess.PIPE) as model:
     try:
      def compare(cmd,version=0,sub=0):
       nonlocal comparisons,count
       before=bytes(u.mem_read(state,1048))
       model.stdin.write(before+struct.pack('<III',cmd,version,sub));model.stdin.flush()
       expected=model.stdout.read(12+1048+248);self.assertEqual(len(expected),1308)
       u.mem_write(ARGS,bytes(0x300));u.mem_write(ARGS+6,bytes([version]));u.mem_write(ARGS+8,struct.pack('<I',ARGS+0x80));u.mem_write(ARGS+0x80,bytes([sub]));u.mem_write(ARGS+16,struct.pack('<I',ARGS+0x100));u.mem_write(ARGS+20,struct.pack('<H',248));u.mem_write(ARGS+0x100,b'\x5a'*252)
       u.reg_write(UC_ARM_REG_R0,ARGS if cmd else 0);u.reg_write(UC_ARM_REG_R1,sub);u.reg_write(UC_ARM_REG_SP,ARGS+0xf000);u.reg_write(UC_ARM_REG_LR,STOP|1)
       u.emu_start(table[cmd][0] if cmd else producer|1,STOP,count=30000);self.assertEqual(u.reg_read(UC_ARM_REG_PC),STOP)
       result=u.reg_read(UC_ARM_REG_R0);size=struct.unpack('<H',u.mem_read(ARGS+22,2))[0]
       actual=struct.pack('<III',0 if cmd else result,result if cmd else 0,size)+bytes(u.mem_read(state,1048))+bytes(u.mem_read(ARGS+0x100,248))
       self.assertEqual(actual,expected,(section['name'],count,hex(cmd),version,sub))
       self.assertEqual(bytes(u.mem_read(ARGS+0x1f8,4)),b'\x5a'*4)
       digest.update(actual);comparisons+=1;count+=1
      # Empty, patterned, zero-interspersed and wrapped synthetic retained rings.
      rng=random.Random(0x97)
      for fixture in range(48):
       buf=bytes(1024) if fixture==0 else bytes(rng.randrange(256) if fixture%3 else (i%7!=0)*65 for i in range(1024))
       head=(0,1,511,1022,1023)[fixture%5];tail=(head+1)%1024 if fixture%4==0 else head
       layout=struct.pack('<I',head)+buf+struct.pack('<IIIII',head,(head+17)%1024,head,(head+991)%1024,tail)
       u.mem_write(state,layout)
       for ch in (10,0,65,255):compare(0,sub=ch)
       compare(0x97)
       for _ in range(6):compare(0x98,0)
       for _ in range(6):compare(0x98,1,1)
       compare(0x98,1,0);compare(0x98,1,255);compare(0x97)
       compare(0x98,1,1)
      model.stdin.close();self.assertEqual(model.wait(timeout=5),0)
     finally:
      if model.poll() is None:model.kill();model.wait()
    records.append(dict(section=section['name'],snapshot=hex(snapshot|1),read=hex(table[0x98][0]),producer=hex(producer|1),state=hex(state),comparisons=count,outputs_sha256=digest.hexdigest()))
  (ROOT/'logs/eve-ec-console-original.json').write_text(json.dumps(dict(scope=__doc__,comparisons=comparisons,records=records),indent=2)+'\n')
if __name__=='__main__':unittest.main()

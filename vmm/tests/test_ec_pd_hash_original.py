"""Original Eve accessory hash-cache insertion and replacement; no flash update."""
from pathlib import Path
import hashlib,json,random,struct,subprocess,tempfile,unittest,zipfile
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_PROT_READ,UC_PROT_EXEC
from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_SP,UC_ARM_REG_LR,UC_ARM_REG_PC
from test_ec_dispatch_original import ROOT,BASE,ARGS,STOP,MEMBER,SECTIONS,inspect
HARNESS=r'''
#include "ec_pd_hash.h"
#include <stdio.h>
#include <string.h>
#include <io.h>
#include <fcntl.h>
int main(void){
 _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
 struct ec_pd_hash h;ec_pd_hash_init(&h);uint8_t p[27];
 while(fread(p,27,1,stdin)==1){
  struct ec_packet_reply r;memset(&r,0x5a,sizeof r);
  if(!ec_pd_hash_command(&h,0x111,0,p,27,&r))return 2;
  uint32_t out[3]={r.result,(uint32_t)r.size,h.next};
  if(fwrite(out,sizeof out,1,stdout)!=1||fwrite(h.entry,sizeof h.entry,1,stdout)!=1||fwrite(r.data,sizeof r.data,1,stdout)!=1)return 3;
  fflush(stdout);
 }return ferror(stdin)?4:0;
}
'''
class HashOriginal(unittest.TestCase):
 def test_original_cache_sequence(self):
  package=ROOT/'downloads/eve-firmwareupdate';inspect(package)
  with zipfile.ZipFile(package) as z:raw=z.read(MEMBER)
  records=[];total=0
  with tempfile.TemporaryDirectory() as d:
   src=Path(d)/'model.c';src.write_text(HARNESS);exe=Path(d)/'model.exe'
   subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'vmm/include'),str(src),str(ROOT/'vmm/src/ec_pd_hash.c'),'-o',str(exe)],check=True,timeout=30)
   for section in SECTIONS:
    code=raw[section['offset']:section['offset']+0x38000]
    handler,_,mask=next(e for e in struct.iter_unpack('<III',code[section['table']-BASE:section['end']-BASE]) if e[1]==0x111);self.assertEqual(mask,1);entry=handler&~1
    def literal(pc):
     op=struct.unpack_from('<H',code,pc-BASE)[0];self.assertEqual(op&0xf800,0x4800)
     return struct.unpack_from('<I',code,((pc+4)&~3)+(op&255)*4-BASE)[0]
    base=literal(entry+14);table=literal(entry+56);op=struct.unpack_from('<H',code,entry+44-BASE)[0];self.assertEqual(op&0xf800,0x6800);cursor=base+((op>>6)&31)*4
    self.assertEqual(cursor,table+110) # two alignment bytes after four packed 27-byte entries
    u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(BASE,0x38000);u.mem_write(BASE,code);u.mem_protect(BASE,0x38000,UC_PROT_READ|UC_PROT_EXEC);u.mem_map(ARGS,0x100000)
    rng=random.Random(0x111);ids=[0,1,2,3,4,5,6,7,8,9,8,9,1,0,2]+[rng.randrange(13) for _ in range(100)];digest=hashlib.sha256()
    with subprocess.Popen([str(exe)],stdin=subprocess.PIPE,stdout=subprocess.PIPE) as model:
     try:
      for device in ids:
       param=struct.pack('<H',device)+bytes(rng.randrange(256) for _ in range(25))
       model.stdin.write(param);model.stdin.flush();expected=model.stdout.read(368);self.assertEqual(len(expected),368)
       u.mem_write(ARGS,bytes(0x300));u.mem_write(ARGS+8,struct.pack('<I',ARGS+0x80));u.mem_write(ARGS+0x80,param);u.mem_write(ARGS+16,struct.pack('<I',ARGS+0x100));u.mem_write(ARGS+20,struct.pack('<H',248));u.mem_write(ARGS+0x100,b'\x5a'*252)
       u.reg_write(UC_ARM_REG_R0,ARGS);u.reg_write(UC_ARM_REG_SP,ARGS+0xf000);u.reg_write(UC_ARM_REG_LR,STOP|1);u.emu_start(handler,STOP,count=2000);self.assertEqual(u.reg_read(UC_ARM_REG_PC),STOP)
       result=u.reg_read(UC_ARM_REG_R0);size=struct.unpack('<H',u.mem_read(ARGS+22,2))[0];next_index=struct.unpack('<I',u.mem_read(cursor,4))[0]
       actual=struct.pack('<III',result,size,next_index)+bytes(u.mem_read(table,108))+bytes(u.mem_read(ARGS+0x100,248));self.assertEqual(actual,expected,(section['name'],device,total));self.assertEqual(bytes(u.mem_read(ARGS+0x1f8,4)),b'\x5a'*4)
       digest.update(actual);total+=1
      model.stdin.close();self.assertEqual(model.wait(timeout=5),0)
     finally:
      if model.poll() is None:model.kill();model.wait()
    records.append(dict(section=section['name'],handler=hex(handler),table=hex(table),cursor=hex(cursor),comparisons=len(ids),outputs_sha256=digest.hexdigest()))
  (ROOT/'logs/eve-ec-pd-hash-original.json').write_text(json.dumps(dict(scope=__doc__,comparisons=total,records=records),indent=2)+'\n')
if __name__=='__main__':unittest.main()

"""Original Eve GET_CHIP_INFO reads and formatting with synthetic identity inputs.

Revision sweeps establish handler behavior, NOT a physical Eve revision value.
No native response, original-guest progress, firmware patch or EC boot is implied.
"""
import hashlib,json,struct,unittest,zipfile
from unicorn import (Uc,UcError,UC_ARCH_ARM,UC_MODE_THUMB,UC_PROT_READ,
                     UC_PROT_EXEC,UC_HOOK_MEM_READ,UC_HOOK_MEM_READ_UNMAPPED,UC_ERR_READ_UNMAPPED)
from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_SP,UC_ARM_REG_LR,UC_ARM_REG_PC
from test_ec_dispatch_original import ROOT,BASE,ARGS,STOP,MEMBER,SECTIONS,inspect

VENDOR=0x400c1020
DEVICE=0x400c1022
REVISION=0x7ffc

class ChipInfo(unittest.TestCase):
 def test_original_reads_and_revision_format(self):
  package=ROOT/'downloads/eve-firmwareupdate';inspect(package)
  with zipfile.ZipFile(package) as archive:raw=archive.read(MEMBER)
  records=[];missing=[]
  for section in SECTIONS:
   code=raw[section['offset']:section['offset']+0x38000]
   handler,_,mask=next(entry for entry in struct.iter_unpack('<III',code[section['table']-BASE:section['end']-BASE]) if entry[1]==5)
   self.assertEqual(mask,1)
   def fixture(revision,fill):
    u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.mem_map(BASE,0x38000);u.mem_write(BASE,code);u.mem_protect(BASE,0x38000,UC_PROT_READ|UC_PROT_EXEC)
    u.mem_map(ARGS,0x100000);u.mem_map(0x400c1000,0x1000)
    u.mem_write(VENDOR,b'\x20');u.mem_write(DEVICE,b'\x16');u.mem_protect(0x400c1000,0x1000,UC_PROT_READ)
    if revision is not None:
     u.mem_map(0x7000,0x1000);u.mem_write(REVISION,bytes([revision]));u.mem_protect(0x7000,0x1000,UC_PROT_READ)
    u.mem_write(ARGS+4,struct.pack('<HB',5,0));u.mem_write(ARGS+16,struct.pack('<I',ARGS+0x200));u.mem_write(ARGS+20,struct.pack('<H',248));u.mem_write(ARGS+0x200,bytes([fill])*248)
    u.reg_write(UC_ARM_REG_R0,ARGS);u.reg_write(UC_ARM_REG_SP,ARGS+0xf000);u.reg_write(UC_ARM_REG_LR,STOP|1)
    reads=[]
    def read_hook(cpu,access,address,size,value,context):
     if not(BASE<=address<BASE+len(code) or ARGS<=address<ARGS+0x100000):reads.append((address,size))
    u.hook_add(UC_HOOK_MEM_READ,read_hook)
    return u,reads
   for revision in range(256):
    for fill in (0x5a,0xff):
     u,reads=fixture(revision,fill);u.emu_start(handler,STOP,count=10000)
     self.assertEqual(u.reg_read(UC_ARM_REG_PC),STOP);self.assertEqual(u.reg_read(UC_ARM_REG_R0),0)
     self.assertEqual(reads,[(VENDOR,1),(DEVICE,1),(REVISION,1)])
     self.assertEqual(struct.unpack('<H',u.mem_read(ARGS+22,2))[0],96)
     expected=bytearray([fill]*248)
     for offset,text in ((0,b'Nuvoton\0'),(32,b'NPCX586G\0'),(64,f'A.{revision:02x}\0'.encode())):
      expected[offset:offset+len(text)]=text
     reply=bytes(u.mem_read(ARGS+0x200,248));self.assertEqual(reply,bytes(expected))
     self.assertEqual(bytes(u.mem_read(BASE,len(code))),code)
     records.append(dict(section=section['name'],handler=handler,revision_fixture=revision,fill=fill,reads=reads,response=reply[:96].hex()))
   u,reads=fixture(None,0x5a)
   faults=[]
   def missing_read(cpu,access,address,size,value,context):
    faults.append((address,size));return False
   u.hook_add(UC_HOOK_MEM_READ_UNMAPPED,missing_read)
   with self.assertRaises(UcError) as error:u.emu_start(handler,STOP,count=10000)
   self.assertEqual(error.exception.errno,UC_ERR_READ_UNMAPPED)
   self.assertEqual(faults,[(REVISION,1)])
   self.assertNotEqual(u.reg_read(UC_ARM_REG_PC),STOP)
   self.assertEqual(struct.unpack('<H',u.mem_read(ARGS+22,2))[0],0)
   missing.append(dict(section=section['name'],pc=u.reg_read(UC_ARM_REG_PC),error='unmapped revision ROM; no command completion'))
  (ROOT/'logs/eve-ec-chip-info-original.json').write_text(json.dumps(dict(scope=__doc__,ec_sha256=hashlib.sha256(raw).hexdigest(),cases=len(records),records=records,missing_revision=missing),indent=2)+'\n')

if __name__=='__main__':unittest.main()

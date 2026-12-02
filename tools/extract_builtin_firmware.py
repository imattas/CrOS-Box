"""Extract named Linux built-in firmware records from a decompressed vmlinux.

This is a verifier for CONFIG_EXTRA_FIRMWARE output, not a guest-image
modifier. It only writes host-side evidence files under the requested output.
"""
import argparse, hashlib, json, struct
from pathlib import Path

def sections(elf):
    table=struct.unpack_from('<Q',elf,40)[0]; stride,count,si=struct.unpack_from('<HHH',elf,58)
    raw=[struct.unpack_from('<IIQQQQIIQQ',elf,table+i*stride) for i in range(count)]; namesec=raw[si]; names=elf[namesec[4]:namesec[4]+namesec[5]]; out=[]
    for s in raw:
        name=names[s[0]:].split(b'\0',1)[0].decode(errors='replace'); out.append((name,s[3],s[4],s[5]))
    return out
def va_to_file(secs,va,size=1):
    for name,addr,off,length in secs:
        if addr<=va and va+size<=addr+length:return off+(va-addr)
    raise ValueError(f'VA outside ELF sections: {va:x}')
def main():
    ap=argparse.ArgumentParser();ap.add_argument('elf',type=Path);ap.add_argument('--output',type=Path,default=Path('logs/builtin-firmware'));a=ap.parse_args(); d=a.elf.read_bytes(); secs=sections(d); names=[b'amdgpu/stoney_'+x+b'.bin' for x in (b'sdma',b'rlc',b'ce',b'me',b'mec',b'pfp',b'uvd',b'vce')]; ro=next((x for x in secs if x[0]=='.rodata'),None)
    if not ro:raise ValueError('missing .rodata')
    records=[]; a.output.mkdir(parents=True,exist_ok=True)
    for name in names:
        positions=[];start=0
        while True:
            i=d.find(name,start)
            if i<0:break
            positions.append(i);start=i+1
        found=None
        for occurrence in positions:
            name_va=ro[1]+(occurrence-ro[2]); needle=name_va.to_bytes(8,'little'); pos=0
            while True:
                j=d.find(needle,pos)
                if j<0:break
                if j+24<=len(d):
                    data_va,size=struct.unpack_from('<QQ',d,j+8)
                    try:
                        fo=va_to_file(secs,data_va,size)
                        if size and fo+size<=len(d):found=(fo,size);break
                    except ValueError:pass
                pos=j+1
            if found:break
        if not found:raise ValueError(f'no builtin descriptor for {name!r}')
        fo,size=found; payload=d[fo:fo+size]; out=a.output/(name.decode().replace('/','_'));out.write_bytes(payload); records.append({'name':name.decode(),'size':size,'sha256':hashlib.sha256(payload).hexdigest(),'file_offset':fo})
    report={'elf':str(a.elf.resolve()),'records':records};(a.output/'report.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
if __name__=='__main__':main()

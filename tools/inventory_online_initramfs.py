"""Read-only embedded-initramfs inventory for official recovery images."""
import argparse, hashlib, json, lzma, struct
from pathlib import Path
from inspect_installed import gpt, extract_kernel

LIMIT=256*1024*1024
def xz(data):
    d=lzma.LZMADecompressor(); raw=d.decompress(data,max_length=LIMIT+1)
    if not d.eof or len(raw)>LIMIT: raise ValueError('incomplete/oversized XZ')
    return raw,len(data)-len(d.unused_data)
def cpio(data):
    out={}; off=0
    while True:
        if data[off:off+6]!=b'070701': raise ValueError('invalid newc')
        fields=[int(data[off+6+i*8:off+14+i*8],16) for i in range(13)]
        size,namesize=fields[6],fields[11]; end=off+110+namesize
        name=data[off+110:end-1].decode(); start=(end+3)&~3; payload=data[start:start+size]
        off=(start+size+3)&~3
        if name=='TRAILER!!!': return out
        out[name]=(fields[1],payload)
def inspect_kernel(kernel):
    setup=((kernel[0x1f1] or 4)+1)*512
    rel,length=struct.unpack_from('<II',kernel,0x248); elf,consumed=xz(kernel[setup+rel:setup+rel+length])
    if elf[:6]!=b'\x7fELF\x02\x01': raise ValueError('not ELF64')
    table=struct.unpack_from('<Q',elf,40)[0]; stride,count,si=struct.unpack_from('<HHH',elf,58)
    secs=[struct.unpack_from('<IIQQQQIIQQ',elf,table+i*stride) for i in range(count)]; namesec=secs[si]; names=elf[namesec[4]:namesec[4]+namesec[5]]
    init=[s for s in secs if names[s[0]:].split(b'\0',1)[0]==b'.init.data']
    data=elf[init[0][4]:init[0][4]+init[0][5]]; hits=[]; pos=0
    while True:
        pos=data.find(b'\xfd7zXZ\0',pos)
        if pos<0: break
        try:
            raw,n=xz(data[pos:])
            if raw.startswith(b'070701'): hits.append((raw,cpio(raw)))
        except (lzma.LZMAError,ValueError): pass
        pos+=1
    if len(hits)!=1: raise ValueError(f'expected one archive, found {len(hits)}')
    raw,entries=hits[0]; mods=[p for p in entries if p.startswith(('lib/modules/','usr/lib/modules/')) or p.endswith(('.ko','.ko.xz','.ko.gz','.ko.zst'))]
    gpu=[p for p in mods if any(x in p.lower() for x in ('i915','amdgpu','drm','virtio','evdi'))]
    firmware=[p for p in entries if '/firmware/' in p or p.startswith('lib/firmware/') or p.startswith('usr/lib/firmware/')]
    return {'elf_sha256':hashlib.sha256(elf).hexdigest(),'archive_sha256':hashlib.sha256(raw).hexdigest(),'entry_count':len(entries),'module_paths':mods,'gpu_module_paths':gpu,'firmware_paths':firmware,'kernel_xz_bytes':consumed}
def main():
    ap=argparse.ArgumentParser(); ap.add_argument('images',nargs='+'); ap.add_argument('--output',default='logs/online-initramfs-inventory.json'); a=ap.parse_args(); out=[]
    for name in a.images:
        p=Path(name)
        with p.open('rb') as f:
            parts=gpt(f,p.stat().st_size,1); kp=next(x for x in parts if x['name']=='KERN-A'); f.seek(kp['start']*512); kernel,_=extract_kernel(f.read(kp['sectors']*512))
        row={'image':p.name,'kernel_sha256':hashlib.sha256(kernel).hexdigest()}
        try: row.update(inspect_kernel(kernel)); row['status']='archive found'
        except Exception as e: row.update(status='not proven',error=str(e))
        out.append(row); print(p.name,row['status'],row.get('gpu_module_paths',[]),flush=True)
    Path(a.output).parent.mkdir(exist_ok=True); Path(a.output).write_text(json.dumps(out,indent=2)+'\n')
if __name__=='__main__': main()

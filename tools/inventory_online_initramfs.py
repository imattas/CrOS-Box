"""Read-only embedded-initramfs inventory for official recovery images."""
import argparse, hashlib, json, lzma, struct, zlib
from pathlib import Path
from inspect_installed import gpt, extract_kernel

LIMIT=256*1024*1024
XZ_MAGIC=b'\xfd7zXZ\0'
ZSTD_MAGIC=b'\x28\xb5\x2f\xfd'
GZIP_MAGIC=b'\x1f\x8b'

def xz(data):
    d=lzma.LZMADecompressor(); raw=d.decompress(data,max_length=LIMIT+1)
    if not d.eof or len(raw)>LIMIT: raise ValueError('incomplete/oversized XZ')
    return raw,len(data)-len(d.unused_data)

def zstd(data):
    try:
        import zstandard
    except ImportError as e:
        raise RuntimeError('Zstandard kernel payload requires requirements-tools.txt') from e
    decoder=zstandard.ZstdDecompressor().decompressobj(
        write_size=1024*1024,read_across_frames=False
    )
    raw=bytearray()
    input_chunk=16*1024
    for offset in range(0,len(data),input_chunk):
        part=data[offset:offset+input_chunk]
        raw.extend(decoder.decompress(part))
        if len(raw)>LIMIT: raise ValueError('oversized Zstandard payload')
        if decoder.eof: break
    if not decoder.eof: raise ValueError('incomplete Zstandard payload')
    return bytes(raw),offset+len(part)-len(decoder.unused_data)

def gzip(data):
    decoder=zlib.decompressobj(16+zlib.MAX_WBITS)
    raw=bytearray()
    input_chunk=16*1024
    consumed=0
    for offset in range(0,len(data),input_chunk):
        part=data[offset:offset+input_chunk]
        while part:
            remaining=LIMIT+1-len(raw)
            chunk=decoder.decompress(part,remaining)
            raw.extend(chunk)
            if len(raw)>LIMIT: raise ValueError('oversized GZIP payload')
            consumed+=len(part)-len(decoder.unconsumed_tail)
            part=decoder.unconsumed_tail
            if decoder.eof: return bytes(raw),consumed-len(decoder.unused_data)
    if not decoder.eof: raise ValueError('incomplete GZIP payload')
    return bytes(raw),consumed

def decompress(data):
    if data.startswith(XZ_MAGIC): return xz(data),'xz'
    if data.startswith(ZSTD_MAGIC): return zstd(data),'zstd'
    if data.startswith(GZIP_MAGIC): return gzip(data),'gzip'
    raise ValueError(f'unsupported compression magic {data[:4].hex()}')
def cpio(data):
    out={}; off=0
    while True:
        if data[off:off+6] not in (b'070701',b'070702'): raise ValueError('invalid newc')
        fields=[int(data[off+6+i*8:off+14+i*8],16) for i in range(13)]
        size,namesize=fields[6],fields[11]; end=off+110+namesize
        name=data[off+110:end-1].decode(); start=(end+3)&~3; payload=data[start:start+size]
        off=(start+size+3)&~3
        if name=='TRAILER!!!': return out,off
        out[name]=(fields[1],payload)
def inspect_kernel(kernel):
    setup=((kernel[0x1f1] or 4)+1)*512
    rel,length=struct.unpack_from('<II',kernel,0x248)
    (elf,consumed),payload_compression=decompress(kernel[setup+rel:setup+rel+length])
    if elf[:6]!=b'\x7fELF\x02\x01': raise ValueError('not ELF64')
    table=struct.unpack_from('<Q',elf,40)[0]; stride,count,si=struct.unpack_from('<HHH',elf,58)
    secs=[struct.unpack_from('<IIQQQQIIQQ',elf,table+i*stride) for i in range(count)]; namesec=secs[si]; names=elf[namesec[4]:namesec[4]+namesec[5]]
    init=[s for s in secs if names[s[0]:].split(b'\0',1)[0]==b'.init.data']
    data=elf[init[0][4]:init[0][4]+init[0][5]]; hits=[]
    compression_magics=((XZ_MAGIC,'xz'),(ZSTD_MAGIC,'zstd'),(GZIP_MAGIC,'gzip'))
    for magic,compression in compression_magics:
        pos=0
        while True:
            pos=data.find(magic,pos)
            if pos<0: break
            try:
                (raw,compressed_size),used_compression=decompress(data[pos:])
                entries,archive_size=cpio(raw)
                hits.append((raw[:archive_size],entries,used_compression))
                pos+=max(compressed_size,1)
            except RuntimeError: raise
            except Exception: pos+=1
    if not hits:
        for marker in (b'070701',b'070702'):
            pos=0
            while True:
                pos=data.find(marker,pos)
                if pos<0: break
                try:
                    entries,archive_size=cpio(data[pos:])
                    hits.append((data[pos:pos+archive_size],entries,'none'))
                    pos+=archive_size
                except Exception: pos+=1
    if len(hits)!=1: raise ValueError(f'expected one archive, found {len(hits)}')
    raw,entries,archive_compression=hits[0]; mods=[p for p in entries if p.startswith(('lib/modules/','usr/lib/modules/')) or p.endswith(('.ko','.ko.xz','.ko.gz','.ko.zst'))]
    gpu=[p for p in mods if any(x in p.lower() for x in ('i915','amdgpu','drm','virtio','evdi'))]
    firmware=[p for p in entries if '/firmware/' in p or p.startswith('lib/firmware/') or p.startswith('usr/lib/firmware/')]
    return {'elf_sha256':hashlib.sha256(elf).hexdigest(),'archive_sha256':hashlib.sha256(raw).hexdigest(),'entry_count':len(entries),'module_paths':mods,'gpu_module_paths':gpu,'firmware_paths':firmware,'kernel_payload_compression':payload_compression,'initramfs_compression':archive_compression,'kernel_compressed_bytes':consumed}

def inspect_image(name):
    p=Path(name)
    row={'image':p.name,'kernel_sha256':None}
    try:
        with p.open('rb') as f:
            parts=gpt(f,p.stat().st_size,1)
            kp=next(x for x in parts if x['name']=='KERN-A')
            f.seek(kp['start']*512)
            kernel,_=extract_kernel(f.read(kp['sectors']*512))
        row['kernel_sha256']=hashlib.sha256(kernel).hexdigest()
        row.update(inspect_kernel(kernel))
        row['status']='archive found'
    except Exception as e:
        row.update(status='not proven',error=str(e))
    return row

def main():
    ap=argparse.ArgumentParser(); ap.add_argument('images',nargs='+'); ap.add_argument('--output',default='logs/online-initramfs-inventory.json'); a=ap.parse_args(); out=[]
    for name in a.images:
        row=inspect_image(name)
        out.append(row); print(row['image'],row['status'],row.get('gpu_module_paths',[]),flush=True)
    Path(a.output).parent.mkdir(exist_ok=True); Path(a.output).write_text(json.dumps(out,indent=2)+'\n')
if __name__=='__main__': main()

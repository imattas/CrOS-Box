"""Read-only, host-side GPT/signature selection for diagnostic direct boot.

Not original firmware execution, rollback protection, or a TPM trust boundary.
Trial-slot boot and persistent invalid-slot handling remain unsupported.
"""
import hashlib
from pathlib import Path
import struct
import subprocess
import tempfile
from inspect_installed import gpt, read_at, extract_kernel

ROOT=Path(__file__).resolve().parents[2]
KERNEL_TYPE='fe3a2a5d-4f32-41a7-b725-accc3285a309'
AP_HASH='84af3e24d8220155ff398c5227f5fea9f934060f314df8c8210b5574fa5186ec'

def candidates(parts):
    # vboot 1c0548d4: GptNextKernelEntry, descending priority, then entry order.
    eligible=[p for p in parts if p['type_guid']==KERNEL_TYPE and
              (p['attributes']>>48)&15 and ((p['attributes']>>56)&1 or (p['attributes']>>52)&15)]
    return sorted(eligible,key=lambda p:(-((p['attributes']>>48)&15),p['index']))

def validated_partitions(stream,size):
    if size%512 or size<4*512: raise ValueError('Invalid disk geometry')
    last=size//512-1
    parts=gpt(stream,size,1)
    if parts!=gpt(stream,size,last): raise ValueError('GPT copies disagree')
    primary=read_at(stream,512,512);backup=read_at(stream,last*512,512)
    if struct.unpack_from('<QQ',primary,24)!=(1,last) or struct.unpack_from('<QQ',backup,24)!=(last,1):
        raise ValueError('GPT header counterparts disagree')
    for begin,end in ((8,16),(20,24),(40,72),(80,92)):
        if primary[begin:end]!=backup[begin:end]: raise ValueError('GPT header fields disagree')
    if struct.unpack_from('<I',primary,8)[0]!=0x10000 or primary[20:24]!=bytes(4):
        raise ValueError('Unsupported GPT header revision/reserved field')
    first_usable,last_usable=struct.unpack_from('<QQ',primary,40)
    count,width=struct.unpack_from('<II',primary,80);table_sectors=(count*width+511)//512
    primary_table=struct.unpack_from('<Q',primary,72)[0];backup_table=struct.unpack_from('<Q',backup,72)[0]
    if not (2<=primary_table and primary_table+table_sectors<=first_usable<=last_usable<backup_table and backup_table+table_sectors<=last):
        raise ValueError('GPT metadata overlaps usable region')
    previous_end=first_usable-1;guids=set()
    for p in sorted(parts,key=lambda p:p['start']):
        end=p['start']+p['sectors']-1
        if p['start']<first_usable or end>last_usable: raise ValueError('Partition outside GPT usable region')
        if p['start']<=previous_end: raise ValueError('Overlapping GPT partitions')
        if p['guid'] in guids: raise ValueError('Duplicate partition GUID')
        previous_end=end;guids.add(p['guid'])
    return parts

def firmware_inputs():
    ap=(ROOT/'images/gumboz-stock-ap.bin').read_bytes()
    if hashlib.sha256(ap).hexdigest()!=AP_HASH: raise ValueError('Unpinned AP firmware')
    matches=[];start=0
    while (start:=ap.find(b'__FMAP__',start))>=0:
        if start+56<=len(ap) and ap[start+8:start+10]==b'\1\1' and struct.unpack_from('<QI',ap,start+10)==(0xff000000,len(ap)) and ap[start+22:start+54].split(b'\0')[0]==b'FLASH':
            matches.append(start)
        start+=8
    if len(matches)!=1: raise ValueError('Ambiguous pinned firmware map')
    fmap=matches[0];count=struct.unpack_from('<H',ap,fmap+54)[0];areas={}
    for i in range(count):
        offset,size,name,_=struct.unpack_from('<II32sH',ap,fmap+56+i*42)
        if offset+size>len(ap): raise ValueError('Firmware area outside image')
        areas[name.split(b'\0')[0].decode()]=ap[offset:offset+size]
    gbb=areas['GBB'];offset,size=struct.unpack_from('<II',gbb,24)
    if offset+size>len(gbb): raise ValueError('Root key outside GBB')
    return gbb[offset:offset+size],areas['VBLOCK_A'],areas['FW_MAIN_A']

def select_kernel(disk):
    disk=Path(disk).resolve(strict=True)
    evidence={'disk':str(disk),'firmware_sha256':AP_HASH,'firmware_slot':'A','attempts':[],
              'scope':'Host-side signature gate; no firmware execution, rollback, PCRs, or GPT writes'}
    with disk.open('rb') as stream, tempfile.TemporaryDirectory() as temporary:
        size=disk.stat().st_size;parts=validated_partitions(stream,size)
        paths=[Path(temporary)/n for n in ('root','vblock','body','kernel')]
        for path,data in zip(paths,firmware_inputs()): path.write_bytes(data)
        for p in candidates(parts):
            length=p['sectors']*512
            if length>64*1024*1024: raise ValueError('Kernel partition exceeds verifier bound')
            data=read_at(stream,p['start']*512,length);paths[3].write_bytes(data)
            verified=subprocess.run([str(ROOT/'vmm/build/vboot-chain-verify.exe'),*map(str,paths)],
                                    capture_output=True,timeout=10)
            attempt={'index':p['index'],'name':p['name'],'signature_returncode':verified.returncode,
                     'verification_log':(verified.stdout+verified.stderr).decode(errors='replace')}
            evidence['attempts'].append(attempt)
            if verified.returncode==1: continue
            if verified.returncode!=0: raise RuntimeError('Native verifier failed to execute normally')
            # Signed flags must permit non-developer, non-recovery boot. This is
            # only that mode check; rollback/miniOS policy are not implemented.
            flags=struct.unpack_from('<I',data,72)[0]
            if flags&5!=5: attempt['policy_rejection']='normal-mode keyblock flags';continue
            if not (p['attributes']>>56)&1:
                raise RuntimeError('Trial slot needs persistent retry update; refusing read-only boot')
            kernel,config=extract_kernel(data)
            if 'rdinit=' in config or 'init=/sbin/init' not in config or 'root_hexdigest=' not in config:
                raise ValueError('Selected kernel lacks supported original verified-root configuration')
            evidence.update(selected=p,kernel_partition_sha256=hashlib.sha256(data).hexdigest(),
                            extracted_kernel_sha256=hashlib.sha256(kernel).hexdigest(),keyblock_flags=flags)
            return {'partition':p,'kernel':kernel,'config':config,'evidence':evidence}
    raise RuntimeError('No eligible kernel passed signature and supported boot-policy checks')

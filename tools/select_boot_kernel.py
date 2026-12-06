"""Host-side GPT/signature selection for diagnostic direct boot.

Optional GPT attempt state lives in a separately identified private disk copy.
This is not original firmware execution, rollback protection, or a TPM trust
boundary.
"""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib
from inspect_installed import gpt, read_at, extract_kernel

ROOT=Path(__file__).resolve().parents[1]
KERNEL_TYPE='fe3a2a5d-4f32-41a7-b725-accc3285a309'
FIRMWARE_PROFILES={
    'gumboz': {
        'ap_path': ROOT/'images/gumboz-stock-ap.bin',
        'ap_sha256': '84af3e24d8220155ff398c5227f5fea9f934060f314df8c8210b5574fa5186ec',
    },
    'atlas': {
        'ap_path': ROOT/'images/all-board-recovery-firmware/atlas-beta-16883.23/atlas/ap.bin',
        'ap_sha256': '0e6630195345cfa0221d5e2b7da89b844de42d619f38b5eaa2faa1902aad3804',
    },
}
AP_HASH=FIRMWARE_PROFILES['gumboz']['ap_sha256']
PRIORITY_MASK=0xF << 48
TRIES_MASK=0xF << 52
SUCCESSFUL_MASK=1 << 56
KERNEL_VERIFIER_INPUT_LIMIT=64*1024*1024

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

def _sha256(path):
    digest=hashlib.sha256()
    with Path(path).open('rb') as stream:
        for block in iter(lambda:stream.read(1024*1024),b''): digest.update(block)
    return digest.hexdigest()

def initialize_private_copy(source,target):
    """Create/reuse an explicitly named private writable target image.

    A JSON sidecar binds reuse to the exact source path and digest. An existing
    unmanaged target is refused instead of being overwritten or trusted.
    """
    source=Path(source).resolve(strict=True);target=Path(target).resolve()
    if source==target: raise ValueError('GPT state copy must differ from source image')
    if target.exists() and target.samefile(source):
        raise ValueError('GPT state copy aliases the source image')
    manifest=Path(str(target)+'.cros-box-state.json')
    identity={'source':str(source),'source_sha256':_sha256(source)}
    if target.exists():
        if not manifest.is_file(): raise ValueError('Existing GPT state copy has no source manifest')
        try: stored=json.loads(manifest.read_text(encoding='utf-8'))
        except (OSError,json.JSONDecodeError) as error: raise ValueError('Invalid GPT state-copy manifest') from error
        if stored!=identity: raise ValueError('GPT state-copy source image changed or differs')
        return target
    if manifest.exists(): raise ValueError('GPT state-copy manifest exists without its image')
    target.parent.mkdir(parents=False,exist_ok=True)
    temporary=None
    try:
        with tempfile.NamedTemporaryFile(prefix=target.name+'.',suffix='.tmp',dir=target.parent,delete=False) as output:
            temporary=Path(output.name)
            with source.open('rb') as input_stream:
                for block in iter(lambda:input_stream.read(1024*1024),b''): output.write(block)
            output.flush();os.fsync(output.fileno())
        os.replace(temporary,target);temporary=None
        temporary_manifest=Path(str(manifest)+'.tmp')
        with temporary_manifest.open('x',encoding='utf-8') as output:
            json.dump(identity,output,sort_keys=True);output.write('\n');output.flush();os.fsync(output.fileno())
        os.replace(temporary_manifest,manifest)
    finally:
        if temporary is not None: temporary.unlink(missing_ok=True)
    return target

def _write_exact(stream,offset,data):
    stream.seek(offset)
    written=stream.write(data)
    if written!=len(data): raise OSError('Short GPT write')
    stream.flush()
    os.fsync(stream.fileno())

def update_entry_state(disk,partition_index,update):
    """Apply pinned vboot R154 TRY/BAD semantics and mirror GPT CRCs.

    Write order follows WriteAndFreeGptData: primary header, primary entries,
    secondary header, secondary entries. A write error is surfaced; like the
    upstream sequence, already completed writes are not rolled back.
    """
    if update not in ('try','bad'): raise ValueError('Unsupported GPT update')
    disk=Path(disk)
    with disk.open('r+b') as stream:
        size=os.fstat(stream.fileno()).st_size;parts=validated_partitions(stream,size)
        primary=bytearray(read_at(stream,512,512));last=size//512-1
        backup=bytearray(read_at(stream,last*512,512))
        primary_entries_lba,count,width=struct.unpack_from('<QII',primary,72)
        if not 1<=partition_index<=count: raise ValueError('GPT partition index out of range')
        backup_entries_lba=struct.unpack_from('<Q',backup,72)[0]
        if count!=struct.unpack_from('<I',backup,80)[0] or width!=struct.unpack_from('<I',backup,84)[0]:
            raise ValueError('GPT entry geometry differs')
        entry_bytes=count*width
        primary_entries=bytearray(read_at(stream,primary_entries_lba*512,entry_bytes))
        backup_entries=bytearray(read_at(stream,backup_entries_lba*512,entry_bytes))
        if primary_entries!=backup_entries: raise ValueError('GPT entry copies disagree')
        offset=(partition_index-1)*width
        if offset+56>len(primary_entries): raise ValueError('GPT partition index out of range')
        attrs=struct.unpack_from('<Q',primary_entries,offset+48)[0]
        successful=bool(attrs&SUCCESSFUL_MASK);tries=(attrs&TRIES_MASK)>>52
        updated=attrs
        if update=='try':
            if successful: return {'changed':False,'attributes':attrs}
            if tries>1: updated=(attrs&~TRIES_MASK)|((tries-1)<<52)
            else: updated=attrs&~(TRIES_MASK|PRIORITY_MASK)
        elif not successful:
            updated=attrs&~(TRIES_MASK|PRIORITY_MASK)
        if updated==attrs: return {'changed':False,'attributes':attrs}
        struct.pack_into('<Q',primary_entries,offset+48,updated)
        backup_entries[:]=primary_entries
        for header,entries in ((primary,primary_entries),(backup,backup_entries)):
            header_size=struct.unpack_from('<I',header,12)[0]
            struct.pack_into('<I',header,88,zlib.crc32(entries))
            struct.pack_into('<I',header,16,0)
            struct.pack_into('<I',header,16,zlib.crc32(header[:header_size]))
        _write_exact(stream,512,primary)
        _write_exact(stream,primary_entries_lba*512,primary_entries)
        _write_exact(stream,last*512,backup)
        _write_exact(stream,backup_entries_lba*512,backup_entries)
        validated_partitions(stream,size)
        return {'changed':True,'attributes':updated}

def firmware_profile_path(profile):
    try: return FIRMWARE_PROFILES[profile]['ap_path']
    except KeyError as error: raise ValueError(f'Unknown board profile: {profile}') from error

def firmware_profile_inputs(profile,slot,ap_path=None):
    """Load the hash-pinned AP trust chain and the firmware areas for one slot."""
    try: config=FIRMWARE_PROFILES[profile]
    except KeyError as error: raise ValueError(f'Unknown board profile: {profile}') from error
    if slot not in ('A','B'): raise ValueError(f'Unsupported firmware slot: {slot}')
    path=Path(ap_path) if ap_path is not None else config['ap_path']
    try: ap=path.read_bytes()
    except OSError as error: raise ValueError(f'Could not read {profile} AP firmware: {path}') from error
    if hashlib.sha256(ap).hexdigest()!=config['ap_sha256']:
        raise ValueError(f'{profile} AP firmware hash does not match its pinned profile')

    matches=[];start=0
    while (start:=ap.find(b'__FMAP__',start))>=0:
        if (start+56<=len(ap) and ap[start+8:start+10]==b'\1\1'
                and struct.unpack_from('<QI',ap,start+10)==(0xff000000,len(ap))
                and ap[start+22:start+54].split(b'\0')[0]==b'FLASH'):
            matches.append(start)
        start+=8
    if len(matches)!=1: raise ValueError(f'{profile} AP has no unique full-flash FMAP')
    fmap=matches[0];count=struct.unpack_from('<H',ap,fmap+54)[0]
    descriptor_end=fmap+56+count*42
    if descriptor_end>len(ap): raise ValueError('FMAP descriptor table outside AP image')
    areas={};area_ranges={}
    for i in range(count):
        offset,size,raw_name,_=struct.unpack_from('<II32sH',ap,fmap+56+i*42)
        if offset+size>len(ap): raise ValueError('FMAP area outside AP image')
        try: name=raw_name.split(b'\0')[0].decode('ascii')
        except UnicodeDecodeError as error: raise ValueError('FMAP area name is not ASCII') from error
        if not name: raise ValueError('FMAP area has an empty name')
        if name in areas: raise ValueError(f'Duplicate FMAP area: {name}')
        areas[name]=ap[offset:offset+size]
        area_ranges[name]=(offset,offset+size)
    required=('GBB',f'VBLOCK_{slot}',f'FW_MAIN_{slot}')
    missing=[name for name in required if name not in areas]
    if missing: raise ValueError(f'{profile} AP is missing FMAP areas: {", ".join(missing)}')
    gbb=areas['GBB']
    if len(gbb)<32: raise ValueError('GBB is too short for its root-key descriptor')
    offset,size=struct.unpack_from('<II',gbb,24)
    if not size or offset+size>len(gbb): raise ValueError('Root key outside GBB')
    if not areas[f'VBLOCK_{slot}'] or not areas[f'FW_MAIN_{slot}']:
        raise ValueError(f'{profile} FMAP slot {slot} has an empty verification area')
    required_ranges=sorted((area_ranges[name][0],area_ranges[name][1],name) for name in required)
    for previous,current in zip(required_ranges,required_ranges[1:]):
        if current[0]<previous[1]:
            raise ValueError(f'Required FMAP areas overlap: {previous[2]} and {current[2]}')
    return gbb[offset:offset+size],areas[f'VBLOCK_{slot}'],areas[f'FW_MAIN_{slot}']

def firmware_inputs(profile='gumboz',slot='A'):
    """Compatibility name for loading an explicit profile and same-slot areas."""
    return firmware_profile_inputs(profile,slot)

def kernel_slot(partition):
    """Return the A/B slot encoded by a ChromeOS KERN partition."""
    by_name={'KERN-A':'A','KERN-B':'B'}
    by_index={2:'A',4:'B'}
    name=partition.get('name','')
    name_slot=by_name.get(name)
    index_slot=by_index.get(partition.get('index'))
    if name_slot and partition.get('index') not in (None,2,4):
        raise ValueError('ChromeOS KERN name and GPT index disagree')
    if name_slot and index_slot and name_slot!=index_slot:
        raise ValueError('ChromeOS KERN name and GPT index disagree')
    if name_slot: return name_slot
    if name.startswith('KERN-'):
        raise ValueError(f'Unsupported ChromeOS KERN slot name: {name}')
    if index_slot: return index_slot
    raise ValueError('Cannot determine the ChromeOS KERN A/B slot')

def select_kernel(disk,state_copy=None,profile='gumboz'):
    if profile not in FIRMWARE_PROFILES: raise ValueError(f'Unknown board profile: {profile}')
    source=Path(disk).resolve(strict=True)
    disk=initialize_private_copy(source,state_copy) if state_copy is not None else source
    disk=Path(disk).resolve(strict=True)
    evidence={'disk':str(source),'board_profile':profile,
              'firmware_sha256':FIRMWARE_PROFILES[profile]['ap_sha256'],'firmware_slot':None,'attempts':[],
              'gpt_state_copy':str(disk) if state_copy is not None else None,
              'scope':'Host-side signature gate; optional private-copy GPT tries only; no firmware execution, rollback protection, PCRs, or protected trust anchor'}
    with disk.open('rb') as stream, tempfile.TemporaryDirectory() as temporary:
        size=disk.stat().st_size;parts=validated_partitions(stream,size)
        paths=[Path(temporary)/n for n in ('root','vblock','body','kernel')]
        for p in candidates(parts):
            slot=kernel_slot(p)
            for path,data in zip(paths[:3],firmware_inputs(profile,slot)): path.write_bytes(data)
            length=p['sectors']*512
            # vboot's verifier consumes the signed body length from the
            # kernel preamble. Large ChromeOS KERN partitions are padded well
            # beyond that body, so supply a bounded prefix and let the pinned
            # verifier reject any signed body that does not fit in it.
            supplied=min(length,KERNEL_VERIFIER_INPUT_LIMIT)
            data=read_at(stream,p['start']*512,supplied);paths[3].write_bytes(data)
            verified=subprocess.run([str(ROOT/'build/vboot-chain-verify.exe'),*map(str,paths)],
                                    capture_output=True,timeout=10)
            attempt={'index':p['index'],'name':p['name'],'slot':slot,'signature_returncode':verified.returncode,
                     'kernel_partition_bytes':length,
                     'kernel_bytes_supplied_to_verifier':len(data),
                     'kernel_verification_prefix_sha256':hashlib.sha256(data).hexdigest(),
                     'verification_log':(verified.stdout+verified.stderr).decode(errors='replace')}
            evidence['attempts'].append(attempt)
            if verified.returncode==1:
                attempt['policy_rejection']='signature verification failed'
                if state_copy is not None: attempt['gpt_update']=update_entry_state(disk,p['index'],'bad')
                continue
            if verified.returncode!=0: raise RuntimeError('Native verifier failed to execute normally')
            # Signed flags must permit non-developer, non-recovery boot. This is
            # only that mode check; rollback/miniOS policy are not implemented.
            flags=struct.unpack_from('<I',data,72)[0]
            if flags&5!=5:
                attempt['policy_rejection']='normal-mode keyblock flags'
                if state_copy is not None: attempt['gpt_update']=update_entry_state(disk,p['index'],'bad')
                continue
            if not (p['attributes']>>56)&1 and state_copy is None:
                raise RuntimeError('Trial slot needs a persistent private GPT state copy')
            try: kernel,config=extract_kernel(data)
            except ValueError as error:
                attempt['policy_rejection']=str(error)
                if state_copy is None: raise
                attempt['gpt_update']=update_entry_state(disk,p['index'],'bad')
                continue
            if 'rdinit=' in config or 'init=/sbin/init' not in config or 'root_hexdigest=' not in config:
                attempt['policy_rejection']='Selected kernel lacks supported original verified-root configuration'
                if state_copy is None: raise ValueError(attempt['policy_rejection'])
                attempt['gpt_update']=update_entry_state(disk,p['index'],'bad')
                continue
            if state_copy is not None and not (p['attributes']>>56)&1:
                attempt['gpt_update']=update_entry_state(disk,p['index'],'try')
                attempt['gpt_update']['timing']='Before diagnostic VM handoff, matching vboot R154 load-kernel path'
            evidence.update(selected=p,firmware_slot=slot,kernel_partition_bytes=length,
                            kernel_bytes_supplied_to_verifier=len(data),
                            kernel_verification_prefix_sha256=hashlib.sha256(data).hexdigest(),
                            extracted_kernel_sha256=hashlib.sha256(kernel).hexdigest(),keyblock_flags=flags)
            # Keep the historical whole-partition digest only when the entire
            # partition was supplied. A prefix digest must never be labeled as
            # the digest of the full GPT partition.
            if len(data)==length:
                evidence['kernel_partition_sha256']=hashlib.sha256(data).hexdigest()
            return {'partition':p,'kernel':kernel,'config':config,'evidence':evidence,'state_disk':str(disk)}
    raise RuntimeError('No eligible kernel passed signature and supported boot-policy checks')

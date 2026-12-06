"""Read-only GPU configuration audit for an original recovery image."""
import argparse, gzip, json, re, shlex, stat, lzma, struct, hashlib
from pathlib import Path
from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream
from inspect_installed import gpt, extract_kernel

def extract_kernel_elf_payload(payload):
    """Decode one Linux bzImage XZ payload, validating its observed trailer."""
    decoder=lzma.LZMADecompressor(format=lzma.FORMAT_XZ)
    try:
        elf=decoder.decompress(payload)
    except lzma.LZMAError as error:
        raise ValueError('invalid XZ kernel payload') from error
    if not decoder.eof:
        raise ValueError('incomplete XZ kernel payload')
    trailer=decoder.unused_data
    if trailer and (len(trailer)!=4 or int.from_bytes(trailer,'little')!=len(elf)):
        raise ValueError('unexpected bytes after XZ kernel payload')
    if not elf.startswith(b'\x7fELF'):
        raise ValueError('decompressed kernel payload is not an ELF image')
    return elf,trailer

def kernel_payload(kernel):
    if len(kernel)<0x250 or kernel[0x202:0x206]!=b'HdrS':
        raise ValueError('missing Linux x86 setup header')
    protocol=struct.unpack_from('<H',kernel,0x206)[0]
    if protocol<0x0208:
        raise ValueError('Linux boot protocol does not expose payload fields')
    setup_sects=kernel[0x1f1] or 4
    protected_start=(setup_sects+1)*512
    offset,length=struct.unpack_from('<II',kernel,0x248)
    start=protected_start+offset
    if not length or start>len(kernel) or length>len(kernel)-start:
        raise ValueError('Linux kernel payload lies outside bzImage')
    payload=kernel[start:start+length]
    if payload.startswith(b'\xfd7zXZ\x00'):
        codec='xz'
        elf,trailer=extract_kernel_elf_payload(payload)
    else:
        raise ValueError('unsupported Linux kernel payload compression')
    return elf,{'codec':codec,'offset':start,'compressed_bytes':length,
                'uncompressed_elf_bytes':len(elf),'trailer_hex':trailer.hex()}

def firmware_inventory(request_paths, root_firmware_paths, extra_firmware_paths):
    requests=sorted(set(request_paths))
    root_names={p.removeprefix('/lib/firmware/') for p in root_firmware_paths
                if p.startswith('/lib/firmware/')}
    extra=set(extra_firmware_paths)
    in_root=[p for p in requests if p in root_names]
    in_extra=[p for p in requests if p in extra]
    unaccounted=[p for p in requests if p not in root_names and p not in extra]
    if not requests:
        conclusion='No matching AMDGPU firmware request strings were found in the decompressed kernel ELF.'
    elif in_extra:
        conclusion=(f'{len(in_extra)} of {len(requests)} firmware request paths are listed in '
                    'CONFIG_EXTRA_FIRMWARE for build-time inclusion; this config record does not '
                    'verify the final firmware bytes or a guest firmware load.')
    elif in_root:
        conclusion=(f'{len(in_root)} of {len(requests)} firmware request paths have exact files in '
                    'ROOT-A; file presence does not verify firmware contents or a guest firmware load.')
    else:
        conclusion=('Kernel ELF contains firmware request path strings, not firmware payload evidence; '
                    'no matching ROOT-A files or CONFIG_EXTRA_FIRMWARE entries were found.')
    return {'request_paths_found_in_root':in_root,
            'request_paths_configured_as_extra_firmware':in_extra,
            'request_paths_unaccounted_for':unaccounted,
            'conclusion':conclusion}

def config_extra_firmware(config_lines):
    result=[]
    for line in config_lines:
        if line.startswith('CONFIG_EXTRA_FIRMWARE='):
            value=line.partition('=')[2]
            for item in shlex.split(value):
                result.extend(item.split())
    return sorted(set(result))

def root_kernel_config(fs):
    modules=fs.get('/lib/modules')
    versions=[entry.filename for entry in modules.iterdir() if entry.filename not in ('.','..')]
    if len(versions)!=1:
        return None,None,None
    base='/lib/modules/'+versions[0]+'/kernel/kernel/configs.ko'
    try:
        packed=fs.get(base+'.gz').open().read()
    except FileNotFoundError:
        try: packed=fs.get(base).open().read()
        except FileNotFoundError: return versions[0],None,None
    module=gzip.decompress(packed) if packed.startswith(b'\x1f\x8b') else packed
    start=module.find(b'IKCFG_ST')
    if start<0: return versions[0],None,None
    start+=len(b'IKCFG_ST');end=module.find(b'IKCFG_ED',start)
    if end<0: return versions[0],None,None
    config=gzip.decompress(module[start:end]).decode(errors='replace')
    return versions[0],config.splitlines(),hashlib.sha256(config.encode()).hexdigest()

def main():
    ap=argparse.ArgumentParser(); ap.add_argument('image',type=Path); ap.add_argument('--sha256'); ap.add_argument('--output',default='logs/kernel-gpu-config.json'); a=ap.parse_args()
    with a.image.open('rb') as stream:
        digest=hashlib.file_digest(stream,'sha256').hexdigest()
    if a.sha256 and digest.lower()!=a.sha256.lower(): raise ValueError('Recovery image SHA-256 mismatch')
    p=a.image; f=p.open('rb'); parts=gpt(f,p.stat().st_size,1); kp=next(x for x in parts if x['name']=='KERN-A'); f.seek(kp['start']*512); kernel,cmdline=extract_kernel(f.read(kp['sectors']*512)); rp=next(x for x in parts if x['name']=='ROOT-A'); fs=ExtFS(RangeStream(f,rp['start']*512,rp['sectors']*512)); stack=[('',fs.root)]; seen=set(); builtin=''; firmware=[]
    while stack:
        path,node=stack.pop();
        if node.filetype==stat.S_IFDIR:
            if node.inum in seen: continue
            seen.add(node.inum); stack.extend((path+'/'+n.filename,n) for n in node.iterdir() if n.filename not in ('.','..')); continue
        if path.endswith('/modules.builtin'):
            builtin=node.open().read().decode(errors='replace')
        if '/firmware/' in path.lower() and any(x in path.lower() for x in ('amdgpu','radeon','smu','psp','gc_','vcn')): firmware.append(path)
    mods=[x for x in builtin.splitlines() if any(y in x.lower() for y in ('drm','amdgpu','radeon','firmware_loader'))]
    elf,payload_info=kernel_payload(kernel)
    names=sorted(set(x.decode() for x in re.findall(rb'amdgpu/(?:stoney|picasso|raven2|raven)_[a-z0-9_]+\.bin',elf,re.I)))
    module_version,config_lines,config_sha256=root_kernel_config(fs)
    config_gpu=[x for x in (config_lines or []) if x.startswith(('CONFIG_DRM_AMDGPU=','CONFIG_DRM_RADEON=','CONFIG_DRM_SIMPLEDRM=','CONFIG_DRM_I915=','CONFIG_DRM_VIRTIO_GPU=','CONFIG_DRM_UDL=','CONFIG_DRM_EVDI=','CONFIG_EXTRA_FIRMWARE=','CONFIG_EXTRA_FIRMWARE_DIR=')) or x in ('# CONFIG_DRM_AMDGPU is not set','# CONFIG_DRM_RADEON is not set','# CONFIG_DRM_SIMPLEDRM is not set','# CONFIG_DRM_I915 is not set','# CONFIG_DRM_VIRTIO_GPU is not set','# CONFIG_DRM_UDL is not set','# CONFIG_DRM_EVDI is not set','# CONFIG_EXTRA_FIRMWARE is not set')]
    extra=config_extra_firmware(config_gpu)
    firmware_evidence=firmware_inventory(names,firmware,extra)
    result={'image':str(p.resolve()),'image_sha256':digest,'kernel_commandline':cmdline,'nomodeset_present':'nomodeset' in cmdline.split(),'drm_commandline_tokens':[x for x in cmdline.split() if re.search(r'(drm|amdgpu|radeon|modeset)',x,re.I)],'modules_builtin_gpu':mods,'built_in_interpretation':'modules.builtin entries are built into this kernel (not loadable modules)','root_firmware_paths':sorted(firmware),'root_kernel_module_version':module_version,'root_kernel_config_sha256':config_sha256,'kernel_gpu_and_firmware_config':config_gpu,'kernel_payload':payload_info,'kernel_elf_firmware_request_paths':names,'firmware_evidence':firmware_evidence,'firmware_conclusion':firmware_evidence['conclusion']}
    Path(a.output).parent.mkdir(exist_ok=True); Path(a.output).write_text(json.dumps(result,indent=2)+'\n'); print(json.dumps(result,indent=2))
if __name__=='__main__': main()

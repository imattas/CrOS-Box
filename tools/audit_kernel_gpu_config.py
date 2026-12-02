"""Read-only GPU configuration audit for an original recovery image."""
import argparse, json, re, stat, lzma, struct
from pathlib import Path
from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream
from inspect_installed import gpt, extract_kernel

def main():
    ap=argparse.ArgumentParser(); ap.add_argument('image',type=Path); ap.add_argument('--output',default='logs/kernel-gpu-config.json'); a=ap.parse_args()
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
    embedded=[x.decode(errors='replace') for x in (b'CONFIG_EXTRA_FIRMWARE',b'CONFIG_EXTRA_FIRMWARE_DIR',b'amdgpu/',b'radeon/') if x in kernel]
    setup=((kernel[0x1f1] or 4)+1)*512; rel,length=struct.unpack_from('<II',kernel,0x248); elf=lzma.decompress(kernel[setup+rel:setup+rel+length]); names=sorted(set(re.findall(rb'amdgpu/(?:stoney|picasso|raven2|raven)_[a-z0-9_]+\.bin',elf,re.I)))
    result={'image':str(p.resolve()),'kernel_commandline':cmdline,'nomodeset_present':'nomodeset' in cmdline.split(),'drm_commandline_tokens':[x for x in cmdline.split() if re.search(r'(drm|amdgpu|radeon|modeset)',x,re.I)],'modules_builtin_gpu':mods,'built_in_interpretation':'modules.builtin entries are built into this kernel (not loadable modules)','root_firmware_paths':sorted(firmware),'kernel_embedded_firmware_markers':embedded,'kernel_elf_embedded_amd_firmware_names':[x.decode() for x in names],'firmware_conclusion':'Matching AMDGPU firmware names are embedded in decompressed kernel ELF' if names else ('No matching amdgpu firmware path found' if not any('amdgpu' in x.lower() for x in firmware) else 'Firmware evidence requires matching names to be checked')}
    Path(a.output).parent.mkdir(exist_ok=True); Path(a.output).write_text(json.dumps(result,indent=2)+'\n'); print(json.dumps(result,indent=2))
if __name__=='__main__': main()

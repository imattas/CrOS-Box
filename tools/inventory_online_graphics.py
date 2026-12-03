"""Read-only inventory of downloaded ChromeOS recovery images.

The scanner never mounts or modifies an image. It records image/KERN-A hashes,
kernel GPU configuration hints, ROOT-A GPU modules and renderer libraries.
"""
import argparse, hashlib, json, re, stat, subprocess, tempfile
from pathlib import Path
from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream
from inspect_installed import gpt, extract_kernel

GPU_RE = re.compile(r"(i915|amdgpu|radeon|virtio[_-]?gpu|drm|gallium|mesa|gbm)", re.I)
BUILTIN_GPU_RE = re.compile(
    r"(i915|amdgpu|radeon|virtio[_-]?gpu|simpledrm|udl|evdi)", re.I
)
RENDER_RE = re.compile(r"(dri/.*\.so$|lib(egl|gles|gbm|vulkan|virglrenderer)|swiftshader|llvmpipe|lavapipe|swrast)", re.I)

def sha256_stream(f, start=0, count=None):
    f.seek(start); h=hashlib.sha256(); left=count
    while left is None or left:
        chunk=f.read(1024*1024 if left is None else min(1024*1024,left))
        if not chunk: break
        h.update(chunk)
        if left is not None: left -= len(chunk)
    return h.hexdigest()

def main():
    ap=argparse.ArgumentParser(); ap.add_argument('images', nargs='+'); ap.add_argument('--output', default='logs/online-graphics-inventory.json'); a=ap.parse_args()
    out={'scope':'read-only official recovery image inventory','images':[]}
    for raw in a.images:
        path=Path(raw); row={'image':path.name,'path':str(path.resolve()),'sha256':None,'partitions':{},'kernel':{},'root_gpu_paths':[],'root_builtin_gpu_drivers':[],'kernel_config_flags':{},'renderer_paths':[]}
        with path.open('rb') as f:
            size=path.stat().st_size; row['sha256']=sha256_stream(f,0,size)
            parts=gpt(f,size,1)
            if parts != gpt(f,size,size//512-1): raise ValueError(f'GPT copies disagree: {path}')
            for p in parts:
                if p['name'] in ('KERN-A','ROOT-A'): row['partitions'][p['name']]={'start':p['start'],'sectors':p['sectors'],'sha256':sha256_stream(f,p['start']*512,p['sectors']*512)}
            kp=next(p for p in parts if p['name']=='KERN-A'); rp=next(p for p in parts if p['name']=='ROOT-A')
            f.seek(kp['start']*512); kd=f.read(kp['sectors']*512); kernel,config=extract_kernel(kd)
            row['kernel']={'sha256':hashlib.sha256(kernel).hexdigest(),'commandline_gpu_tokens':[x for x in config.split() if GPU_RE.search(x)],'boot_args':config.split('CONFIG_CMDLINE=',1)[-1] if 'CONFIG_CMDLINE=' in config else ''}
            fs=ExtFS(RangeStream(f,rp['start']*512,rp['sectors']*512)); stack=[('',fs.root)]; seen=set()
            while stack:
                parent,node=stack.pop(); kind=node.filetype
                if kind==stat.S_IFDIR:
                    if node.inum in seen: continue
                    seen.add(node.inum)
                    stack.extend((parent+'/'+n.filename,n) for n in node.iterdir() if n.filename not in ('.','..'))
                    continue
                pth=parent or '/'; low=pth.lower(); link=node.link if kind==stat.S_IFLNK else ''
                if GPU_RE.search(low) and (low.endswith(('.ko','.ko.xz','.ko.zst','.builtin','.dep','.alias')) or '/lib/modules/' in low): row['root_gpu_paths'].append({'path':pth,'target':link or None})
                if low.endswith('/modules.builtin') and kind==stat.S_IFREG:
                    for module in node.open().read().decode('utf-8',errors='replace').splitlines():
                        if BUILTIN_GPU_RE.search(module):
                            row['root_builtin_gpu_drivers'].append({'module':module,'source':pth})
                if (low.startswith('/boot/config-') or low.endswith('/kernel-config')) and kind==stat.S_IFREG:
                    text=node.open().read().decode('utf-8',errors='replace')
                    for line in text.splitlines():
                        if line.startswith(('CONFIG_DRM=', 'CONFIG_DRM_I915=', 'CONFIG_DRM_AMDGPU=', 'CONFIG_DRM_RADEON=', 'CONFIG_DRM_VIRTIO_GPU=', 'CONFIG_DRM_SIMPLEDRM=', 'CONFIG_EXTRA_FIRMWARE=')) or line.startswith('# CONFIG_DRM_'):
                            row['kernel_config_flags'][line.split('=',1)[0].replace('# ','')] = line
                if RENDER_RE.search(low):
                    item={'path':pth,'target':link or None,'bytes':node.size}
                    if kind==stat.S_IFREG and node.size < 64*1024*1024 and low.endswith('.so'):
                        with tempfile.NamedTemporaryFile(suffix='.so') as tmp:
                            tmp.write(node.open().read()); tmp.flush()
                            r=subprocess.run(['llvm-readelf','-d',tmp.name],capture_output=True,text=True)
                        item['dt_needed']=[m.group(1) for line in r.stdout.splitlines() if (m:=re.search(r'\(NEEDED\).*\[(.+?)\]',line))]
                    row['renderer_paths'].append(item)
            row['root_gpu_paths'].sort(key=lambda x:x['path']); row['root_builtin_gpu_drivers'].sort(key=lambda x:x['module']); row['renderer_paths'].sort(key=lambda x:x['path'])
        row['early_frecon_drm']='not proven (embedded initramfs extraction is intentionally separate)' 
        out['images'].append(row); print(path.name, len(row['root_gpu_paths']), 'GPU paths', len(row['renderer_paths']), 'renderer paths', flush=True)
    Path(a.output).parent.mkdir(parents=True,exist_ok=True); Path(a.output).write_text(json.dumps(out,indent=2)+'\n')

if __name__=='__main__': main()

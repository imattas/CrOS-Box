"""Read-only inventory of downloaded ChromeOS recovery images.

The scanner never mounts or modifies an image. It records image/KERN-A hashes,
kernel GPU configuration hints, ROOT-A GPU modules and renderer libraries.
"""
import argparse, hashlib, json, re, shutil, stat, struct, subprocess, tempfile
from pathlib import Path
from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream
from inspect_installed import gpt, extract_kernel

GPU_RE = re.compile(r"(i915|amdgpu|radeon|virtio[_-]?gpu|drm|gallium|mesa|gbm)", re.I)
BUILTIN_GPU_RE = re.compile(
    r"(i915|amdgpu|radeon|virtio[_-]?gpu|simpledrm|udl|evdi)", re.I
)
UNIFIED_DRI_RE = re.compile(r"libgallium(?:[-_][^/]+)?\.so(?:\.\d+)*$", re.I)
RENDER_RE = re.compile(r"(dri/.*\.so$|lib(egl|gles|gbm|vulkan|virglrenderer)|swiftshader|llvmpipe|lavapipe|swrast)", re.I)
SHARED_LIBRARY_RE = re.compile(r"\.so(?:\.\d+)*$", re.I)
DRI_ENTRY_POINT_RE = re.compile(r"__driDriverGetExtensions_[a-zA-Z0-9_]+")


def inspect_renderer_elf(node, unified):
    """Read dynamic dependencies and defined public DRI entry points."""
    options = ["--dynamic"]
    if unified:
        options += ["--dyn-syms", "--wide"]
    with tempfile.TemporaryDirectory(prefix="cros-renderer-") as tmp:
        path = Path(tmp) / "renderer.so"
        with node.open() as source, path.open("wb") as destination:
            shutil.copyfileobj(source, destination)
        result = subprocess.run(
            ["llvm-readelf", *options, str(path)], capture_output=True, text=True,
        )
        if result.returncode:
            return {"elf_inspection_error": result.stderr.strip().replace(str(path), node.filename)}
        details = {"dt_needed": re.findall(r"\(NEEDED\).*?\[([^\]]+)\]", result.stdout)}
        if unified:
            with path.open("rb") as stream:
                details["sha256"] = hashlib.file_digest(stream, "sha256").hexdigest()
            details["dri_driver_exports"] = dri_driver_exports(result.stdout)
    return details


def dri_driver_exports(readelf_output):
    exports = set()
    for line in readelf_output.splitlines():
        fields = line.split()
        if len(fields) < 8 or not fields[0].endswith(":"):
            continue
        kind, binding, visibility, section, symbol = fields[3:8]
        name = symbol.partition("@")[0]
        if (kind == "FUNC" and binding in {"GLOBAL", "WEAK"}
                and visibility in {"DEFAULT", "PROTECTED"} and section != "UND"
                and DRI_ENTRY_POINT_RE.fullmatch(name)):
            exports.add(name)
    return sorted(exports)

def extract_kernel_config_only(data):
    """Read the vboot-addressed config without requiring a valid Linux header."""
    if len(data) < 112 or data[:8] != b"CHROMEOS":
        raise ValueError("Missing kernel keyblock")
    key_size = struct.unpack_from("<I", data, 16)[0]
    if not 112 <= key_size <= len(data) - 112:
        raise ValueError("Invalid keyblock size")
    preamble = data[key_size:]
    pre_size = struct.unpack_from("<I", preamble)[0]
    major, minor = struct.unpack_from("<II", preamble, 32)
    if major != 2 or minor < 1 or pre_size < 112:
        raise ValueError("Unsupported kernel preamble")
    load_address, boot_address = struct.unpack_from("<QQ", preamble, 48)
    body_size = struct.unpack_from("<I", preamble, 88)[0]
    body_start = key_size + pre_size
    if not 0 < body_size <= len(data) - body_start:
        raise ValueError("Kernel body outside partition")
    config_offset = boot_address - load_address - 8192
    if config_offset < 0 or config_offset + 4096 > body_size:
        raise ValueError("Kernel configuration outside kernel body")
    config = data[body_start + config_offset:body_start + config_offset + 4096]
    if b"\0" not in config:
        raise ValueError("Unterminated kernel configuration")
    return config.split(b"\0", 1)[0].decode("ascii")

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
            f.seek(kp['start']*512); kd=f.read(kp['sectors']*512)
            kernel_parse_error = None
            try:
                kernel, config = extract_kernel(kd)
            except ValueError as exc:
                kernel_parse_error = str(exc)
                config = extract_kernel_config_only(kd)
                kernel = None
            row['kernel']={'sha256':hashlib.sha256(kernel).hexdigest() if kernel is not None else None,'commandline_gpu_tokens':[x for x in config.split() if GPU_RE.search(x)],'boot_args':config.split('CONFIG_CMDLINE=',1)[-1] if 'CONFIG_CMDLINE=' in config else ''}
            if kernel_parse_error is not None:
                row['kernel']['binary_header_parse_error'] = kernel_parse_error
                row['kernel']['config_source'] = 'vboot preamble address; Linux binary header not validated'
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
                unified = bool(UNIFIED_DRI_RE.fullmatch(node.filename))
                if unified or RENDER_RE.search(low):
                    item={'path':pth,'target':link or None,'bytes':node.size}
                    if kind == stat.S_IFREG and (unified or (
                        node.size < 64*1024*1024 and SHARED_LIBRARY_RE.search(low)
                    )):
                        item.update(inspect_renderer_elf(node, unified))
                    row['renderer_paths'].append(item)
            row['root_gpu_paths'].sort(key=lambda x:x['path']); row['root_builtin_gpu_drivers'].sort(key=lambda x:x['module']); row['renderer_paths'].sort(key=lambda x:x['path'])
        row['early_frecon_drm']='not proven (embedded initramfs extraction is intentionally separate)' 
        out['images'].append(row); print(path.name, len(row['root_gpu_paths']), 'GPU paths', len(row['renderer_paths']), 'renderer paths', flush=True)
    Path(a.output).parent.mkdir(parents=True,exist_ok=True); Path(a.output).write_text(json.dumps(out,indent=2)+'\n')

if __name__=='__main__': main()

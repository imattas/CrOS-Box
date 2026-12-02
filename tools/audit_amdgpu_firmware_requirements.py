"""Compare built-in AMDGPU firmware requirements with an original ROOT-A."""
import argparse, json, stat
from pathlib import Path
from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream
from inspect_installed import gpt

def main():
    ap=argparse.ArgumentParser(); ap.add_argument('image',type=Path); ap.add_argument('--output',default='logs/amdgpu-firmware-requirements.json'); a=ap.parse_args()
    p=a.image; f=p.open('rb'); parts=gpt(f,p.stat().st_size,1); root=next(x for x in parts if x['name']=='ROOT-A'); fs=ExtFS(RangeStream(f,root['start']*512,root['sectors']*512)); stack=[('',fs.root)]; seen=set(); modinfo=b''; root_fw=[]
    while stack:
        path,node=stack.pop()
        if node.filetype==stat.S_IFDIR:
            if node.inum in seen: continue
            seen.add(node.inum); stack.extend((path+'/'+n.filename,n) for n in node.iterdir() if n.filename not in ('.','..')); continue
        if path.endswith('/modules.builtin.modinfo'): modinfo=node.open().read()
        if '/firmware/' in path.lower(): root_fw.append(path)
    strings=[x.decode(errors='replace') for x in modinfo.split(b'\0') if x]
    req=sorted({x.split('=',1)[1] for x in strings if x.startswith('amdgpu.firmware=')})
    result={'image':str(p.resolve()),'amdgpu_firmware_requirements':req,'requirement_count':len(req),'root_firmware_paths':sorted(root_fw),'matching_root_paths':sorted(x for x in root_fw if any(r in x for r in req)),'conclusion':'all requirements have matching ROOT-A paths' if req and all(any(r in x for x in root_fw) for r in req) else 'one or more built-in AMDGPU firmware requirements are absent from ROOT-A'}
    Path(a.output).parent.mkdir(exist_ok=True); Path(a.output).write_text(json.dumps(result,indent=2)+'\n'); print(json.dumps(result,indent=2))
if __name__=='__main__': main()

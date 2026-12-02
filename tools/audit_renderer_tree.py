"""Read-only ROOT-A pathname audit; does not inspect embedded archives or run drivers."""
import hashlib,json,stat,subprocess,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
from inspect_installed import gpt
from dissect.extfs import ExtFS
from dissect.util.stream import RangeStream

TARGETS=[
 ('eve','chromeos_15886.44.0_eve_recovery_stable-channel_mp-v5.bin','3931aa759548795818b08498946c16e5467be21ca98b83d4c3104beb15c8bb78'),
 ('hatch','chromeos_16836.33.0_hatch_recovery_stable-channel_HatchMPKeys-v14.bin','c7e35c901f70eee78ac5b05e8c2ab5238ad39d41d70a8524577dc21f285f3952'),
 ('link','chromeos_10895.78.0_link_recovery_stable-channel_mp-v5.bin','577740062673923b63e03558171863ef8c17ea4194dd69f835a54126c8f48571'),
 ('gumboz','chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin','08fd74a0f6a096f1aea8d488efd023b51335afd59b22bf3931aeaeef17878968')]
TOKENS=('swiftshader','swrast','virgl','virtio','gallium','llvmpipe','lavapipe','_dri.so','libegl','libgles','libvulkan','icd.d','/dri','/gbm')
result={'scope':__doc__,'tokens':TOKENS,'nm_version':subprocess.run(['llvm-nm','--version'],check=True,capture_output=True,text=True).stdout,'images':[]}
for board,name,expected in TARGETS:
 with (ROOT/'images'/name).open('rb') as f:
  digest=hashlib.file_digest(f,'sha256').hexdigest()
  if digest!=expected: raise ValueError('Image hash mismatch: '+name)
  size=f.seek(0,2);parts=gpt(f,size,1)
  if parts!=gpt(f,size,size//512-1):raise ValueError('GPT copies disagree')
  roots=[p for p in parts if p['name']=='ROOT-A']
  if len(roots)!=1:raise ValueError('Ambiguous ROOT-A')
  p=roots[0];fs=ExtFS(RangeStream(f,p['start']*512,p['sectors']*512))
  row={'board':board,'image':name,'sha256':digest,'root':p,'entries':0,'directories':0,'matches':[],'symlinks':[]}
  pending=[('',fs.root)];seen=set()
  while pending:
   path,node=pending.pop();row['entries']+=1
   kind=node.filetype
   link=node.link if kind==stat.S_IFLNK else None
   if any(t in path.lower() or (link and t in link.lower()) for t in TOKENS):
    item={'path':path or '/','type':stat.filemode(node.inode.i_mode)[0],'bytes':node.size}
    if link is not None:item['target']=link
    if kind==stat.S_IFREG:
     with node.open() as data:item['sha256']=hashlib.file_digest(data,'sha256').hexdigest()
     if path.endswith('.json') and node.size<65536:item['text']=node.open().read().decode()
     if '_dri.so' in path or 'libvulkan' in path or 'libvirglrenderer' in path:
      # Inspect an unchanged temporary copy. Never load or execute the ELF.
      with tempfile.TemporaryDirectory(prefix='crosbox-renderer-') as tmp:
       binary=Path(tmp)/'library.elf';binary.write_bytes(node.open().read())
       symbols=subprocess.run(['llvm-nm','--dynamic','--defined-only','--format=posix',str(binary)],check=True,capture_output=True,text=True).stdout
      item['exports_sha256']=hashlib.sha256(symbols.encode()).hexdigest()
      item['relevant_exports']=[line.split()[0] for line in symbols.splitlines() if any(t in line for t in ('__dri','virgl_renderer_','vk_icd','vkGetInstanceProcAddr'))]
    row['matches'].append(item)
   if link is not None:row['symlinks'].append({'path':path,'target':link})
   if kind==stat.S_IFDIR:
    if node.inum in seen:raise ValueError('Repeated directory inode: '+path)
    seen.add(node.inum);row['directories']+=1
    pending.extend((path+'/'+n.filename,n) for n in node.iterdir() if n.filename not in ('.','..'))
  row['matches'].sort(key=lambda x:x['path']);row['symlinks'].sort(key=lambda x:x['path'])
  result['images'].append(row)
  print(board,row['entries'],'entries',len(row['matches']),'matches',flush=True)
(ROOT/'logs/renderer-tree-audit.json').write_text(json.dumps(result,indent=2)+'\n')

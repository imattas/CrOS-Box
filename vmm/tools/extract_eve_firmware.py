"""Extract the pinned original Eve AP ROM, without executing the updater or changing the guest.

Run with the host inspection environment containing dissect.extfs/dissect.util.
Existing different output is never overwritten. Firmware binaries stay ignored.
"""
import argparse,hashlib,io,json,zipfile
from pathlib import Path
from inspect_installed import gpt
IMAGE_SHA='3931aa759548795818b08498946c16e5467be21ca98b83d4c3104beb15c8bb78'
UPDATER_SHA='fec94200e1e7378ed560538f2f32049cb66b84b55aeb11dca88e7c3d096baf0e'
ROM_SHA='c0b59a24a80ea6c2b7eb387632fd80f959ffe9bbbbc8a50e48375d648fda2e32'
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image',type=Path);parser.add_argument('output',type=Path)
    args=parser.parse_args()
    from dissect.extfs import ExtFS
    from dissect.util.stream import RangeStream
    with args.image.open('rb') as f:
        if hashlib.file_digest(f,'sha256').hexdigest()!=IMAGE_SHA:raise ValueError('Wrong original recovery image hash')
        root=next(x for x in gpt(f,args.image.stat().st_size,1) if x['name']=='ROOT-A')
        fs=ExtFS(RangeStream(f,root['start']*512,root['sectors']*512))
        updater=fs.get('/usr/sbin/chromeos-firmwareupdate').open().read()
    if hashlib.sha256(updater).hexdigest()!=UPDATER_SHA:raise ValueError('Wrong original updater hash')
    with zipfile.ZipFile(io.BytesIO(updater)) as z:
        manifest=json.loads(z.read('manifest.json'))
        member=manifest['eve']['host']['image'];rom=z.read(member)
    if len(rom)!=16777216 or hashlib.sha256(rom).hexdigest()!=ROM_SHA:raise ValueError('Wrong AP ROM hash or size')
    if args.output.exists():
        if args.output.stat().st_size!=len(rom) or args.output.read_bytes()!=rom:raise ValueError('Existing output differs; refusing overwrite')
    else:
        with args.output.open('xb') as f:f.write(rom)
    print(json.dumps(dict(image_sha256=IMAGE_SHA,updater_path='/usr/sbin/chromeos-firmwareupdate',
        updater_sha256=UPDATER_SHA,member=member,rom_sha256=ROM_SHA,size=len(rom),
        versions=manifest['eve']['host']['versions'],output=str(args.output)),indent=2))
if __name__=='__main__':main()

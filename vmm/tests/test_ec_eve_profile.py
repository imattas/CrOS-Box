"""Native Windows binding of the EC model to the pinned original Eve image."""
from pathlib import Path
import subprocess,sys,tempfile,unittest,zipfile
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'vmm/tools'))
from inspect_eve_ec import inspect,MEMBER
class Profile(unittest.TestCase):
 def test_exact_image_binding(self):
  package=ROOT/'downloads/eve-firmwareupdate';inspect(package)
  with tempfile.TemporaryDirectory() as d:
   image=Path(d)/'ec.bin'
   with zipfile.ZipFile(package) as z:image.write_bytes(z.read(MEMBER))
   exe=Path(d)/'profile.exe'
   subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'vmm/include'),str(ROOT/'vmm/tests/test_ec_eve_profile.c'),str(ROOT/'vmm/src/ec_eve_profile.c'),'-lbcrypt','-o',str(exe)],check=True,timeout=30)
   subprocess.run([str(exe),str(image)],check=True,timeout=10)
if __name__=='__main__':unittest.main()

"""Cross-check host mapping against Google's pinned original atkbd table."""
import hashlib,re,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
class Keymap(unittest.TestCase):
    def test_original_table(self):
        raw=(ROOT/'downloads/eve-atkbd.c').read_bytes()
        self.assertEqual(hashlib.sha256(raw).hexdigest(),'86768eef4fe7250f0a9ec34f469e039678787b1da1eb1b12c30f4b23e3f50e19')
        table=raw.decode().split('atkbd_set2_keycode[ATKBD_KEYMAP_SIZE] = {',1)[1].split('#else',1)[1].split('#endif',1)[0]
        original=list(map(int,re.findall(r'\d+',table)))
        host=re.search(r'set2\[128\]=\{(.*?)\};',(ROOT/'runtime/windows.c').read_text(),re.S)
        pairs={int(a):int(b,16) for a,b in re.findall(r'\[(\d+)\]=0x([0-9a-f]+)',host[1])}
        self.assertEqual(len(pairs),86)
        for key,code in pairs.items():self.assertEqual(original[(code&127)|((code&128)<<1)],key)
        extended={28:96,29:97,53:98,56:100,71:102,72:103,73:104,75:105,77:106,79:107,80:108,81:109,82:110,83:111}
        for key,value in extended.items():self.assertEqual(original[pairs[key]|128],value)
if __name__=='__main__':unittest.main()

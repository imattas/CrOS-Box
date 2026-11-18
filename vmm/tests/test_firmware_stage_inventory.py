import importlib.util
from pathlib import Path
import struct
import unittest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('inventory', ROOT/'vmm/tools/inventory_firmware_stages.py')
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)


class Inventory(unittest.TestCase):
    def test_original_stages(self):
        data = (ROOT/'images/gumboz-stock-ap.bin').read_bytes()
        report = m.inventory(data)
        self.assertEqual(report['fmap']['offset'], 0x804000)
        self.assertEqual(report['fmap']['base'], 0xff000000)
        groups = report['regions']
        for stages in groups.values():
            rom = next(s for s in stages if s['name'] == 'fallback/romstage')
            self.assertEqual((rom['entry'], rom['load'], rom['compression']), (0x2040000,0x2040000,0))
            self.assertEqual((rom['stored_bytes'],rom['memory_bytes']), (51848,330416))
        self.assertEqual(len({s['stored_sha256'] for stages in groups.values() for s in stages if s['name']=='fallback/romstage'}),1)
        for stages in groups.values():
            for stage in stages:
                expected = {'fallback/romstage':'e32e8ba855a0aa6d4c71a1ce5d251833d4271cf4b67593912d01b3d6fe636bc1',
                            'fallback/ramstage':'5b99d56522f1df55ef6c6ed7fa6d9e8c30cefb59c54bf14fb983ca2705cc7b8f'}
                self.assertEqual(stage['stored_sha256'],expected[stage['name']])
        self.assertEqual((ROOT/'images/gumboz-stock-ap.bin').read_bytes(), data)
        with self.assertRaises(ValueError): m.inventory(data[:-1])

    def test_fmap_bounds(self):
        data = bytearray(256)
        struct.pack_into('<8sBBQI32sH',data,0,b'__FMAP__',1,1,0,256,b'FLASH',1)
        struct.pack_into('<II32sH',data,56,240,16,b'AREA',0)
        self.assertEqual(m.find_fmap(data)['areas']['AREA']['size'],16)
        duplicate=bytearray(data)
        duplicate[128:226]=data[:98]
        with self.assertRaises(ValueError): m.find_fmap(duplicate)
        struct.pack_into('<I',data,60,17)
        with self.assertRaises(ValueError): m.find_fmap(data)
        with self.assertRaises(ValueError): m.fmap_at(data[:55],0)

    def test_cbfs_bounds(self):
        data=bytearray(128)
        struct.pack_into('>8s4I',data,0,b'LARCHIVE',32,0x10,0,64)
        data[24:26]=b'x\0'
        struct.pack_into('<IQQII',data,64,0,0x1000,0x1000,4,8)
        self.assertEqual(m.cbfs_stages(data,0,128)[0]['stored_bytes'],4)
        for offset,value in ((8,1000),(20,24),(16,23),(88,2)):
            changed=bytearray(data)
            struct.pack_into('<I' if offset==88 else '>I',changed,offset,value)
            with self.assertRaises(ValueError): m.cbfs_stages(changed,0,128)
        with self.assertRaises(ValueError): m.cbfs_stages(data,1,127)


if __name__ == '__main__': unittest.main()

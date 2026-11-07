"""Synthetic files only; these tests do not build or boot a Dreamcast image."""
from pathlib import Path
import struct
import tempfile
import unittest
from tools.net import chupathingy_testkit as kit


def elf(symbols=kit.SYMBOLS, machine=42, undefined=False):
    strings=b'\0'+b''.join(s.encode()+b'\0' for s in symbols)
    sym=b'\0'*16
    at=1
    for s in symbols:
        sym+=struct.pack('<IIIBBH',at,0x8c010000,4,0x12,0,0 if undefined else 1)
        at+=len(s)+1
    offset=52+3*40
    header=b'\x7fELF\x01\x01\x01'+b'\0'*9+struct.pack('<HHIIIIIHHHHHH',2,machine,1,0x8c010000,0,52,0,52,0,0,40,3,0)
    sections=b'\0'*40
    sections+=struct.pack('<IIIIIIIIII',0,3,0,0,offset,len(strings),0,0,1,0)
    sections+=struct.pack('<IIIIIIIIII',0,2,0,0,offset+len(strings),len(sym),1,0,4,16)
    return header+sections+strings+sym


class TestKit(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root=Path(self.tmp.name)
        (self.root/kit.RECEIPT).parent.mkdir(parents=True)
        (self.root/kit.RECEIPT).write_text('{}')
        self.source=self.root/'stage'; self.source.mkdir()
        folder=self.source/kit.MAP; folder.mkdir()
        for name in ('map.bin','mpgame.bin','tagindex.bin','weapons.bin'):
            (folder/name).write_bytes(b'synthetic')
        self.map=self.root/'bloodgulch.map'; self.map.write_bytes(b'synthetic source')
        self.weapon=self.root/'weapons.json'; self.weapon.write_text('{}')
        self.out=self.root/'poc-stage'
        self.image=self.root/'halo-dce-v0.55-b99-mp0.45-PARITYTEST.cdi'

    def prepare(self):
        def exporter(stage, map_name, source, weapons):
            for name in kit.NATIVE_FILES: (stage/map_name/name).write_bytes(b'fresh')
            return {'fixture_only':True}
        return kit.prepare(self.source,self.out,self.map,self.weapon,self.image,
                           root=self.root,exporter=exporter)

    def test_several_maps_each_get_their_own_inputs(self):
        other=self.source/'hangemhigh'; other.mkdir()
        for name in ('map.bin','mpgame.bin','tagindex.bin','weapons.bin'):
            (other/name).write_bytes(b'synthetic')
        (self.source/kit.MAP/'opence_source.bin').write_bytes(b'stale')
        maps=self.root/'maps'; maps.mkdir()
        (maps/'bloodgulch.map').write_bytes(b'a'); (maps/'hangemhigh.map').write_bytes(b'b')
        bake=self.root/'bake'
        for name in ('bloodgulch','hangemhigh'):
            (bake/name).mkdir(parents=True); (bake/name/'weapons.json').write_text('{}')
        seen={}
        def exporter(stage,name,source,weapons):
            seen[name]=(source.name,weapons.parent.name)
            for file in kit.NATIVE_FILES: (stage/name/file).write_bytes(b'fresh')
            return {'fixture_only':True}
        r=kit.prepare(self.source,self.out,None,None,self.image,root=self.root,exporter=exporter,
                      maps=('bloodgulch','hangemhigh'),source_maps=maps,bakes=[bake])
        self.assertEqual(seen,{'bloodgulch':('bloodgulch.map','bloodgulch'),'hangemhigh':('hangemhigh.map','hangemhigh')})
        self.assertEqual(r['maps'],['bloodgulch','hangemhigh'])
        self.assertEqual((self.out/kit.MAP/'opence_source.bin').read_bytes(),b'fresh')
        self.assertFalse(r['gameplay_accepted'])

    def test_new_stage_and_explicit_flags(self):
        r=self.prepare()
        self.assertFalse(r['gameplay_accepted'])
        self.assertFalse(r['target_qualified'])
        self.assertTrue((self.out/'CROSSPLAY_TEST.json').is_file())
        self.assertIn('MP_CHUPATHINGY=1',r['commands'][0])
        self.assertFalse((self.out/'bloodgulch.map').exists())

    def test_rebuilds_sidecars_without_touching_source(self):
        for name in kit.NATIVE_FILES: (self.source/kit.MAP/name).write_bytes(b'old')
        self.prepare()
        for name in kit.NATIVE_FILES:
            self.assertEqual((self.source/kit.MAP/name).read_bytes(),b'old')
            self.assertEqual((self.out/kit.MAP/name).read_bytes(),b'fresh')

    def test_refuses_existing_output(self):
        self.out.mkdir()
        with self.assertRaises(ValueError): self.prepare()

    def test_refuses_existing_image(self):
        self.image.write_bytes(b'keep')
        with self.assertRaises(ValueError): self.prepare()
        self.assertEqual(self.image.read_bytes(),b'keep')
        self.assertFalse(self.out.exists())

    def test_refuses_release_image_name(self):
        self.image=self.root/'release.cdi'
        with self.assertRaises(ValueError): self.prepare()

    def test_requires_integration_receipt(self):
        with self.assertRaises(ValueError):
            kit.prepare(self.source,self.out,self.map,self.weapon,self.image,root=self.root/'none')

    def test_refuses_original_maps_in_stage(self):
        (self.source/'private.map').write_bytes(b'no')
        with self.assertRaises(ValueError): self.prepare()

    def test_refuses_nested_output(self):
        self.out=self.source/'nested'
        with self.assertRaises(ValueError): self.prepare()

    def test_refuses_stage_symlink(self):
        try: (self.source/'linked').symlink_to(self.map)
        except OSError: self.skipTest('symlinks unavailable')
        with self.assertRaises(ValueError): self.prepare()

    def test_refuses_missing_payload(self):
        source=self.root/'empty'; source.mkdir()
        self.source=source
        with self.assertRaises(OSError): self.prepare()

    def test_valid_sh_elf(self):
        path=self.root/'native.elf'; path.write_bytes(elf())
        r=kit.inspect_elf(path)
        self.assertTrue(r['static_artifact_checked'])
        self.assertFalse(r['hardware_qualified'])

    def test_refuses_wrong_architecture(self):
        path=self.root/'native.elf'; path.write_bytes(elf(machine=3))
        with self.assertRaises(ValueError): kit.inspect_elf(path)

    def test_refuses_missing_symbol(self):
        path=self.root/'native.elf'; path.write_bytes(elf(kit.SYMBOLS[:-1]))
        with self.assertRaises(ValueError): kit.inspect_elf(path)

    def test_refuses_undefined_symbols(self):
        path=self.root/'native.elf'; path.write_bytes(elf(undefined=True))
        with self.assertRaises(ValueError): kit.inspect_elf(path)

    def test_refuses_truncated_elf(self):
        path=self.root/'native.elf'; path.write_bytes(elf()[:-20])
        with self.assertRaises(ValueError): kit.inspect_elf(path)

if __name__=='__main__': unittest.main()

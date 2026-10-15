"""Campaign compiler + actual C runtime checks; no Dreamcast SDK required."""
import importlib.util
import json
import math
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools/assets'))
import convert_campaign as cc


class SpawnOverrideTests(unittest.TestCase):
    def test_overrides_from_profile(self):
        profile={"spawns":[{"id":3,"model_tag":402,"disabled":True},{"id":5,"disabled":True},{"id":7,"model_tag":208},
                           {"id":"x","model_tag":1},"junk"]}
        self.assertEqual(cc.spawn_model_overrides(profile),{3:402,7:208})
        self.assertEqual(cc.disabled_spawn_ids(profile),{3,5})
        self.assertEqual((cc.spawn_model_overrides(None),cc.disabled_spawn_ids(None)),({},set()))


class ConversionTests(unittest.TestCase):
    def test_scripted_sound_uses_source_tag_timer(self):
        manifest={"map":"a10", "entries":[{"tag":2878}],
                  "source_sound_duration_ms":{"2878":4715}}
        self.assertEqual(cc.scripted_sound_durations(manifest,"a10")[2878],141)
        manifest["source_sound_duration_ms"]["2878"]=-1
        with self.assertRaisesRegex(ValueError,"duration"):
            cc.scripted_sound_durations(manifest,"a10")

    def test_oriented_volume_inverse(self):
        r=math.sqrt(.5)
        volume={"type":"rotational","name":"rotated","rotation vector forward":[r,r,0],
                "rotation vector up":[0,0,1],"starting corner":[10,20,30],"ending corner offset":[2,4,6]}
        record=struct.unpack('<32s15f',cc.volume_record(volume))
        origin,basis=record[1:4],record[4:13]
        point=[10-r,20+3*r,33]
        local=[sum(basis[i*3+j]*(point[j]-origin[j]) for j in range(3)) for i in range(3)]
        for actual,expected in zip(local,[1,2,3]): self.assertAlmostEqual(actual,expected,places=5)
        volume['rotation vector up']=[r,r,0]
        with self.assertRaisesRegex(ValueError,'degenerate'): cc.volume_record(volume)

    def test_unknown_required_predicate_rejected(self):
        inventory={'globals':[],'trigger volumes':[]}
        scripts={'nodes':[{'datum':1,'flags':0,'child':2,'index_union':0},
                          {'datum':2,'flags':1,'text':'unimplemented_critical_gate','next':cc.NONE}],
                 'expressions':[]}
        compiler=cc.Compiler(inventory,scripts)
        with self.assertRaisesRegex(ValueError,'unsupported REQUIRED predicate'):
            compiler.expression(1)

    def test_ai_scope_encoding_preserved(self):
        inventory={'globals':[],'trigger volumes':[]}
        raw=0x80040023
        scripts={'nodes':[{'datum':1,'flags':0,'child':2,'index_union':0},
                          {'datum':2,'flags':1,'text':'ai_living_count','next':3},
                          {'datum':3,'flags':1,'type_id':17,'data':raw,'next':cc.NONE}], 'expressions':[]}
        compiler=cc.Compiler(inventory,scripts)
        compiler.expression(1)
        self.assertEqual(compiler.pred,[[cc.PRED['living'],raw,0.]])

    def test_sound_binding_checks_tag_class(self):
        inventory={'globals':[],'trigger volumes':[]}
        scripts={'nodes':[{'datum':1,'flags':1,'data':0xed250bb1}], 'expressions':[]}
        compiler=cc.Compiler(inventory,scripts,tag_classes={0xbb1:'mode'})
        with self.assertRaisesRegex(ValueError,'expected tag class'): compiler.sound_tag(1)
        compiler.tag_classes[0xbb1]='snd!'
        self.assertEqual(compiler.sound_tag(1),0xbb1)

    def test_conversation_waits_for_each_sound_then_line_delay(self):
        # OpenCE ai_conversation_line_perform counts delay only after speech ends.
        inventory={'globals':[],'trigger volumes':[], 'ai conversations':[
            {'lines':[{'variant 1':{'tag_index':10},'line delay time':0.5},
                      {'variant 1':{'tag_index':11},'line delay time':0.0}]}]}
        scripts={'nodes':[{'datum':1,'flags':0,'child':2,'index_union':0},
                          {'datum':2,'flags':1,'text':'ai_conversation','next':3},
                          {'datum':3,'flags':1,'data':0,'next':cc.NONE}], 'expressions':[]}
        compiler=cc.Compiler(inventory,scripts,{10:90,11:45})
        compiler.statement(1)
        self.assertEqual([row[0] for row in compiler.code],
                         [cc.OPS[n] for n in ('event','wait','delay','event','wait')])
        self.assertEqual([row[2] for row in compiler.code if row[0]==cc.OPS['event']],[10,11])
        self.assertEqual(compiler.pred,[[cc.PRED['sound_time'],10,90.0],
                                        [cc.PRED['not'],0,0.0],
                                        [cc.PRED['const'],0,15.0],
                                        [cc.PRED['sound_time'],11,45.0],
                                        [cc.PRED['not'],0,0.0]])
        with self.assertRaisesRegex(ValueError,'missing source duration'):
            cc.Compiler(inventory,scripts,{10:90}).statement(1)
        scripts['nodes'][1]['text']='ai_conversation_status'
        status=cc.Compiler(inventory,scripts)
        status.expression(1)
        self.assertEqual(status.pred,[[cc.PRED['const'],0,6.0]])

    def test_containment_repeated_door_command_returns_false(self):
        # OpenCE device_group_change returns false when the prior command
        # already set this group's desired value to zero.
        source_node=4243986819
        inventory={'globals':[],'trigger volumes':[]}
        scripts={'nodes':[{'datum':source_node,'flags':0,'child':2,'index_union':0},
                          {'datum':2,'flags':1,'text':'device_set_position','next':3},
                          {'datum':3,'flags':1,'data':0xffff001f,'next':4},
                          {'datum':4,'flags':1,'type_id':6,'data':0,'next':cc.NONE}],
                 'expressions':[]}
        compiler=cc.Compiler(inventory,scripts)
        compiler.owner='mission_containment_1'
        with self.assertRaisesRegex(ValueError,'unsupported REQUIRED'):
            compiler.expression(source_node)
        compiler.event('door',31,0,0.0)
        compiler.expression(source_node)
        self.assertEqual(compiler.pred,[[cc.PRED['const'],0,0.0]])
        compiler.nodes[source_node]['datum']=source_node+1
        compiler.nodes[source_node+1]=compiler.nodes.pop(source_node)
        with self.assertRaisesRegex(ValueError,'unsupported REQUIRED'):
            compiler.expression(source_node+1)

    def test_real_package_source_final_gates(self):
        directory=ROOT/'assets_build/a10'
        if not (directory/'campaign/scripts.json').exists(): self.skipTest('local scenario not extracted')
        target,counts,approx=cc.package(directory)
        first=target.read_bytes()
        cc.package(directory)
        self.assertEqual(first,target.read_bytes())
        header=struct.unpack_from('<4s15I',first)
        self.assertEqual((header[0],header[2],header[3]),(b'DCAM',len(first),cc.fnv1a(first[64:])))
        self.assertEqual(counts[0:2],[126,12])
        audit=json.loads((directory/'campaign/runtime_audit.json').read_text())
        names={t['name'] for t in audit['threads']}
        self.assertTrue({'mission_final','mission_shoot','mission_bsp','music_a10_07'}<=names)
        self.assertGreater(approx,0)


class HostRuntimeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler=shutil.which(os.environ.get('CC','gcc'))
        if not compiler and os.name=='nt':
            candidate=Path('C:/msys64/mingw64/bin/gcc.exe')
            if candidate.exists(): compiler=str(candidate)
        if not compiler: raise unittest.SkipTest('host C compiler missing')
        cls.temp=tempfile.TemporaryDirectory()
        cls.binary=Path(cls.temp.name)/('campaign.exe' if os.name=='nt' else 'campaign')
        cls.env=os.environ.copy()
        cls.env['PATH']=str(Path(compiler).parent)+os.pathsep+cls.env.get('PATH','')
        subprocess.run([compiler,'-std=c99','-O2','-ffast-math','-Wall','-Wextra','-Werror','-Isrc',
                        '-Ithird_party/sh4zam/include',
                        'tests/campaign_test.c','src/campaign.c','-o',str(cls.binary)],cwd=ROOT,env=cls.env,check=True)

    @classmethod
    def tearDownClass(cls): cls.temp.cleanup()

    def run_host(self,*args):
        subprocess.run([str(self.binary),*map(str,args)],cwd=ROOT,env=self.env,check=True)

    def test_runtime_state_machine(self): self.run_host()

    def test_real_package_and_corruption(self):
        path=ROOT/'assets_build/a10/campaign/a10.dccp'
        if not path.exists(): self.skipTest('local runtime package absent')
        self.run_host(path)
        data=bytearray(path.read_bytes())
        damaged=Path(self.temp.name)/'damaged.dccp'
        damaged.write_bytes(data[:-1]); self.run_host(damaged,'reject')
        data[90]^=128
        damaged.write_bytes(data); self.run_host(damaged,'reject')
        # Restore checksum, keeping geometry NaN, so structural validation must catch it.
        data[64+32:64+36]=struct.pack('<I',0x7fc00000)
        struct.pack_into('<I',data,12,cc.fnv1a(data[64:]))
        damaged.write_bytes(data); self.run_host(damaged,'reject')


if __name__=='__main__': unittest.main()

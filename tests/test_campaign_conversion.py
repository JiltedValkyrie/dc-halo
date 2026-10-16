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


class DeviceRowTests(unittest.TestCase):
    """DCAM v4: machine rows, group table, device events (OpenCE devices.c device_add_scenario_information)."""

    class FakePack:
        class Tag:
            path = "levels\\a10\\devices\\doors\\door small\\door small"
        tags = {7: Tag()}

        def __init__(self, tag):
            self.tag = tag

        def node(self, index):
            return self.tag

        def dep(self, node, key):
            return node[key]

    TAG = {"model": 55, "machine type": "door", "device flags": 2, "animation graph": 99, "bounding radius": 0.9,
           "bounding offset": (0.0, 0.0, 0.55), "automatic activation radius": 0.0, "delay time ticks": 0.0,
           "inverse power transition time": 0.0166, "inverse power acceleration time": 0.0166,
           "inverse position transition time": 0.0417, "inverse position acceleration time": 0.1667,
           "inverse depowered position transition time": 0.0, "inverse depowered position acceleration time": 0.0,
           "door open time ticks": 45}

    def row(self, placement, groups, tag=None):
        inv = {"device groups": groups}
        stats = cc.new_stats()
        raw = cc.machine_row(self.FakePack(tag or self.TAG), inv, None, placement, 7, 12, 3, True, stats)
        return struct.unpack(cc.DOOR_ROW, raw), stats

    def placement(self, **kw):
        base = {"position": [1.0, 2.0, 3.0], "rotation": [0.5, 0, 0], "power group": -1, "position group": -1,
                "device flags": 0, "machine flags": 0}
        base.update(kw)
        return base

    def test_row_width_and_fields(self):
        self.assertEqual(struct.calcsize(cc.DOOR_ROW), 128)
        self.assertEqual(struct.calcsize(cc.GROUP_ROW), 40)
        row, stats = self.row(self.placement(), [])
        self.assertEqual(len(row), 32)
        self.assertEqual(row[:4], (12, 55, 3, 1 | 2))
        self.assertEqual(row[12:18], (0, 0, 0, 2, cc.NONE, cc.NONE))   # type door, flags, tag device flags, ungrouped
        self.assertAlmostEqual(row[20], 0.0417, places=4)              # v_pos
        self.assertEqual(row[25], 45)                                  # door_open_ticks
        self.assertAlmostEqual(row[28], 0.55, places=5)                # bound offset z
        self.assertAlmostEqual(row[29], 0.9, places=5)                 # bound radius
        self.assertEqual(row[31], 99)
        self.assertEqual(stats["types"], {"door": 1})

    def test_group_wins_over_flags(self):
        groups = [{"name": "ship_power", "initial value": 1.0, "flags": 0}, {"name": "gate", "initial value": 0.0, "flags": 1}]
        # initially open + initially off flags, but both devices belong to groups: the group values decide (OpenCE)
        row, _ = self.row(self.placement(**{"power group": 0, "position group": 1, "device flags": 3}), groups)
        self.assertEqual((row[10], row[11], row[16], row[17]), (0.0, 1.0, 0, 1))
        # ungrouped: the flags decide
        row, _ = self.row(self.placement(**{"device flags": 3}), groups)
        self.assertEqual((row[10], row[11]), (1.0, 0.0))
        row, _ = self.row(self.placement(), groups)
        self.assertEqual((row[10], row[11]), (0.0, 1.0))
        # only the grouped half is overridden
        row, _ = self.row(self.placement(**{"position group": 0, "device flags": 2}), groups)
        self.assertEqual((row[10], row[11]), (1.0, 0.0))

    def test_group_table_and_bad_tags(self):
        rows = cc.group_rows({"device groups": [{"name": "a", "initial value": 0.5, "flags": 1}]})
        self.assertEqual(struct.unpack(cc.GROUP_ROW, rows[0]), (b"a" + bytes(31), 0.5, 1))
        with self.assertRaisesRegex(ValueError, "device groups"):
            cc.group_rows({"device groups": [{"name": "g", "initial value": 0.0, "flags": 0}] * (cc.MAX_GROUPS + 1)})
        with self.assertRaisesRegex(ValueError, "machine type"):
            self.row(self.placement(), [], dict(self.TAG, **{"machine type": "bogus"}))
        with self.assertRaisesRegex(ValueError, "bounding radius"):
            self.row(self.placement(), [], dict(self.TAG, **{"bounding radius": 0.0}))

    def test_device_events_compile(self):
        names = {"device_set_position": 0, "device_set_power": 1, "device_operates_automatically_set": 2,
                 "device_set_position_immediate": 3, "device_group_set": 4, "device_group_set_immediate": 5}
        self.assertEqual(cc.DEVICE_AUX, names)
        for name, aux in names.items():
            scripts = {"nodes": [{"datum": 1, "flags": 0, "child": 2, "index_union": 0},
                                 {"datum": 2, "flags": 1, "text": name, "next": 3},
                                 {"datum": 3, "flags": 1, "data": 0xffff0007, "next": 4},
                                 {"datum": 4, "flags": 1, "type_id": 6, "data": 0, "next": cc.NONE}], "expressions": []}
            compiler = cc.Compiler({"globals": [], "trigger volumes": []}, scripts)
            compiler.statement(1)
            self.assertEqual(compiler.code[0][:4], [cc.OPS["event"], cc.EVENT["door"], 7, aux], name)

    def test_read_package_v3_door_rows(self):
        # a v3 package (48 byte door rows, no group table) still parses
        name = lambda t: t.encode().ljust(32, b"\0")  # noqa: E731
        door = struct.pack("<4I8f", 1, 2, cc.NONE, 3, 0, 0, 0, 0, .6, 1.8, 0, 1)
        parts = [[], [], [], [], [door], [struct.pack("<3I32s", 0, 1, 0, name("t"))], [struct.pack("<4If", cc.OPS["end"], 0, 0, 0, 0)],
                 [], [struct.pack("<f", 0)] * 128]
        body = b"".join(r for p in parts for r in p)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "old.dccp"
            path.write_bytes(struct.pack(cc.HEADER, b"DCAM", 3, 64 + len(body), cc.fnv1a(body), *[len(p) for p in parts], 0, 0, 0) + body)
            pkg = cc.read_package(path)
        self.assertEqual((pkg["version"], len(pkg["doors"][0]), pkg["groups"]), (3, 12, []))

    def test_real_a10_machine_rows(self):
        path = ROOT / "assets_build/a10/campaign/a10.dccp"
        if not (ROOT / "assets_build/a10/campaign/scripts.json").exists(): self.skipTest("local scenario not extracted")
        cc.package(ROOT / "assets_build/a10")
        pkg = cc.read_package(path)
        self.assertEqual(pkg["version"], 4)
        self.assertEqual(len(pkg["groups"]), 9)
        rows = pkg["doors"]
        self.assertEqual(len(rows), 245)
        self.assertEqual(sum(1 for r in rows if r[3] & 1), 196)
        blast = [r for r in rows if abs(r[20] - 0.00238) < 1e-4]
        self.assertTrue(blast and all(r[12] == 1 for r in blast))          # door blast: platform, V_pos 0.00238
        small = [r for r in rows if r[12] == 0 and abs(r[20] - 0.0417) < 1e-3]
        self.assertTrue(small and all(r[25] in (18, 45) for r in small))   # door small / jeff tube: type door
        ship_power = [i for i, g in enumerate(pkg["groups"]) if g[0].rstrip(b"\0") == b"ship_power"]
        self.assertEqual(len(ship_power), 1)
        on_ship = [r for r in rows if r[16] == ship_power[0]]
        self.assertGreaterEqual(len(on_ship), 40)
        self.assertTrue(all(r[11] == 1.0 for r in on_ship))                # group initial 1.0 wins over the initially-off flag
        self.assertTrue(len({r[0] for r in rows}) == len(rows) and max(r[0] for r in rows) < cc.MAX_OBJECTS)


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

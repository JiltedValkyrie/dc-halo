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


def hs_nodes(*statements):
    """Script nodes for nested calls: ['name', arg, ...]; numbers are reals, bools booleans, ('tag', n) a tag datum, ('ref', k, n) a typed datum.
    Returns (nodes, [datum of each statement])."""
    nodes,counter=[],[1000]
    def new():
        counter[0]+=1
        return counter[0]
    def build(x):
        d=new()
        if isinstance(x,bool): nodes.append({'datum':d,'flags':9,'next':cc.NONE,'type_id':5,'data':int(x),'index_union':5})
        elif isinstance(x,(int,float)): nodes.append({'datum':d,'flags':9,'next':cc.NONE,'type_id':6,'data':struct.unpack('<I',struct.pack('<f',x))[0],'index_union':6})
        elif isinstance(x,tuple): nodes.append({'datum':d,'flags':9,'next':cc.NONE,'type_id':x[1] if x[0]=='ref' else 0,'data':x[-1],'index_union':0})
        else:
            child=new()
            args=[build(a) for a in x[1:]]
            nodes.append({'datum':d,'flags':0,'child':child,'index_union':0,'next':cc.NONE})
            nodes.append({'datum':child,'flags':1,'text':x[0],'next':args[0] if args else cc.NONE})
            by={n['datum']:n for n in nodes}
            for a,b in zip(args,args[1:]): by[a]['next']=b
        return d
    return nodes,[build(x) for x in statements]


class TutorialOpTests(unittest.TestCase):
    def compile(self,*statements,**options):
        nodes,data=hs_nodes(*statements)
        compiler=cc.Compiler({'globals':[],'trigger volumes':[],'cutscene camera points':[{}]*4,'scripts':[]},{'nodes':nodes,'expressions':[]},**options)
        compiler.owner='t'
        for d in data: compiler.statement(d)
        return compiler

    def events(self,compiler,kind):
        return [tuple(c[2:]) for c in compiler.code if c[0]==cc.OPS['event'] and c[1]==cc.EVENT[kind]]

    def test_player_controls_and_hud(self):
        c=self.compile(['player_enable_input',False],['hud_show_health',True],['hud_blink_shield',True],['hud_show_crosshair',False],
                       ['unit_set_maximum_vitality',['player0'],100.0,75.0],['unit_set_current_vitality',['player0'],12.5,0.0],
                       ['player0_look_invert_pitch',True])
        self.assertEqual(self.events(c,'player'),[(0,0,0.0),(1,1,1.0),(2,2,1.0),(0,1,0.0),(75,3,100.0),(0,4,12.5),(1,5,0.0)])

    def test_vitality_of_another_unit_rejected(self):
        with self.assertRaisesRegex(ValueError,'non-player'): self.compile(['unit_set_maximum_vitality',['ai_actors',('ref',17,5)],1.0,0.0])

    def test_camera_and_cinematic_ops(self):
        c=self.compile(['cinematic_start'],['camera_control',True],['camera_set',('ref',13,1),0],['camera_set',('ref',13,0),250],['cinematic_stop'],['camera_control',False])
        self.assertEqual(self.events(c,'camera'),[(1,0,0.0),(1,1,0.0),(1,2,0.0),(0,2,250.0),(0,0,0.0),(0,1,0.0)])
        with self.assertRaisesRegex(ValueError,'camera point'): self.compile(['camera_set',('ref',13,9),0])

    def test_damage_effect_is_flash_vibration_and_sound(self):
        info=dict(sound=2975,damage=0.0,flash_type='lighten',fade='linear',intensity=1.0,color=[0.0,0.9,0.8,0.28],duration=2.0,
                  low=(0.0,0.0,'linear'),high=(0.5,0.5,'linear'))
        c=self.compile(['damage_new',('ref',26,77),('ref',12,3)],damage_info=lambda tag: info)
        self.assertEqual(self.events(c,'screen'),[(60|255<<16,cc.SCREEN_FLASH,float(230<<16|204<<8|71))])
        self.assertEqual(self.events(c,'player'),[(15|1<<16,cc.PLAYER_AUX['rumble'],0.5)])
        self.assertEqual(self.events(c,'dialogue'),[(2975,1,1.0)])
        info['damage']=5.0
        with self.assertRaisesRegex(ValueError,'damaging'): self.compile(['damage_new',('ref',26,77),('ref',12,3)],damage_info=lambda tag: info)

    def test_screen_flash_carries_the_fade_function(self):   # #349: player_effects.c:792-794 evaluates the jpt fade_function; its index rides in bits 24-31 (hud_game.c)
        self.assertEqual(cc.FADE_FUNCTIONS,("linear","early","very early","late","very late","cosine"))
        for k,fade in enumerate(cc.FADE_FUNCTIONS):
            info=dict(sound=-1,damage=0.0,flash_type='lighten',fade=fade,intensity=1.0,color=[0.0,1.0,1.0,1.0],duration=3.0,low=(0.0,0.0,'linear'),high=(0.0,0.0,'linear'))
            c=self.compile(['damage_new',('ref',26,77),('ref',12,3)],damage_info=lambda tag: info)
            self.assertEqual(self.events(c,'screen'),[(90|255<<16|k<<24,cc.SCREEN_FLASH,float(0xffffff))])   # linear: 0, the bytes of every package before #349
        info['low']=(0.5,0.5,'late')   # the motors' fades are still not evaluated: refused as before
        with self.assertRaisesRegex(ValueError,'another flash or fade'): self.compile(['damage_new',('ref',26,77),('ref',12,3)],damage_info=lambda tag: info)

    def test_sound_impulse_stop_and_sfx_loops(self):
        c=self.compile(['sound_impulse_stop',('ref',24,2975)],['sound_looping_start',('ref',27,2765),('ref',0,0),1.0],['sound_looping_stop',('ref',27,2765)],sfx_loops={2765})
        self.assertEqual(self.events(c,'dialogue'),[(2975,3,0.0)])
        self.assertEqual(self.events(c,'music'),[])
        self.assertEqual(len(c.audit),2)

    def test_staging_ops_without_a_counterpart_are_noted(self):
        c=self.compile(['unit_enter_vehicle',['player0'],('ref',39,1),('ref',9,1)],['cinematic_screen_effect_set_convolution',1,2,0.0,10.0,1.0],['game_skip_ticks',7])   # #364: start / stop / set_filter / tint are CAMP_SCREEN_FX now
        self.assertEqual(len(c.audit),3)
        self.assertEqual(c.code,[])

    def test_ai_grenades_is_a_player_event(self):   # ai.c:1905 grenades_enabled: CAMP_PLAYER_GRENADES (aux 11), arg 1 on / 0 off
        c=self.compile(['ai_grenades',False])
        self.assertEqual(self.events(c,'player'),[(0,11,0.0)])
        self.assertEqual(len(c.audit),0)

    def test_look_predicates(self):
        nodes,data=hs_nodes(['player0_look_pitch_is_inverted'],['player_action_test_accept'])
        compiler=cc.Compiler({'globals':[],'trigger volumes':[]},{'nodes':nodes,'expressions':[]})
        compiler.owner='t'
        compiler.expression(data[0]); compiler.expression(data[1])
        self.assertEqual([(t[0],t[1]) for t in compiler.pred],[(cc.PRED['look_inverted'],0),(cc.PRED['action'],512)])

    def test_camera_table_rows(self):
        inv={'cutscene camera points':[{'name':'a','position':[1.0,2.0,3.0],'orientation':[-2.0,-0.1,0.2],'field of view':1.2217304706573486},
                                       {'name':'b','position':[0.0,0.0,0.0],'orientation':[0.0,0.0,0.0],'field of view':0.0}]}
        blob=cc.camera_table(inv)
        self.assertEqual((blob[:4],struct.unpack_from('<I',blob,4)[0]),(b'DCCM',2))
        row=struct.unpack_from(cc.CAMERA_ROW,blob,8+struct.calcsize(cc.CAMERA_ROW))
        self.assertEqual(row[0].rstrip(b'\x00'),b'b')
        self.assertAlmostEqual(row[7],1.22173047,places=6)   # camera_scripting.c:309: no field of view means 70 degrees



class SpawnOverrideTests(unittest.TestCase):
    def test_overrides_from_profile(self):
        profile={"spawns":[{"id":3,"model_tag":402,"disabled":True},{"id":5,"disabled":True},{"id":7,"model_tag":208},
                           {"id":"x","model_tag":1},"junk"]}
        self.assertEqual(cc.spawn_model_overrides(profile),{3:402,7:208})
        self.assertEqual(cc.disabled_spawn_ids(profile),{3,5})
        self.assertEqual((cc.spawn_model_overrides(None),cc.disabled_spawn_ids(None)),({},set()))

    def test_lod_overrides_pack_into_flags_bits_1_2(self):
        profile={"spawns":[{"id":3,"lod":"high","disabled":True},{"id":5,"lod":"low"},{"id":6,"lod":"auto"},
                           {"id":7,"lod":"bogus"},{"id":"x","lod":"low"},"junk"]}
        self.assertEqual(cc.spawn_lod_overrides(profile),{3:1,5:2})
        self.assertEqual(cc.spawn_lod_overrides(None),{})
        self.assertEqual(cc.SPAWN_LOD_SHIFT,1)
        flags=lambda sid:(cc.SPAWN_FLAG_DISABLED if sid in cc.disabled_spawn_ids(profile) else 0)|cc.spawn_lod_overrides(profile).get(sid,0)<<cc.SPAWN_LOD_SHIFT
        self.assertEqual((flags(3),flags(5),flags(6)),(0b011,0b100,0))
        src=(ROOT/'src/campaign.h').read_text()
        self.assertIn('#define CAMPAIGN_SPAWN_LOD_SHIFT 1u',src)


class ConversionTests(unittest.TestCase):
    def test_scripted_sound_uses_source_tag_timer(self):
        manifest={"map":"a10", "entries":[{"tag":2878}],
                  "source_sound_duration_ms":{"2878":4715}}
        self.assertEqual(cc.scripted_sound_durations(manifest,"a10")[2878],141)
        manifest["source_sound_duration_ms"]["2878"]=-1
        with self.assertRaisesRegex(ValueError,"duration"):
            cc.scripted_sound_durations(manifest,"a10")

    def test_custom_fanfare_sound_takes_its_own_length(self):
        # P2b blocker 2026-11-06: the appended fanfare has no source snd! tag and no key in source_sound_duration_ms
        name = "sound" + chr(92) + "sfx" + chr(92) + "ui" + chr(92) + "grunt_birthday_party"
        self.assertIn(name, cc.CUSTOM_SOUNDS)
        fanfare = {"sound": name, "tag": 3368, "samples": 29106, "rate": 11025}
        manifest = {"map": "a10", "entries": [{"tag": 2878}, fanfare], "source_sound_duration_ms": {"2878": 4715}}
        durations = cc.scripted_sound_durations(manifest, "a10")
        self.assertEqual(durations[2878], 141)
        self.assertEqual(durations[3368], 79)   # 2.64 s -> 2640 ms -> 79 ticks
        # a real source sound missing its duration, or with a bad one, still raises
        manifest["entries"].append({"tag": 2900, "sound": "sound" + chr(92) + "dialog" + chr(92) + "x"})
        with self.assertRaisesRegex(ValueError, "duration"):
            cc.scripted_sound_durations(manifest, "a10")
        manifest["entries"].pop()
        # a custom sound with a broken entry raises too
        fanfare["samples"] = 0
        with self.assertRaisesRegex(ValueError, "custom"):
            cc.scripted_sound_durations(manifest, "a10")

    def test_custom_sound_names_match_the_fanfare_tool(self):
        import fanfare_audio
        self.assertIn(fanfare_audio.NAME, cc.CUSTOM_SOUNDS)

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

    def test_team_nav_point_flags_compile_to_events(self):
        # hs.c:14803-14821: activate [navpoint, team, flag, real]; deactivate [team, flag]. Values match a10's mission_tunnel nodes.
        def arg(datum,nxt,type_id,data): return {'datum':datum,'flags':9,'next':nxt,'type_id':type_id,'data':data,'index_union':type_id}
        def call(datum,child,name,first): return [{'datum':datum,'flags':0,'child':child,'index_union':0},
                                                   {'datum':child,'flags':1,'text':name,'next':first}]
        nodes=(call(1,2,'activate_team_nav_point_flag',3)+
               [arg(3,4,21,1),arg(4,5,33,0xffff0001),arg(5,6,12,40),arg(6,cc.NONE,6,struct.unpack('<I',struct.pack('<f',0.5))[0])]+
               call(10,11,'deactivate_team_nav_point_flag',12)+[arg(12,13,33,0xffff0001),arg(13,cc.NONE,12,40)])
        compiler=cc.Compiler({'globals':[],'trigger volumes':[]},{'nodes':nodes,'expressions':[]})
        compiler.owner='t'
        compiler.statement(1); compiler.statement(10)
        events=[(c[2],c[3],c[4]) for c in compiler.code if c[0]==cc.OPS['event'] and c[1] in (cc.EVENT['nav_on'],cc.EVENT['nav_off'])]
        self.assertEqual([(c[1],c[2],c[3],c[4]) for c in compiler.code],[(cc.EVENT['nav_on'],40,1,0.5),(cc.EVENT['nav_off'],40,0,0.0)])
        self.assertEqual(len(events),2)

    def test_team_nav_point_objects_compile_to_object_events(self):
        # hs.c:14815: activate [navpoint, team, object, real]; deactivate [team, object]. Values match a30's objective_cave (the jeep, object name 12, z 0.5).
        # The reference is NAV_OBJECT | name; a team other than the player's (1) reaches no player (hud_activate_team_nav_point :331) and emits nothing.
        def arg(datum,nxt,type_id,data,flags=9): return {'datum':datum,'flags':flags,'next':nxt,'type_id':type_id,'data':data,'index_union':type_id}
        def call(datum,child,name,first): return [{'datum':datum,'flags':0,'child':child,'index_union':0},
                                                   {'datum':child,'flags':1,'text':name,'next':first}]
        half=struct.unpack('<I',struct.pack('<f',0.5))[0]
        nodes=(call(1,2,'activate_team_nav_point_object',3)+
               [arg(3,4,21,1),arg(4,5,33,0xffff0001),arg(5,6,37,0xffff000c),arg(6,cc.NONE,6,half)]+
               call(10,11,'deactivate_team_nav_point_object',12)+[arg(12,13,33,0xffff0001),arg(13,cc.NONE,37,0xffff000c)]+
               call(20,21,'activate_team_nav_point_object',22)+[arg(22,23,21,1),arg(23,24,33,0xffff0003),arg(24,25,37,0xffff000c),arg(25,cc.NONE,6,half)]+
               call(30,31,'deactivate_team_nav_point_object',32)+[arg(32,33,33,0xffff0001),arg(33,cc.NONE,37,0xffff0009,flags=13)]+     # a global variable (flag 4), not an object name leaf
               call(40,41,'deactivate_team_nav_point_object',42)+[arg(42,43,33,0xffff0001),arg(43,cc.NONE,37,0xffff0100)])               # past the object name table
        inventory={'globals':[],'trigger volumes':[],'object names':[{'name':'n%d'%i,'object type':'vehicle'} for i in range(16)]}
        compiler=cc.Compiler(inventory,{'nodes':nodes,'expressions':[]})
        compiler.owner='t'
        compiler.statement(1); compiler.statement(10); compiler.statement(20)
        rows=[(c[1],c[2],c[3],c[4]) for c in compiler.code]
        self.assertEqual(rows,[(cc.EVENT['nav_on'],cc.NAV_OBJECT|12,1,0.5),(cc.EVENT['nav_off'],cc.NAV_OBJECT|12,0,0.0)])
        self.assertEqual(cc.NAV_OBJECT,0x80000000)
        self.assertEqual(len([a for a in compiler.audit if 'team 3' in a['adaptation']]),1)
        with self.assertRaisesRegex(ValueError,'scenario object name'): compiler.statement(30)
        with self.assertRaisesRegex(ValueError,'scenario object name'): compiler.statement(40)

    def test_player_effect_shake_maxima_compile_to_events(self):
        # player_effects.c:672 / :397: translation (horizontal, vertical, depth) and rotation (yaw, pitch, roll degrees); events read three scratch globals
        def f(x): return struct.unpack('<I',struct.pack('<f',x))[0]
        def arg(datum,nxt,data): return {'datum':datum,'flags':9,'next':nxt,'type_id':6,'data':f(data),'index_union':6}
        def call(datum,child,name,first): return [{'datum':datum,'flags':0,'child':child,'index_union':0,'next':cc.NONE},
                                                   {'datum':child,'flags':1,'text':name,'next':first}]
        nodes=(call(1,2,'player_effect_set_max_translation',3)+[arg(3,4,0.01),arg(4,5,0.0),arg(5,cc.NONE,0.02)]+
               call(10,11,'player_effect_set_max_rotation',12)+[arg(12,13,0.1),arg(13,14,0.1),arg(14,cc.NONE,0.2)])
        compiler=cc.Compiler({'globals':[],'trigger volumes':[]},{'nodes':nodes,'expressions':[]})
        compiler.owner='t'
        compiler.statement(1); compiler.statement(10)
        events=[(c[2],c[3]) for c in compiler.code if c[0]==cc.OPS['event'] and c[1]==cc.EVENT['shake']]
        self.assertEqual(events,[(cc.SHAKE_TEMP,0),(cc.SHAKE_TEMP+3,1)])
        self.assertEqual([c[1] for c in compiler.code if c[0]==cc.OPS['set']],[cc.SHAKE_TEMP+k for k in range(6)])

    def test_staging_ops_compile_to_actor_events(self):
        # ai_actors <ref> is the only object list a10 stages; shield must be zero, health is absolute (unit_scripting_commands.c:103)
        def arg(datum,nxt,type_id,data): return {'datum':datum,'flags':9,'next':nxt,'type_id':type_id,'data':data,'index_union':type_id}
        def call(datum,child,name,first): return [{'datum':datum,'flags':0,'child':child,'index_union':0},
                                                   {'datum':child,'flags':1,'text':name,'next':first}]
        nodes=call(1,2,'object_cannot_take_damage',3)+call(3,4,'ai_actors',5)+[arg(5,cc.NONE,17,0x80010003)]
        nodes[0]['next']=nodes[2]['next']=cc.NONE   # call nodes are list members too
        compiler=cc.Compiler({'globals':[],'trigger volumes':[]},{'nodes':nodes,'expressions':[]})
        compiler.owner='t'
        compiler.statement(1)
        self.assertEqual([(c[1],c[2],c[3],c[4]) for c in compiler.code],[(cc.EVENT['actor'],0x80010003,0,0.0)])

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
        # begin (the level decides whether its participants exist), skip the lines when unable (status 5), the lines, end (status 6)
        self.assertEqual([row[0] for row in compiler.code],
                         [cc.OPS[n] for n in ('event','branch','event','wait','delay','event','wait','event')])
        self.assertEqual([row[2] for row in compiler.code if row[0]==cc.OPS['event']],[0,10,11,0])
        self.assertEqual([row[1] for row in compiler.code if row[0]==cc.OPS['event']],
                         [cc.EVENT['conversation'],cc.EVENT['dialogue'],cc.EVENT['dialogue'],cc.EVENT['conversation']])
        self.assertEqual(compiler.code[1][3],len(compiler.code)-1)   # unable: jump over the lines to the end event
        self.assertEqual(compiler.pred,[[cc.PRED['conv_status'],0,0.0],[cc.PRED['const'],0,5.0],[cc.PRED['!='],0,0.0],
                                        [cc.PRED['sound_time'],10,90.0],
                                        [cc.PRED['not'],0,0.0],
                                        [cc.PRED['const'],0,15.0],
                                        [cc.PRED['sound_time'],11,45.0],
                                        [cc.PRED['not'],0,0.0]])
        with self.assertRaisesRegex(ValueError,'missing source duration'):
            cc.Compiler(inventory,scripts,{10:90}).statement(1)
        scripts['nodes'][1]['text']='ai_conversation_status'
        status=cc.Compiler(inventory,scripts)
        status.expression(1)
        self.assertEqual(status.pred,[[cc.PRED['conv_status'],0,0.0]])

    def test_containment_repeated_door_command_returns_false(self):
        # OpenCE device_group_change returns false when the prior command
        # already set this group's desired value to zero; #366: containment_1_door_3
        # changes only once (device flags 5), so no automatic open undoes it: exact, no note.
        source_node=4243986819
        inventory={'globals':[],'trigger volumes':[],'device groups':[],
                   'machines':[{'name':31,'position group':-1,'device flags':5}]}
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
        self.assertEqual([],[a for a in compiler.audit if a['operation']=='device_set_position'])
        inventory['machines'][0]['device flags']=1   # a door its automatic open can reopen: the repeat's answer is not known
        with self.assertRaisesRegex(ValueError,'unsupported REQUIRED'):
            compiler.expression(source_node)
        inventory['machines'][0]['device flags']=5
        compiler.nodes[source_node]['datum']=source_node+1
        compiler.nodes[source_node+1]=compiler.nodes.pop(source_node)
        with self.assertRaisesRegex(ValueError,'unsupported REQUIRED'):
            compiler.expression(source_node+1)

    def test_real_package_source_final_gates(self):
        directory=ROOT/'assets_build/a10'
        if not (directory/'campaign/scripts.json').exists(): self.skipTest('local scenario not extracted')
        with tempfile.TemporaryDirectory() as temp:   # a copy named a10 (the audio folder follows the name): a real write would touch the mtimes test_campaign_split snapshots
            copy=Path(temp)/'a10'
            shutil.copytree(directory,copy,ignore=shutil.ignore_patterns('bitmaps.pak','models*.pak','anims*.pak','impostors.pak','cutscene_cards.pak','hud_sprites.pak','credits_art.pak','shadow_proxy.pak','cross_quads.pak'))
            target,counts,approx=cc.package(copy)
            first=target.read_bytes()
            cc.package(copy)
            self.assertEqual(first,target.read_bytes())
        header=struct.unpack_from('<4s15I',first)
        self.assertEqual((header[0],header[2],header[3]),(b'DCAM',len(first)-4,cc.fnv1a(first[64:-4])))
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
                 "device_set_position_immediate": 3, "device_group_set": 4, "device_group_set_immediate": 5,
                 "device_one_sided_set": 6, "device_set_never_appears_locked": 7, "device_group_change_only_once_more_set": 8}   # 6..8 (2026-10-30): CAMP_DOOR_ONE_SIDED / NEVER_LOCKED / ONCE_MORE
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
        if not (ROOT / "assets_build/a10/campaign/scripts.json").exists(): self.skipTest("local scenario not extracted")
        report = {}
        cc.package(ROOT / "assets_build/a10", dry_run=True, report=report)   # dry run: this test never rewrites the real a10 campaign files (test_campaign_split snapshots their mtimes)
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "a10.dccp"
            path.write_bytes(report["files"]["a10.dccp"])
            pkg = cc.read_package(path)
        self.assertEqual(pkg["version"], cc.VERSION)
        self.assertEqual(cc.VERSION, 7)   # 7: the spawn waypoints in a table (Fix B); P-A3: CAMP_WAKE, dormant tracks, 64 conversations; 6: 192 tracks, the sixth faction, the blind / deaf ops (a10 differs from version 5 by the version word only)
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

    def test_real_a10_seats_the_chief_in_the_cryotube(self):
        """fast_setup and tutorial_setup unit_enter_vehicle the player into cryotube_1 (units.c unit_scripting_enter_vehicle): a CAMP_CHOREO_PLAYER_ENTER
        (3) before the unit_exit_vehicle (2) of tutorial_action, so the scripted camera sees him in the tube."""
        if not (ROOT / "assets_build/a10/campaign/scripts.json").exists(): self.skipTest("local scenario not extracted")
        report = {}
        cc.package(ROOT / "assets_build/a10", dry_run=True, report=report)
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "a10.dccp"
            path.write_bytes(report["files"]["a10.dccp"])
            pkg = cc.read_package(path)
        choreo = [i for i in pkg["instructions"] if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["choreo"]]
        self.assertTrue([i for i in choreo if i[3] == 3], "no PLAYER_ENTER")
        self.assertTrue([i for i in choreo if i[3] == 2], "no PLAYER_EXIT")
        self.assertEqual({i[2] for i in choreo if i[3] == 3} - {i[2] for i in choreo if i[3] == 2}, set())   # every tube entered is exited

    def test_real_a10_not_automatic_doors_are_created(self):
        """mission_a10 wakes x10_post after the cinematic; its object_creates are the only thing that makes the not automatic doors exist
        (OpenCE objects.c object_new_from_scenario skips them at load). Before dc_opening woke it, 36 of them were never created."""
        if not (ROOT / "assets_build/a10/campaign/scripts.json").exists(): self.skipTest("local scenario not extracted")
        report = {}
        cc.package(ROOT / "assets_build/a10", dry_run=True, report=report)
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "a10.dccp"
            path.write_bytes(report["files"]["a10.dccp"])
            pkg = cc.read_package(path)
        objects = report["files"]["objects.bin"]
        count, size = struct.unpack_from("<I", objects, 4)[0], struct.calcsize(cc.OBJECT_ROW)
        rows = [struct.unpack_from(cc.OBJECT_ROW, objects, 8 + i * size) for i in range(count)]
        created = {i[2] for i in pkg["instructions"] if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["object"] and i[3] == 0}
        colliders = {r[0] for r in pkg["doors"] if r[3] & 1}
        missing = [r[0] for r in rows if r[1] == 5 and r[6] & 1 and r[0] in colliders and r[0] not in created]
        self.assertEqual(missing, [])
        self.assertIn(b"x10_post", {t[3].rstrip(b"\0") for t in pkg["tracks"]})


class HostRuntimeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler=shutil.which(os.environ.get('CC','gcc'))
        if not compiler and os.name=='nt':
            candidate=Path('C:/msys64/mingw64/bin/gcc.exe')
            if candidate.exists(): compiler=str(candidate)
        if not compiler: raise unittest.SkipTest('host C compiler missing')
        cls.temp=tempfile.TemporaryDirectory()
        cls.compiler=compiler
        cls.binary=Path(cls.temp.name)/('campaign.exe' if os.name=='nt' else 'campaign')
        cls.env=os.environ.copy()
        cls.env['PATH']=str(Path(compiler).parent)+os.pathsep+cls.env.get('PATH','')
        cls.sh4zam=Path(os.environ.get('SH4ZAM',ROOT/'third_party/SH4DER-PVR/third_party/sh4zam'))
        subprocess.run([compiler,'-std=c99', '-fasm','-O2','-ffast-math','-Wall','-Wextra','-Werror','-Isrc',
                        f'-I{cls.sh4zam / "include"}',
                        'tests/campaign_test.c','src/campaign.c','-lm','-o',str(cls.binary)],cwd=ROOT,env=cls.env,check=True)

    @classmethod
    def tearDownClass(cls): cls.temp.cleanup()

    def run_host(self,*args):
        subprocess.run([str(self.binary),*map(str,args)],cwd=ROOT,env=self.env,check=True)

    def test_runtime_state_machine(self): self.run_host()

    def compile_host(self, name, sources, flags=()):
        binary=Path(self.temp.name)/(name+('.exe' if os.name=='nt' else ''))
        subprocess.run([self.compiler,'-std=gnu17','-O2','-Wall','-Wextra','-Werror','-Isrc',f'-I{self.sh4zam / "include"}',
                        '-Dmemalign(a,n)=malloc(n)',*flags,*sources,'-lm','-o',str(binary)],cwd=ROOT,env=self.env,check=True)
        return binary

    def test_ai_navigation(self):
        binary=self.compile_host('ai_nav',['tests/ai_nav_test.c','src/ai_nav.c'])
        subprocess.run([str(binary)],cwd=ROOT,env=self.env,check=True)

    def test_ai_orders(self):
        # command list executor, squads, migration, stances against synthetic tables, then the real a10 ai.bin
        binary=self.compile_host('ai',['tests/ai_test.c','src/ai.c','src/ai_nav.c','src/campaign.c','src/gameplay.c','src/weapon.c','src/collision.c'])
        real=ROOT/'assets_build/a10/campaign/ai.bin'
        second=ROOT/'assets_build/a30/campaign/ai.bin'   # vehicles spec P-A4: the a30 file (22 encounters, 250 spawn rows) read by the same loader
        args=[str(real)] if real.exists() else []
        if args and second.exists() and second.stat().st_size>200: args.append(str(second))
        subprocess.run([str(binary),*args],cwd=ROOT,env=self.env,check=True)

    def test_autosave_state_machine(self):
        # OpenCE main.c checkpoint request: safe checks every 11 ticks, four in a row, 240 tick give-up, unsafe and cancel
        binary=Path(self.temp.name)/('autosave.exe' if os.name=='nt' else 'autosave')
        subprocess.run([self.compiler,'-std=c99', '-fasm','-O2','-Wall','-Wextra','-Werror','-Isrc','tests/autosave_test.c','src/autosave.c','-o',str(binary)],
                       cwd=ROOT,env=self.env,check=True)
        subprocess.run([str(binary)],cwd=ROOT,env=self.env,check=True)

    def test_savegame_serialisation(self):
        # ROADMAP M6: the VMU save is written field by field with a checksum; round trip, damage, version, and the 30 block cap
        binary=self.compile_host('savegame',['tests/savegame_test.c','src/savegame.c'])
        subprocess.run([str(binary)],cwd=ROOT,env=self.env,check=True)

    def test_every_built_package_loads_at_version_5(self):
        # vehicles spec P-A3: the loader refuses any other version, so all ten .dccp must have been rebuilt (build_map.py --map a10 + build_map.py --all)
        found = sorted((ROOT / 'assets_build').glob('*/campaign/*.dccp'))
        if not found: self.skipTest('no built campaign package')
        for path in found:
            with self.subTest(map=path.stem): self.run_host(path, 'load')

    def test_compiled_a30_package_loads_in_the_runtime(self):
        # the full a30 compile (not yet written to disk, P-A4): 104 tracks, 85 of them dormant, every CAMP_WAKE in range
        import campaign_maps
        source = ROOT / 'assets_build/a30'
        if not (source / 'campaign/scripts.json').exists() or not (source / 'tags.pak').exists(): self.skipTest('a30 not extracted')
        report = {}
        cc.package(source, None, campaign_maps.load('a30'), dry_run=True, report=report)
        path = Path(self.temp.name) / 'a30_full.dccp'
        path.write_bytes(report['files']['a30.dccp'])
        self.run_host(path, 'load')
        pkg = cc.read_package(path)
        self.assertEqual((pkg['version'], len(pkg['tracks'])), (7, 142))   # CAMPAIGN_VERSION 7 (waypoint rows, src/campaign.h); + save_cave_bridge (C3)
        self.assertEqual(123, sum(1 for t in pkg['tracks'] if t[2] & cc.TRACK_DORMANT))

    def test_a30_route_in_the_runtime(self):
        # vehicles spec P-A4: the staged a30 package (build_map.py --map a30 --only campaign,campaign-runtime) in the C runtime. A host driver walks the
        # first volumes: the intro, the first encounter and its waves, the cave (device_group_get blocks on the missing bridge control until the test plays it),
        # the BSP switch, the cave exit that wakes the three missions. No collision, AI or renderer: source gates and phase boundaries only.
        path = ROOT / 'assets_build/a30/campaign/a30.dccp'
        if not path.exists(): self.skipTest('a30 not built')
        self.assertGreater(path.stat().st_size, 50000, 'the Alpha package is on disk: rebuild with build_map.py --map a30 --only campaign,campaign-runtime')
        self.run_host(path, 'a30')

    def test_a30_dropship_interim_route_in_the_runtime(self):
        # vehicles spec P-A5, Decision 3 (off in the shipped package): a30 compiled in memory with DROPSHIP_INTERIM runs the same route. Since P-C3 the squads ride the
        # real c_dropship, so the flag compiles no landing order (the route test asserts seen_land == 0 in its default branch). The module is put back to False whatever happens.
        source = ROOT / 'assets_build/a30'
        if not (source / 'campaign/scripts.json').exists() or not (source / 'tags.pak').exists(): self.skipTest('a30 not extracted')
        import campaign_maps
        module = campaign_maps.load('a30')
        report = {}
        module.DROPSHIP_INTERIM = True
        try: cc.package(source, None, module, dry_run=True, report=report)
        finally: module.DROPSHIP_INTERIM = False
        path = Path(self.temp.name) / 'a30_interim.dccp'
        path.write_bytes(report['files']['a30.dccp'])
        self.run_host(path, 'a30')

    def test_a30_spawns_stream_through_the_actor_slots(self):
        # vehicles spec P-A5: 250 a30 spawns (107 + 143 per BSP) through GP_MAX_ACTORS 32, as a10's streaming: the real campaign.c and gameplay.c under the level's residency rule
        path = ROOT / 'assets_build/a30/campaign/a30.dccp'
        if not path.exists(): self.skipTest('a30 not built')
        self.assertGreater(path.stat().st_size, 50000, 'the Alpha package is on disk: rebuild with build_map.py --map a30 --only campaign,campaign-runtime')
        binary=self.compile_host('stream',['tests/stream_test.c','src/campaign.c','src/gameplay.c','src/weapon.c','src/collision.c'])
        subprocess.run([str(binary),str(path)],cwd=ROOT,env=self.env,check=True)

    def test_real_devfx_rows_name_machine_sounds(self):
        """devfx.bin ('DCDX', src/devices.h device_fx_load): per machine and control row the snd! of its open / close / opened / closed / depowered / repowered /
        delay effect and, for a control, its on / off / denied effect (OpenCE devices.c device_effect_new :929, device_update :485-524, device_controls.c :205-216),
        and the tag index of the machine or control: vehsfx.bin version 3 finds its looping sounds by it (a row exists for a device with an lsnd attachment too)."""
        for name in ("a10", "a50", "b30"):
            path = ROOT / "assets_build" / name / "campaign" / "devfx.bin"
            if not path.exists(): self.skipTest("local runtime package absent")
            blob = path.read_bytes()
            self.assertEqual(b"DCDX", blob[:4])
            count, = struct.unpack_from("<I", blob, 4)
            rows_end = 8 + count * 48
            at = rows_end
            while at < len(blob):                                                                # the optional trailers: 'DDST' (per-tag device sound distances) and 'DBSP' (per machine BSP masks)
                tag, n = blob[at:at + 4], struct.unpack_from("<I", blob, at + 4)[0]
                if tag == b"DDST":
                    for i in range(n):
                        _tag, dmin, dmax = struct.unpack_from("<Iff", blob, at + 8 + 12 * i)
                        self.assertGreater(dmin, 0.0)
                        self.assertGreaterEqual(dmax, dmin)
                    at += 8 + n * 12
                elif tag == b"DBSP":
                    at += 8 + n * 8
                else:
                    self.fail(f"{name}: unknown devfx trailer {tag!r}")
            self.assertEqual(at, len(blob))
            pkg = cc.read_package(ROOT / "assets_build" / name / "campaign" / f"{name}.dccp")
            names = {row[0] for row in pkg["doors"]}
            rows = [struct.unpack_from("<12I", blob, 8 + 48 * i) for i in range(count)]
            self.assertTrue(rows)
            self.assertLessEqual({r[0] for r in rows}, names)                                   # every row is a machine or control of the package
            self.assertEqual(len({r[0] for r in rows}), count)
            self.assertTrue(all(r[11] != 0xFFFFFFFF for r in rows))                              # every row names its machine or control tag
            tags = {t for r in rows for t in r[1:11] if t != 0xFFFFFFFF}
            self.assertTrue(tags)
            if name != "a10":
                manifest = json.loads((ROOT / "assets_build" / name / "audio" / "audio_manifest.json").read_text(encoding="utf-8"))
                known = {e["tag"] for e in manifest["entries"]}
                self.assertLessEqual(tags, known, name)                                          # every sound is in the converted audio
            self.assertLess(len(tags), 40, name)                                                 # a few small clips: the loader preloads them all
            bank = ROOT / "assets_build" / name / "sfx" / "vehsfx.bin"
            if bank.exists():                                                                    # the machine types of the baked loops are tags of these rows
                import vehicle_audio as va
                self.assertLessEqual({m["tag"] for m in va.unpack(bank.read_bytes()).get("machines", [])}, {r[11] for r in rows}, name)

    def test_real_a10_wakes_name_dormant_tracks(self):
        path = ROOT / 'assets_build/a10/campaign/a10.dccp'
        if not path.exists(): self.skipTest('local runtime package absent')
        pkg = cc.read_package(path)
        wake = cc.EVENT['wake']
        targets = [row[2] for row in pkg['instructions'] if row[0] == cc.OPS['event'] and row[1] == wake]
        dormant = {i for i, t in enumerate(pkg['tracks']) if t[2] & cc.TRACK_DORMANT}
        self.assertEqual(28, len(dormant))   # 27 + x10_post, woken by dc_opening (mission_a10)
        self.assertTrue(targets and set(targets) == dormant)
        self.assertTrue(all(t[2] in (0, 1, 2) for i, t in enumerate(pkg['tracks']) if i not in dormant))   # the stage gates of a10 are untouched

    def test_real_a10_level_music_ends_before_the_bridge_and_end_scenes(self):
        """mission_bridge (set $play_music_a10_01 0 before game_save and cinematic_x20) ends the cryo music; the hand track dc_bridge kept the flag
        set. A movie also waits 12 ticks after its save (OpenCE keeps every hs thread running during a cinematic; the port's single pending event
        froze the music thread that answers a cleared flag), so x20 and x30 no longer play over the level music."""
        if not (ROOT / "assets_build/a10/campaign/scripts.json").exists(): self.skipTest("local scenario not extracted")
        report = {}
        cc.package(ROOT / "assets_build/a10", dry_run=True, report=report)
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "a10.dccp"
            path.write_bytes(report["files"]["a10.dccp"])
            pkg = cc.read_package(path)
        compiler = report["compiler"]
        code, movie = pkg["instructions"], cc.EVENT["movie"]
        scenes = [i for i, row in enumerate(code) if row[0] == cc.OPS["event"] and row[1] == movie and row[2] in (1, 2)]   # x20 and x30; the x20 handover (3) follows x20 at once
        self.assertEqual(2, len(scenes))
        for i in scenes:
            self.assertEqual(cc.OPS["delay"], code[i - 1][0], "no settle delay before the scene")
            self.assertEqual(12.0, pkg["predicates"][code[i - 1][1]][2])
        bridge = next(t for t in pkg["tracks"] if t[3].rstrip(b"\0") == b"dc_bridge")
        slot = compiler.gslot_map[compiler.globals["play_music_a10_01"]]
        clears = [row for row in code[bridge[0]:scenes[0]] if row[0] == cc.OPS["set"] and row[1] == slot]
        self.assertEqual(1, len(clears))
        self.assertEqual(0.0, pkg["predicates"][clears[0][2]][2])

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

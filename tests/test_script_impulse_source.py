"""#191: a script's sound_impulse_start with a source object plays at that object (OpenCE game_sound.c:525 scripted_sound_new: the source's "head" marker, else its origin;
NONE unspatialized; hs.c:10519 sound_impulse_start_definition), heard over the snd!'s own distances (sound_definitions.c :59-81).

  * the compiler: CAMP_SOUND_AT (src/campaign.h) packs the tag, list_get n, volume, the distances and the source; no source stays the CAMP_DIALOGUE aux 1 impulse
  * the runtime: campaign.c treats it as the impulse of its tag; level.c resolves the source when it starts, queues it, plays the line or the clip there
  * tests/test_campaign_integration.py runs the real campaign_events on both forms
"""
import struct
import sys
import types
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_campaign as cc  # noqa: E402

LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
CAMPAIGN = (ROOT / "src/campaign.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
HEADER = (ROOT / "src/campaign.h").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
CONVERT = (ROOT / "tools/assets/convert_campaign.py").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def fake_compiler(nodes, calls, named=(), names=8):
    """The Compiler methods impulse_start / impulse_source need, over hand-made script nodes: leaf = (flags, data), call = (name, args)."""
    events = []
    me = types.SimpleNamespace(owner="test", inv={"object names": [{"name": f"o{i}", "object type": "biped" if i in named else "device_machine"} for i in range(names)]},
                               named_bipeds=set(named), nodes={d: {"flags": f, "data": v} for d, (f, v) in nodes.items()},
                               sound_distances=lambda tag: (3.0, 20.0) if tag == 5 else (0.9, 5.0))
    me.parse = lambda d: (calls[d][0], calls[d][1], me.nodes[d])
    me.constant = lambda d: float(me.nodes[d]["data"])
    me.sound_tag = lambda d: me.nodes[d]["data"] & 0xffff
    me.scale_constant = lambda d: 0.5
    me.named_biped = lambda d: cc.Compiler.named_biped(me, d)
    me.impulse_source = lambda d: cc.Compiler.impulse_source(me, d)
    me.event = lambda kind, arg=0, aux=0, value=0.0: events.append((kind, arg, aux, value))
    return me, events


def decode(value):
    """level.c script_sound_source: the ai reference of a CAMP_SOUND_AT value >= 0."""
    v = int(value)
    return (v >> 22) << 30 | ((v >> 14) & 255) << 16 | (v & 16383)


class Compiler(unittest.TestCase):
    def test_no_source_is_the_plain_impulse(self):
        me, ev = fake_compiler({1: (1, 5), 2: (1, cc.NONE), 3: (1, 0)}, {})
        cc.Compiler.impulse_start(me, [1, 2, 3])
        self.assertEqual(ev, [("dialogue", 5, 1, 0.5)])

    def test_named_biped_device_and_ai_unit(self):
        nodes = {1: (1, 5), 2: (1, 0xE0010003), 3: (1, 0), 4: (1, 0xE0010006),
                 10: (0, 0), 11: (0, 0), 12: (0, 0), 13: (1, 2 << 30 | 7 << 16 | 300), 14: (1, 2)}
        calls = {10: ("unit", [11]), 11: ("list_get", [12, 14]), 12: ("ai_actors", [13])}
        me, ev = fake_compiler(nodes, calls, named={3})
        cc.Compiler.impulse_start(me, [1, 2, 3])    # o3 is a named biped: its spawn row
        cc.Compiler.impulse_start(me, [4, 4, 3])    # o6 a device: an object name
        cc.Compiler.impulse_start(me, [1, 10, 3])   # (unit (list_get (ai_actors squad) 2))
        self.assertEqual([e[0] for e in ev], ["sound_at"] * 3)
        dist5, dist6 = 192 | 1280 << 16, 58 | 320 << 16   # 3 / 20 wu and 0.9 / 5 wu in 1/64 wu
        self.assertEqual(ev[0][1:], (5 | 0 << 16 | 127 << 24, dist5, float(3 << 22 | 3)))
        self.assertEqual(decode(ev[0][3]), 0xC0000000 | 3)   # CAMP_AI_NAMED | the name: campaign_spawn_matches finds its row
        self.assertEqual(ev[1][1:], (6 | 127 << 24, dist6, -7.0))
        self.assertEqual(ev[2][1], 5 | 2 << 16 | 127 << 24)
        self.assertEqual(decode(ev[2][3]), 2 << 30 | 7 << 16 | 300)
        self.assertLess(ev[2][3], 16777216.0)   # an exact integer in the float

    def test_volume_is_the_runtime_truncation(self):
        f32 = struct.unpack("<f", struct.pack("<f", 0.5))[0]
        self.assertEqual(int(f32 * 255), 127)   # level.c (int)(e.value*255) of the aux 1 event

    def test_build_reads_the_source_distances(self):
        self.assertIn("sound_distances=None if dry_run else script_sound_distances(directory.name))", CONVERT)
        self.assertIn('elif name == "sound_impulse_start": self.impulse_start(args)', CONVERT)
        self.assertEqual(cc.EVENT["sound_at"], cc.EVENT["gc"] + 1)


class Runtime(unittest.TestCase):
    def test_header_and_load(self):
        self.assertIn("       CAMP_GC,\n       CAMP_SOUND_AT };", HEADER)
        self.assertIn("if (in->a>CAMP_SOUND_AT) return 0;", CAMPAIGN)
        self.assertIn("case CAMP_DIALOGUE: case CAMP_SOUND_AT: {", CAMPAIGN)   # sound_impulse_time sees the tag
        self.assertIn("case CAMP_DIALOGUE: case CAMP_SOUND_AT: case CAMP_TUTORIAL:", CAMPAIGN)   # the quiet opening acks it

    def test_level_resolves_queues_and_plays_at_the_source(self):
        self.assertIn("const int row=campaign_nth_living_spawn(&campaign,(v>>22)<<30|((v>>14)&255u)<<16|(v&16383u),n);", LEVEL)
        self.assertIn("source=script_sound_source(e.value,(e.arg>>16)&255u);distance=e.aux;volume=(int)(e.arg>>24);", LEVEL)
        self.assertIn("voice_queue[voice_write%32].source=source;voice_queue[voice_write%32].distance=distance;", LEVEL)
        self.assertIn("source!=0xFFFFFFFFu ? dialogue_play_at(voice_queue[slot].tag,voice_queue[slot].volume,source,(float)(dist&0xffffu)*(1.0f/64.0f),(float)(dist>>16)*(1.0f/64.0f))", LEVEL)
        self.assertIn("if(object!=0xFFFFFFFFu && (object&VOICE_OBJECT)) return nav_object_position(object&~VOICE_OBJECT,out);", LEVEL)
        clip = LEVEL[LEVEL.index("static int voice_clip_play(unsigned slot) {"):]
        clip = clip[:clip.index("\n}\n")]
        self.assertIn("spatial_gains(cam,aim_fwd,aim_right,at,", clip)
        self.assertIn("return sfx_play(voice_queue[slot].tag,volume,pan);", clip)
        self.assertNotIn("sfx_play(voice_queue[slot].tag,voice_queue[slot].volume,128)", LEVEL)
        self.assertIn("(in->a==CAMP_DIALOGUE || in->a==CAMP_SOUND_AT) && !dialogue_duration_ms(tag)", LEVEL)   # the clip of a sourced impulse is preloaded too

    def test_only_conversation_lines_stop_with_their_speaker(self):
        # ai_communication.c :5150 aborts a conversation line when its unit dies; a script impulse is no conversation: voice_speaker stays the conversation speaker
        self.assertIn("else { printf(\"VOICE start tag %lu\\n\",(unsigned long)voice_queue[slot].tag);voice_started=1;voice_speaker=speaker; }", LEVEL)


class Packages(unittest.TestCase):
    def test_baked_maps_carry_sourced_impulses(self):
        seen = 0
        for m in ("a10", "c10", "c20", "c40", "d40"):
            path = ROOT / f"assets_build/{m}/campaign/{m}.dccp"
            if not path.exists():
                continue
            ins = [i for i in cc.read_package(path)["instructions"] if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["sound_at"]]
            for i in ins:
                self.assertLessEqual(i[3] & 0xffff, i[3] >> 16)
                self.assertLess(i[4], 16777216.0)
            seen += len(ins)
        if not seen:
            raise unittest.SkipTest("campaign scripts not rebaked with #191 (a10 38, c10 11, c20 30, c40 3, d40 14 sourced impulses)")


if __name__ == "__main__":
    unittest.main()

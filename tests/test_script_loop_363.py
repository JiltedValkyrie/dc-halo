"""#363 (the skip census, 2026-11-14): scripted looping sounds made of sfx clips. OpenCE sound/game_sound.c:758 scripted_looping_sound_start (it stops the same loop first, :766)
and :743 scripted_looping_sound_stop. d40 enc5_1_manager starts sound\\sfx\\ambience\\d40\\engine_critical and section6 stops it; a10 tutorial_hud_shield runs the plasma charging
loop for its zapper. Both were an "Omitted staging" note (no loop channel). Now the map module names them (SCRIPT_SFX_LOOPS), the start sets scratch global SFX_LOOP_TEMP to
the loop clip and sends CAMP_MUSIC aux 3 (the start clip in aux >> 8), the stop clears the global when that loop plays; src/level.c script_loop_update plays the resident
loop block ("scrloop" from tools/assets/weapon_audio.py; a10 the "wpncharge" loop it already holds). Real d40 package: assets_build/d40."""
import sys
import types
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))
import build_map  # noqa: E402
import campaign_maps  # noqa: E402
import convert_campaign as cc  # noqa: E402
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import test_vehicle_scripts as tvs   # noqa: E402
else:
    tvs = None

LSND = ("ref", 0, 0xe0000100)   # tag 256
MANIFEST = {"entries": [{"tag": 300, "pak": "sfx"}, {"tag": 301, "pak": "sfx"}, {"tag": 400, "pak": "music"}],
            "loops": [{"tag": 256, "name": "sound\\sfx\\ambience\\d40\\engine_critical", "tracks": [{"start": 301, "loop": 300, "gain": 0.5}]},
                      {"tag": 257, "name": "levels\\d40\\music\\d40_01", "tracks": [{"start": None, "loop": 400, "gain": 1.0}]}]}
INVENTORY = {"globals": [], "trigger volumes": [], "scripts": [], "command lists": [], "object names": [], "vehicles": [], "vehicle palette": []}


def module(names=("sound\\sfx\\ambience\\d40\\engine_critical",)):
    return types.SimpleNamespace(threads=lambda inventory, scripts: (), SKIPPED_STATICS={}, MOVIES=(), SCRIPT_SFX_LOOPS=names)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class Compile(unittest.TestCase):
    def compiler(self, *statements, mod=None):
        nodes, data = tvs.hs_nodes(*statements)
        c = cc.Compiler(INVENTORY, {"nodes": nodes, "expressions": []}, sfx_loops=cc.sfx_loops(MANIFEST), strict=False, module=mod or module(),
                        tag_classes={256: "lsnd", 257: "lsnd"})
        c.owner = "t"
        for d in data: c.statement(d)
        return c

    def test_the_manifest_rows(self):
        self.assertEqual({256: ("sound\\sfx\\ambience\\d40\\engine_critical", 301, 300, 0.5)}, cc.sfx_loops(MANIFEST))
        self.assertEqual({256}, set(cc.sfx_loops(MANIFEST)))   # the old set of lsnd tags

    def test_start_and_stop(self):
        c = self.compiler(["sound_looping_start", LSND, ("ref", 0, 0xffffffff), 1.0], ["sound_looping_stop", LSND])
        ops = [r[0] for r in c.code]
        self.assertEqual(ops, [cc.OPS[n] for n in ("set", "event", "branch", "set")])
        start, event, branch, stop = c.code
        self.assertEqual((start[1], c.pred[start[2]][2]), (cc.SFX_LOOP_TEMP, 300.0))
        self.assertEqual((event[1], event[2], event[3], event[4]), (cc.EVENT["music"], 300, cc.SFX_LOOP_START | 301 << 8, 0.5))
        self.assertEqual(c.pred[branch[1]:branch[1] + 3], [[cc.PRED["global"], cc.SFX_LOOP_TEMP, 0.0], [cc.PRED["const"], 0, 300.0], [cc.PRED["="], 0, 0.0]])
        self.assertEqual(branch[3], len(c.code))   # another loop plays: the stop changes nothing
        self.assertEqual((stop[1], c.pred[stop[2]][2]), (cc.SFX_LOOP_TEMP, 0.0))
        self.assertEqual([], [a for a in c.audit if a["operation"].startswith("sound_looping")])

    def test_a_loop_the_module_does_not_keep_stays_a_note(self):
        c = self.compiler(["sound_looping_start", LSND, ("ref", 0, 0xffffffff), 1.0], mod=module(()))
        self.assertEqual([], c.code)
        self.assertEqual(1, sum(1 for a in c.audit if a["operation"] == "sound_looping_start"))

    def test_the_modules_and_the_pc_only_file(self):
        self.assertEqual((r"sound\sfx\ambience\d40\engine_critical",), campaign_maps.load("d40").SCRIPT_SFX_LOOPS)
        self.assertEqual((r"sound\sfx\weapons\plasma rifle\charging",), campaign_maps.load("a10").SCRIPT_SFX_LOOPS)
        self.assertIn("script_loop.bin", build_map.SFX_PC_ONLY)
        self.assertEqual(111, cc.SFX_LOOP_TEMP)   # src/level.c SCRIPT_LOOP_GLOBAL
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("#define SCRIPT_LOOP_GLOBAL 111u", level)

    def test_the_ram_offset(self):   # the +1,116 B of the loop is paid by the two shadow triangle buffers sharing one (2,592 B bss less)
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("static float sv_scratch_tris[SV_SCRATCH_TRIS][3][3];", level)
        self.assertEqual(1, level.count("float (*tris)[3][3] = sv_scratch_tris;"))   # c05686f7 (F-SHADOW-DEAD-LIMBS) removed sv_send, the second user; ws_send keeps the shared buffer (the 2,592 B figure is from before, not measured again)
        self.assertNotIn("static float tris[SV_CLIP_MAX_TRIS][3][3];", level)
        self.assertNotIn("static float tris[SM_VOL_TRIS_MAX][3][3];", level)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealD40(unittest.TestCase):
    @unittest.skipUnless((ROOT / "assets_build/d40/campaign/inventory.json").exists(), "assets_build/d40 not built")
    def test_the_engine_alarm(self):
        report = {}
        cc.package(ROOT / "assets_build/d40", None, campaign_maps.load("d40"), dry_run=True, report=report)
        comp = report["compiler"]
        self.assertEqual([], [a for a in comp.audit if a["operation"].startswith("sound_looping")])
        starts = [r for r in comp.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["music"] and r[3] & 0xff == cc.SFX_LOOP_START]
        self.assertEqual([(2552, cc.SFX_LOOP_START | 0xffff << 8)], [(r[2], r[3]) for r in starts])   # engine_critical's loop clip, no start clip
        self.assertNotIn(2552, report["audit"]["music_tags"])   # no music stream for it
        sets = sorted(comp.pred[r[2]][2] for r in comp.code if r[0] == cc.OPS["set"] and r[1] == cc.SFX_LOOP_TEMP)
        self.assertEqual([0.0, 2552.0], sets)


if __name__ == "__main__":
    unittest.main()

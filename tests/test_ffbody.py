"""TP2b (FIREFIGHT's third person Chief; Halo: DCE DEPARTURE): the clips the lean body graph leaves out (his melee per weapon label, the stand turns) baked into ffbody.bin by tools/assets/convert_anims.py
and appended to his graph only in FIREFIGHT (src/level.c ff_body_merge over src/anim.c anim_set_append). The campaign never reads the file."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class Append(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc or not (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include").exists():
            self.skipTest("needs a compiler and third_party/SH4DER-PVR/third_party/sh4zam")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/anim_append_test.c"),
                            str(ROOT / "src/anim.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout)
            self.assertIn("anim_append_test: ok", out.stdout)


class Extra(unittest.TestCase):
    def setUp(self):
        try:
            import convert_anims
        except Exception as e:   # the converter needs the tag readers (anim_lib, halotags) of a full checkout
            self.skipTest(f"convert_anims not importable here: {e!r}")
        self.ca = convert_anims

    def test_picks_the_melee_of_the_labels_and_the_stand_turns(self):
        names = ["stand rifle idle", "stand rifle ar melee", "stand rifle sg melee", "stand pistol hp melee%1", "stand rifle sr melee", "stand rifle turn-left",
                 "stand rifle turn-right", "stand unarmed turn-left", "crouch rifle turn-left", "stand missile rl melee", "stand rifle throw-grenade", "stand pistol turn-left"]
        anims = [SimpleNamespace(name=n, data=b"x", frames=7) for n in names]
        anims.append(SimpleNamespace(name="stand pistol turn-right", data=None, frames=7))   # no data: never baked
        keep = {0, 10, 11}   # the lean graph already has the idle, the throw and the pistol turn-left
        got = [names[i] for i in self.ca.firefight_body_extra(anims, keep, {"ar", "hp", "rl"})]
        self.assertEqual(got, ["stand rifle ar melee", "stand pistol hp melee%1", "stand rifle turn-left", "stand rifle turn-right", "stand missile rl melee"])
        self.assertEqual(self.ca.FIREFIGHT_BODY_MAPS, frozenset({"c40", "d40", "b30", "a10", "a30", "a50", "b40", "c10", "c20", "d20"}))   # hosts + OUTPOST contract maps

    def test_picks_the_crouch_moves_for_the_third_person_pose(self):
        names = ["stand rifle idle", "crouch rifle idle", "crouch rifle move-front", "crouch rifle move-back", "crouch rifle move-left", "crouch rifle move-right",
                 "crouch pistol move-front%2", "crouch missile move-front", "crouch unarmed move-front", "crouch rifle aim-move", "stand rifle land-soft", "stand pistol land-hard",
                 "crouch rifle land-soft", "stand unarmed land-soft", "stand rifle move-front", "crouch rifle airborne", "crouch support move-front"]
        anims = [SimpleNamespace(name=n, data=b"x", frames=7) for n in names]
        got = [names[i] for i in self.ca.firefight_body_extra(anims, {0, 1, 14}, set())]
        self.assertEqual(got, ["crouch rifle move-front", "crouch rifle move-back", "crouch rifle move-left", "crouch rifle move-right", "crouch pistol move-front%2",
                               "crouch rifle aim-move", "stand rifle land-soft", "stand pistol land-hard", "crouch rifle land-soft"])
        self.assertEqual(self.ca.FFBODY_LAND_CLASSES, ("rifle", "pistol"))
        # the loadout classes only (the missile class crouches in its crouch idle and lands with the legs); the landings of the loadout classes ride with them (land-soft / land-hard, stand and crouch)
        self.assertEqual(got[-3:], ["stand rifle land-soft", "stand pistol land-hard", "crouch rifle land-soft"])

    def test_a10_alone_bakes_the_stand_moves_and_crouch_idles_of_the_weapon_classes(self):
        """F-A10-BODY-LOCO: a10 has no anims_ff.pak and a lean campaign graph (no move clips, no crouch idles), so its contract body walks on ffbody.bin's clips; other maps read them from their own graph."""
        names = ["stand rifle idle", "stand rifle move-front", "stand rifle move-back%1", "stand rifle move-left", "stand rifle move-right", "stand pistol move-front",
                 "stand pistol move-back", "stand pistol move-left", "stand pistol move-right", "stand missile move-front", "stand unarmed move-front", "crouch rifle airborne",
                 "stand rifle airborne", "stand rifle move-front-fast", "crouch rifle idle", "crouch pistol idle%2", "crouch missile idle", "crouch unarmed idle", "crouch support idle"]
        anims = [SimpleNamespace(name=n, data=b"x", frames=7) for n in names]
        off = [names[i] for i in self.ca.firefight_body_extra(anims, {0}, set())]
        self.assertEqual(off, [])   # the default: nothing changes for every other map
        got = [names[i] for i in self.ca.firefight_body_extra(anims, {0}, set(), stand_moves=True)]
        self.assertEqual(got, ["stand rifle move-front", "stand rifle move-back%1", "stand rifle move-left", "stand rifle move-right", "stand pistol move-front",
                               "stand pistol move-back", "stand pistol move-left", "stand pistol move-right", "stand missile move-front",
                               "crouch rifle idle", "crouch pistol idle%2", "crouch missile idle"])
        self.assertEqual(self.ca.FFBODY_STAND_MOVE_MAPS, frozenset({"a10"}))
        self.assertEqual(self.ca.FFBODY_STAND_MOVE_CLASSES, ("rifle", "pistol", "missile"))   # Parity 2026-11-06: rocket launchers appear from wave 5-6
        self.assertEqual(self.ca.FFBODY_CROUCH_IDLE_CLASSES, ("rifle", "pistol", "missile"))
        keep = {i for i, n in enumerate(names) if "move" in n or "idle" in n}
        self.assertEqual(self.ca.firefight_body_extra(anims, keep, set(), stand_moves=True), [])   # a graph that has them (safe / whole) adds nothing


class Wiring(unittest.TestCase):
    def test_level(self):
        level = read("src/level.c")
        for needle in ("static void ff_body_merge(uint32_t gtag) {", 'FILE *f = fopen(map_file("ffbody.bin"), "rb");', 'memcmp(x, "DCFB", 4) || antr != gtag',
                       "anim_set_append(g->blob, bsize, x + 8, (size_t)size - 8, nb, total)", "if (firefight_mode) ff_body_merge(gtag);"):
            self.assertIn(needle, level, needle)
        self.assertLess(level.index("if (firefight_mode) ff_body_merge(gtag);"), level.index("    load_anims_graph(m, mtag, gtag);\n    if (!m->graph || !m->rig || !m->graph->has_damage"))
        self.assertEqual(level.count('"ffbody.bin"'), 1)   # only FIREFIGHT's merge reads it

    def test_staged(self):
        bm = read("tools/assets/build_map.py")
        self.assertIn('"vehfeat.pak", "ffbody.bin", "mpgame.bin"', bm)            # stage_map: d40 / b30 carry it (the MULTIPLAYER rows follow, F15 S4)
        self.assertIn('"audio/dialogue_index.bin", "audio/music.bin", "ffbody.bin",', bm)   # ffmaw too (the FFVEH files follow)
        ca = read("tools/assets/convert_anims.py")
        self.assertNotIn("ffbody.unlink", ca)   # AGENTS.md: no script deletes a file

    def test_a10_stage_carries_ffbody(self):
        """F-A10-BODY-LOCO: stage_a10_disc copies ffbody.bin (only firefight_mode reads it; the campaign never opens the file)."""
        text = read("tools/assets/build_map.py")
        at = text.index("def stage_a10_disc")
        block = text[at:at + 6000]
        self.assertIn('"ffbody.bin"', block)
        self.assertNotIn('"anims_ff.pak"', block)   # no whole graph copy for a10: +434 KB on the tightest map (F-A10-BODY-LOCO)


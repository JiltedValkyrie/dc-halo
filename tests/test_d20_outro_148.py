"""#148 d20 outro (cinematic_outro): the elites of (ai_place outro_cov) baked as scene actors (tools/assets/campaign_maps/d20.py CINEMATIC_BAKED_PLACES, build_cinematics.py
baked_place / actor_unit / held_weapon's actor variant weapon, OpenCE ai/actors.c:2440-2455), the THEATRE start of the music the scene only stops (src/cinematic.c
cinematic_scene_orphan_music, src/level.c THEATRE block), and the #147 / #148 CINE WATCH rows (d20 tags 62 flood_captain, 621 banshee_oldplayback)."""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
BUILD = (ROOT / "tools" / "assets" / "build_cinematics.py").read_text(encoding="utf-8").replace("\r\n", "\n")

HARNESS = r'''
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "cinematic.h"
int main(int argc, char **argv) {
    assert(argc == 2 && cinematic_load(argv[1]) == 0);
    uint32_t tags[4];
    size_t n = cinematic_scene_orphan_music(0, tags, 4);
    assert(n == 2 && tags[0] == 7 && tags[1] == 9);   /* 7: stopped twice, never started; 8: started first; 9: stopped before its start */
    assert(cinematic_scene_orphan_music(1, tags, 4) == 0);   /* the scene starts its own music */
    assert(cinematic_scene_orphan_music(0, tags, 1) == 1 && tags[0] == 7);   /* the capacity holds */
    assert(cinematic_scene_orphan_music(2, tags, 4) == 0);   /* no such scene */
    assert(cinematic_scene_orphan_music(0, NULL, 4) == 0);
    cinematic_unload();
    puts("ok");
    return 0;
}
'''


def event(tick, op, arg=0, aux=0, values=()):
    return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))


def music_fixture():
    camera = event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0))
    scene0 = [camera, event(5, 9, 7), event(6, 8, 8, 255), event(7, 9, 8), event(8, 9, 7), event(9, 9, 9), event(10, 8, 9, 255)]
    scene1 = [camera, event(1, 8, 7, 255), event(5, 9, 7)]
    events = scene0 + scene1
    header = struct.pack("<4s5I", b"DCCI", 1, 2, len(events), 48, 0)
    scenes = struct.pack("<4I", 0, len(scene0), 30, 0) + struct.pack("<4I", len(scene0), len(scene1), 30, 0)
    return header + scenes + b"".join(events)


class OrphanMusic(unittest.TestCase):
    def test_runtime(self):
        gcc = shutil.which(os.environ.get("CC", "gcc"))
        if not gcc:
            self.skipTest("host gcc unavailable")
        (ROOT / "build").mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as tmp:
            tmp = Path(tmp)
            (tmp / "cinematics.bin").write_bytes(music_fixture())
            (tmp / "h.c").write_text(HARNESS, encoding="utf-8")
            exe = tmp / "h.exe"
            build = subprocess.run([gcc, "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(tmp / "h.c"),
                                    str(ROOT / "src/cinematic.c"), str(ROOT / "src/map.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe), str(tmp / "cinematics.bin")], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("ok", run.stdout)

    def test_theatre_only(self):
        block = LEVEL[LEVEL.index("    if(theatre_scene>=0) {   /* F-THEATRE"):]
        block = block[:block.index("        goto done;\n    }")]
        self.assertLess(block.index("cinematic_scene_orphan_music(scene,orphan,4);"), block.index("result=play_campaign_scene(scene,video);"))
        self.assertIn("dialogue_music_start(orphan[k],255);", block)   # the gameplay script's scale 1.0 (d20: sound_looping_start d20_06 none 1)
        self.assertEqual(LEVEL.count("cinematic_scene_orphan_music("), 1)   # a run's scene never starts it


class Bake(unittest.TestCase):
    def test_config_row(self):
        import campaign_maps
        d20 = campaign_maps.load("d20")
        self.assertEqual(d20.CINEMATIC_BAKED_PLACES, {"outro": {"encounter": "outro_cov", "squad": "elites", "waves": ((0, 1, 2),)}})
        self.assertIn("outro", [row[0] for row in d20.CINEMATIC_SCENES])
        self.assertIn('self.held_variant.get(arg)', BUILD)   # attach_held_weapons holds the variant's weapon
        self.assertIn('unit = node["unit"].tag.index', BUILD)

    def test_real_bake(self):
        path = ROOT / "assets_build" / "d20" / "campaign" / "cinematics.bin"
        if not path.exists():
            self.skipTest("d20 not built")
        import cutscene_profiles as cp
        pack = cp.read_cinematics(path)
        first, count, ticks, bsp = pack["scenes"][4]
        self.assertEqual((ticks, bsp), (445, 3))
        events = pack["events"][first:first + count]
        elites = [e for e in events if e[1] == 3 and e[3] == 1909]   # characters\elite\elite_special (the specops variant's unit)
        if not elites:
            self.skipTest("d20 cinematics.bin is not rebaked with #148 yet")
        starts = [(-20.34, -67.78), (-20.40, -67.23), (-20.34, -55.21)]   # outro_cov / elites starting locations 0-2
        self.assertEqual([(round(e[4], 2), round(e[5], 2)) for e in elites], starts)
        self.assertTrue(all(e[0] == 30 for e in elites))   # the ai_place tick (after camera_control / cinematic_start)
        held = [e for e in events if e[1] == 3 and e[3] == 820]   # the plasma rifle, one a hand
        self.assertEqual(sorted(e[2] for e in held), sorted(0x8000 + e[2] for e in elites))
        self.assertEqual(len([e for e in events if e[1] == 13 and e[2] in {h[2] for h in held}]), 3)
        self.assertEqual([e for e in events if e[1] == 9], [e for e in events if e[1] == 9 and e[2] == 2315 and e[0] == 325])   # d20_06 stopped at 325, never started in the scene


class CineWatch(unittest.TestCase):
    def test_d20_tags(self):
        self.assertIn("static const uint16_t cine_watch_d20[] = { 62, 621 };", LEVEL)
        self.assertIn("if (map_current() == MAP_D20)", LEVEL)
        self.assertIn("#define MAP_D20 8", (ROOT / "src" / "map.h").read_text(encoding="utf-8"))
        maps = (ROOT / "src" / "map.c").read_text(encoding="utf-8")
        rows = [line.split('"')[1] for line in maps.splitlines() if line.startswith('    { "')]   # the map rows (a BSP name list is indented further)
        self.assertEqual(rows.index("d20"), 8)
        self.assertIn("static const uint32_t cine_watch_tags[] = { 437, 451, 471, 42 };", LEVEL)   # the c40 rows unchanged


if __name__ == "__main__":
    unittest.main()

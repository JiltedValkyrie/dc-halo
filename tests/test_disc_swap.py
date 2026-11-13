"""The INSERT DISC N state machine (src/disc_swap.c, docs/archive/campaign/MAPS.md "Two discs"), the map table's disc numbers, and the wiring of the prompt."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))


class StateMachine(unittest.TestCase):
    def test_harness(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "ds.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/disc_swap_test.c"),
                            str(ROOT / "src/disc_swap.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True).stdout
        self.assertIn("disc_swap ok", out, out)


class Staging(unittest.TestCase):
    def test_split_by_disc(self):
        sys.path.insert(0, str(ROOT / "tools"))
        import build_map
        import stage_discs
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "disc"
            for name in ["music.dat", "scene.bin"] + [f"{m}/map.bin" for m in build_map.MAPS] + ["a10/bsp/a10a.dcb", "d40/audio/x.bin"]:
                (src / name).parent.mkdir(parents=True, exist_ok=True)
                (src / name).write_bytes(b"x")
            made = stage_discs.stage(src, Path(tmp) / "out")
            for disc in (1, 2):
                got = sorted(p.name for p in (Path(tmp) / "out" / f"disc{disc}").iterdir())
                want = sorted(["music.dat", "scene.bin", "image.bin"] + [m for m, d in build_map.MAPS.items() if d == disc])   # image.bin: the release marker (F15.content)
                self.assertEqual(got, want, f"disc {disc}: the menu root and its five maps")
            self.assertTrue((Path(tmp) / "out/disc1/a10/bsp/a10a.dcb").exists() and (Path(tmp) / "out/disc2/d40/audio/x.bin").exists())
            self.assertEqual(made, {1: 2 + 5 + 1 + 1, 2: 2 + 5 + 1 + 1})   # the two root files + map.bin x5 + the one extra file + the marker
            for disc in (1, 2):
                self.assertEqual((Path(tmp) / "out" / f"disc{disc}" / "image.bin").read_bytes(), stage_discs.image_marker(False, 3))
            with self.assertRaises(ValueError):   # nothing is overwritten
                stage_discs.stage(src, Path(tmp) / "out")
            self.assertEqual(sorted(p.name for p in (Path(tmp) / "out/disc1").iterdir()), sorted(["music.dat", "scene.bin", "image.bin", "a10", "a30", "a50", "b30", "b40"]))


    def test_disc1_gets_the_firefight_maw(self):
        """FIREFIGHT's Flood host on disc 1 (Halo: DCE DEPARTURE): ffmaw holds only what a run opens (build_map.FIREFIGHT_HOST_FILES and the sfx; FFVEH: vehicles.bin and the hulls for the Warthog); no BSP, campaign, vehicle path or
        dialogue file; disc 2 keeps the full d40 and has no ffmaw; a source with no d40 models.pak makes none."""
        sys.path.insert(0, str(ROOT / "tools"))
        import build_map
        import stage_discs
        import struct
        tags = b"DCTG" + struct.pack("<I", 2) + struct.pack("<I4sII", 1, b"psbs", 40, 4) + struct.pack("<I4sII", 2, b"dpiw", 44, 4) + b"SBSPWEAP"
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "disc"
            names = ["music.dat"] + [f"{m}/map.bin" for m in build_map.MAPS]
            runtime = [f for f in build_map.FIREFIGHT_HOST_FILES if f not in ("map.bin", "tags.pak")]
            left_out = ["bsp/d40a.dcb", "bsp/d40a.pl", "campaign/d40.dccp", "campaign/ai.bin", "campaign/cinematics.bin", "vehpaths.bin",
                        "audio/dialog.bin", "audio/cutscene.bin"]
            for name in names + [f"d40/{f}" for f in runtime + left_out] + ["d40/sfx/sfx_index.bin", "d40/sfx/sfx_common.bin"]:
                (src / name).parent.mkdir(parents=True, exist_ok=True)
                (src / name).write_bytes(b"x")
            (src / "d40/tags.pak").write_bytes(tags)
            stage_discs.stage(src, Path(tmp) / "out")
            ff = Path(tmp) / "out/disc1" / build_map.FIREFIGHT_HOST_FOLDER
            got = sorted(p.relative_to(ff).as_posix() for p in ff.rglob("*") if p.is_file())
            self.assertEqual(got, sorted([f for f in build_map.FIREFIGHT_HOST_FILES if f != "anims.pak"] + ["sfx/sfx_index.bin", "sfx/sfx_common.bin", "arenas.bin"]))   # OUTPOST M2: the host's contract pieces file (tools/assets/outpost_arenas/d40.bin) comes from the repo
            self.assertNotIn(b"SBSP", (ff / "tags.pak").read_bytes())   # sbsp stripped, as stage_map does
            self.assertIn(b"WEAP", (ff / "tags.pak").read_bytes())
            self.assertFalse((Path(tmp) / "out/disc1/d40").exists())   # no d40 folder on disc 1: the campaign list and the disc prompt stay as they are
            self.assertFalse((Path(tmp) / "out/disc2" / build_map.FIREFIGHT_HOST_FOLDER).exists())
            self.assertTrue((Path(tmp) / "out/disc2/d40/bsp/d40a.dcb").exists() and (Path(tmp) / "out/disc2/d40/campaign/d40.dccp").exists())
            self.assertEqual(build_map.stage_firefight_host(Path(tmp) / "none", src / "a10"), 0)   # no models.pak: nothing made
            self.assertFalse((Path(tmp) / "none").exists())
        self.assertNotIn(build_map.FIREFIGHT_HOST_FOLDER, build_map.MAPS)   # never a map id
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn(f'#define FF_MAW_FOLDER "{build_map.FIREFIGHT_HOST_FOLDER}"', level)


class Wiring(unittest.TestCase):
    def text(self, rel):
        return (ROOT / rel).read_text(encoding="utf-8")

    def test_runtime_disc_numbers_are_the_staging_ones(self):
        import build_map
        import mp_maps
        runtime = {m: int(d) for m, d in re.findall(r'\{\s*"([a-z0-9]+)",\s*"[^"]*",\s*(\d+),', self.text("src/map.c"))}
        mp = {m: d for m, d in runtime.items() if m in mp_maps.MP_MAPS or m in mp_maps.MP_H2_HOSTED}   # map.c MP rows (MP ELF only, F15 S7a): disc 3
        self.assertEqual({m: d for m, d in runtime.items() if m not in mp}, build_map.MAPS)
        self.assertEqual(mp, {**mp_maps.MP_MAPS, **{h2: mp_maps.DISC_MP for h2 in mp_maps.MP_H2_HOSTED}})

    def test_every_start_passes_the_prompt(self):
        level = self.text("src/level.c")
        n = level.index("begin_map:")
        self.assertIn("disc_prompt_ensure(map_current())", level[n:n + 400], "level_campaign asks before it loads anything (CONTINUE, the win chain)")
        i = level.index("if(next_map && !next_map->alpha)") if "if(next_map && !next_map->alpha)" in level else level.index("status==4 && next_map")
        chain = level[i:i + 900]
        self.assertLess(chain.index("save_write(1)"), chain.index("level_set_map(map_current()+1u)"), "the won map is saved before the next one is asked for")
        main = self.text("src/main.c")
        self.assertRegex(main, r"action==1 && !disc_prompt_ensure\(\(unsigned\)menu\.level\)")
        self.assertLess(main.index("disc_prompt_ensure"), main.index("level_set_map((unsigned)menu.level)"), "a level select asks before it drops a running game")

    def test_prompt_is_presence_based_and_switchable(self):
        prompt = self.text("src/disc_prompt.c")
        self.assertIn('"/cd/%s/map.bin"', prompt)
        self.assertNotIn("disc ==", prompt.replace("mi->disc", ""))   # no disc id comparison: the dev image holds every map
        self.assertIn("#define DISC_SWAP_PROMPT 1", prompt)
        self.assertIn("if (!DISC_SWAP_PROMPT) return 1;", prompt)
        self.assertIn("snprintf(stage, sizeof(stage), T(STR_DISC_INSERT), disc);", prompt)   # F-LANG-TABLE: the text is src/lang_en.json's
        self.assertIn('"c": "\\"INSERT DISC %u\\""', (ROOT / "src/lang_en.json").read_text(encoding="utf-8"))

    def test_single_image_rule(self):
        """Her ruling (2026-10-26): the GDemu / emulator image never asks for a disc. disc_single_image = every map's map.bin present (the map table's
        MAP_COUNT, not a literal), probed once; disc_prompt_ensure passes it to disc_swap_ensure; the boot prints the 'Disc swap:' row; a missing map on a
        single image is a load error, not a disc number."""
        prompt = self.text("src/disc_prompt.c")
        self.assertIn("disc_swap_all_present(&io, MAP_COUNT)", prompt)
        self.assertIn("disc_swap_ensure(&io, map, ask ? 0 : disc_single_image(), &shown)", prompt)   # ask: F15.exec's file prompt, the caller decided a release disc
        self.assertIn("return prompt_run(NULL, map);", prompt)
        self.assertIn('"Disc swap: SINGLE IMAGE: all %u maps present, disc prompts off\\n"', prompt)
        self.assertIn("static int single_image = -1;", prompt)   # cached after the first probe
        main = self.text("src/main.c")
        self.assertIn("menu.single_image = (uint8_t)disc_single_image();", main)
        self.assertLess(main.index("menu.single_image = (uint8_t)disc_single_image();"), main.index("disc_prompt_ensure((unsigned)menu.level)"))
        level = self.text("src/level.c")
        self.assertIn('"%s: map files missing on this image"', level)
        self.assertIn('disc_single_image() ? "%s is not on this disc" : "%s is on the other disc"', level)

    def test_disc_texts_follow_presence_or_single_image(self):
        """Every disc-number text the menus draw sits under a presence test (con_present) or the single-image rule: a single image never shows
        'Disc N.' / 'DISC n' / 'ON DISC n'. A new presence-blind disc text fails here."""
        draw = self.text("src/menu_draw.c")
        for fmt in ('"Disc %d."', '"ON DISC %u: START ASKS FOR IT"', '"DISC %u"'):
            self.assertEqual(draw.count(fmt), 1, fmt)
            at = draw.index(fmt)
            near = draw[max(0, at - 700):at]
            self.assertIn("m->single_image" if fmt != '"Disc %d."' else "disc[40]", near, fmt)
        n = draw.index('"%s %s", disc, c.note')
        self.assertIn("if (m->single_image) snprintf(note, sizeof(note), \"%s\", c.note);", draw[n - 200:n])
        self.assertEqual(len(re.findall(r'"[^"]*(?:Disc|DISC) %[ud][^"]*"', draw)), 3, "a new disc-number text in menu_draw.c: put it under m->single_image")

    def test_single_image_sort_lists_every_map(self):
        """The GDemu / emulator image is staged with every map (tools/build-game.ps1 -> make disc, DISC_ASSETS=assets_build/disc): its mkdcdisc sort list
        names all ten /<id>/map.bin, so disc_single_image is 1 on it. Checks the newest out/*.sort.txt when one exists (skips on a clean clone)."""
        import build_map
        sorts = sorted((ROOT / "out").glob("halo-dce-v*.sort.txt"), key=lambda p: p.stat().st_mtime) if (ROOT / "out").is_dir() else []
        if not sorts:
            self.skipTest("no staged sort list in out/")
        text = sorts[-1].read_text(encoding="utf-8", errors="replace").replace("\\", "/")
        missing = [m for m in build_map.MAPS if f"/{m}/map.bin" not in text]
        self.assertEqual(missing, [], f"{sorts[-1].name}: a single image without these maps would prompt")

    def test_unlock_hook(self):
        self.assertIn("int menu_map_unlocked(unsigned map) { (void)map; return 1; }", self.text("src/menu.c"))
        self.assertIn("menu_map_unlocked((unsigned)m->level)", self.text("src/menu.c"))


if __name__ == "__main__":
    unittest.main()

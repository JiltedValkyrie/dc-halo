"""The INSERT DISC N state machine (src/disc_swap.c, docs/MAPS.md "Two discs"), the map table's disc numbers, and the wiring of the prompt."""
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
                want = sorted(["music.dat", "scene.bin"] + [m for m, d in build_map.MAPS.items() if d == disc])
                self.assertEqual(got, want, f"disc {disc}: the menu root and its five maps")
            self.assertTrue((Path(tmp) / "out/disc1/a10/bsp/a10a.dcb").exists() and (Path(tmp) / "out/disc2/d40/audio/x.bin").exists())
            self.assertEqual(made, {1: 2 + 5 + 1, 2: 2 + 5 + 1})   # the two root files + map.bin x5 + the one extra file
            with self.assertRaises(ValueError):   # nothing is overwritten
                stage_discs.stage(src, Path(tmp) / "out")
            self.assertEqual(sorted(p.name for p in (Path(tmp) / "out/disc1").iterdir()), sorted(["music.dat", "scene.bin", "a10", "a30", "a50", "b30", "b40"]))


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
            self.assertEqual(got, sorted(list(build_map.FIREFIGHT_HOST_FILES) + ["sfx/sfx_index.bin", "sfx/sfx_common.bin", "arenas.bin"]))   # OUTPOST M2: the host's contract pieces file (tools/assets/outpost_arenas/d40.bin) comes from the repo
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
        runtime = re.findall(r'\{\s*"([a-z0-9]+)",\s*"[^"]*",\s*(\d+),', self.text("src/map.c"))
        self.assertEqual({m: int(d) for m, d in runtime}, build_map.MAPS)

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
        self.assertIn("INSERT DISC %u", prompt)

    def test_unlock_hook(self):
        self.assertIn("int menu_map_unlocked(unsigned map) { (void)map; return 1; }", self.text("src/menu.c"))
        self.assertIn("menu_map_unlocked((unsigned)m->level)", self.text("src/menu.c"))


if __name__ == "__main__":
    unittest.main()

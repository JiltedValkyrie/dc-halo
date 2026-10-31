"""The load-order sort file of the disc build (tools/disc_sort.py, Makefile DISC_SORT; docs/archive/campaign/DISC_LOAD_PLAN.md D2)."""
import re
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import disc_sort as ds  # noqa: E402


def tree(base, names):
    for n in names:
        p = Path(base) / n
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(b"x")


TABLE = [("a10", ["a10a", "a10b"]), ("b30", ["b30a", "b30b"])]
NAMES = ["logo.argb", "music.dat", "fonts.pak", "extra_root.bin", "gallery_night.dcm", "scene.bin",
         "a10/map.bin", "a10/bsp/a10a.dcb", "a10/bsp/a10a.pl", "a10/bsp/a10b.dcb", "a10/models.pak", "a10/audio/s.bin", "a10/video/v.bin", "a10/odd.bin",
         "a10/bsp/zzz.dcb", "a10/sfx/sfx_play.bin", "a10/campaign/a10.dccp",
         "gallery.pak", "b30/map.bin", "b30/bsp/b30b.dcb", "b30/bsp/b30a.dcb", "b30/bitmaps.pak", "b30/tags.pak", "b30/audio/d.bin", "stray/file.bin"]


class Order(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        tree(self.tmp.name, NAMES)

    def tearDown(self):
        self.tmp.cleanup()

    def test_firefight_folder_is_laid_out_like_a_map(self):
        """disc 1's ffmaw (build_map.stage_firefight_host): after the maps, its start files, paks, sfx, then its audio; before the root streams."""
        import build_map
        self.assertEqual(ds.FIREFIGHT_FOLDERS, (build_map.FIREFIGHT_HOST_FOLDER, build_map.FIREFIGHT_FLOOD_FOLDER))
        self.assertEqual(ds.FIREFIGHT_BSPS, {build_map.FIREFIGHT_FLOOD_FOLDER: list(build_map.FIREFIGHT_FLOOD_BSPS)})
        tree(self.tmp.name, ["ffmaw/map.bin", "ffmaw/tagindex.bin", "ffmaw/models.pak", "ffmaw/sfx/sfx_common.bin", "ffmaw/audio/music.bin"])
        o = ds.order(self.tmp.name, TABLE)
        at = {p: i for i, p in enumerate(o)}
        self.assertEqual(len(o), len(NAMES) + 5)
        self.assertLess(at["/b30/audio/d.bin"], at["/ffmaw/map.bin"])
        self.assertLess(at["/ffmaw/map.bin"], at["/ffmaw/tagindex.bin"])
        self.assertLess(at["/ffmaw/tagindex.bin"], at["/ffmaw/models.pak"])
        self.assertLess(at["/ffmaw/models.pak"], at["/ffmaw/sfx/sfx_common.bin"])
        self.assertLess(at["/ffmaw/sfx/sfx_common.bin"], at["/ffmaw/audio/music.bin"])
        self.assertLess(at["/ffmaw/audio/music.bin"], at["/stray/file.bin"])
        self.assertLess(at["/ffmaw/audio/music.bin"], at["/music.dat"])

    def test_every_file_exactly_once(self):
        order = ds.order(self.tmp.name, TABLE)
        self.assertEqual(sorted(order), sorted("/" + n for n in NAMES))
        self.assertEqual(len(order), len(set(order)))

    def test_load_order(self):
        o = ds.order(self.tmp.name, TABLE)
        at = {p: i for i, p in enumerate(o)}
        self.assertLess(at["/logo.argb"], at["/a10/map.bin"])
        self.assertLess(at["/a10/map.bin"], at["/a10/campaign/a10.dccp"])
        self.assertLess(at["/a10/campaign/a10.dccp"], at["/a10/bsp/a10a.dcb"])
        self.assertLess(at["/a10/bsp/a10a.dcb"], at["/a10/bsp/a10a.pl"])
        self.assertLess(at["/a10/bsp/a10a.pl"], at["/a10/bsp/a10b.dcb"])     # scenario order, not alphabetical across extensions
        self.assertLess(at["/a10/bsp/a10b.dcb"], at["/a10/models.pak"])
        self.assertLess(at["/a10/models.pak"], at["/a10/sfx/sfx_play.bin"])
        self.assertLess(at["/a10/sfx/sfx_play.bin"], at["/a10/odd.bin"])     # unknown files after the known ones
        self.assertLess(at["/a10/odd.bin"], at["/a10/audio/s.bin"])          # streams last of the map
        self.assertLess(at["/a10/video/v.bin"], at["/b30/map.bin"])          # the next map follows the whole block
        self.assertLess(at["/b30/bsp/b30a.dcb"], at["/b30/bsp/b30b.dcb"])    # b30b listed first on disk, scenario order wins
        self.assertLess(at["/b30/tags.pak"], at["/b30/bitmaps.pak"])
        self.assertLess(at["/b30/bitmaps.pak"], at["/b30/audio/d.bin"])
        self.assertGreater(at["/music.dat"], at["/b30/audio/d.bin"])         # the root streams after the maps
        self.assertGreater(at["/gallery_night.dcm"], at["/b30/audio/d.bin"])
        self.assertGreater(at["/gallery.pak"], at["/b30/audio/d.bin"])       # DREAMCAST MAGIC's pak (25-30 MB per disc) after the maps too
        self.assertLess(at["/extra_root.bin"], at["/a10/map.bin"])           # other root files with the boot files

    def test_lines(self):
        lines = ds.sort_lines(self.tmp.name, TABLE)
        self.assertEqual(lines[0], "/1ST_READ.BIN 1000000001")
        rows = [l.rsplit(" ", 1) for l in lines]
        weights = [int(w) for _, w in rows]
        self.assertEqual(weights, sorted(weights, reverse=True), "weights fall in load order")
        self.assertEqual(len(set(weights)), len(weights), "one weight per file")
        self.assertLess(max(weights), 2 ** 31 - 1, "below the padding file's INT_MAX")
        paths = [p for p, _ in rows]
        self.assertEqual(len(paths), len(set(paths)))
        self.assertEqual(sorted(paths[1:]), sorted("/" + n for n in NAMES))

    def test_a_space_in_a_name_is_refused(self):
        tree(self.tmp.name, ["a10/bad name.bin"])
        with self.assertRaises(ValueError):
            ds.sort_lines(self.tmp.name, TABLE)


class Real(unittest.TestCase):
    def test_map_table_is_map_c(self):
        import build_map
        table = ds.map_table()
        self.assertEqual([m for m, _ in table], list(build_map.MAPS))
        self.assertTrue(all(bsps for _, bsps in table))
        self.assertEqual(dict(table)["a10"][0], "a10a")
        self.assertEqual(len(dict(table)["b40"]), 13)

    def test_staged_disc_is_listed_exactly_once(self):
        disc = ROOT / "assets_build" / "disc"
        if not (disc / "a10" / "map.bin").exists():
            self.skipTest("no staged disc")
        files = {"/" + p.relative_to(disc).as_posix() for p in disc.rglob("*") if p.is_file()}
        lines = ds.sort_lines(disc)
        paths = [l.rsplit(" ", 1)[0] for l in lines][1:]
        self.assertEqual(sorted(paths), sorted(files))
        self.assertEqual(len(paths), len(set(paths)))

    def test_makefile_wiring(self):
        text = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("DISC_SORT ?= 1", text)
        self.assertRegex(text, r"tools/disc_sort\.py\s+\"\$\(DISC_ASSETS\)\"\s+\"\$\(DISC_SORT_FILE\)\"")
        self.assertRegex(text, r"\$\(MKDCDISC\)\"\s+-e .*\$\(if \$\(DISC_SORT_ON\),-S \"\$\(DISC_SORT_FILE\)\"\)")
        self.assertIn("DISC_SORT_ON = $(filter-out 0,$(DISC_SORT))", text)


if __name__ == "__main__":
    unittest.main()

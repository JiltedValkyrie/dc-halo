"""The RAM degrade ladder (docs/archive/campaign/RAM_DEGRADE_LADDER.md): a map with vehicles never skips the Chief's body for a cushion, a tight BSP sheds our additions by data,
and one boot prints the free RAM of every load stage (LOADRAM rows)."""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import ram_ladder  # noqa: E402

CC = shutil.which(os.environ.get("CC", "gcc"))


@unittest.skipUnless(CC, "host compiler unavailable")
class RamPolicyHost(unittest.TestCase):
    def test_policy(self):
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "ram_policy_test"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", str(ROOT / "tests/ram_policy_test.c"), "-o", str(exe)], check=True,
                           capture_output=True, text=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout)
        self.assertIn(" 0 failures", run.stdout)

    def test_heap_probe(self):
        """RAM diet D0: src/heap_probe.h, the largest malloc block on the LOADRAM / HEAP / LOAD FAILED rows."""
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "heap_probe_test"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", str(ROOT / "tests/heap_probe_test.c"), "-o", str(exe)], check=True,
                           capture_output=True, text=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout)
        self.assertIn(" 0 failures", run.stdout)


class HeapFragRows(unittest.TestCase):
    """RAM diet D0: every heap row a boot log is read for also says the largest block (the sfx read, the mover and the render buffers need one piece)."""

    def test_rows(self):
        c = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn('"largest %lu KB, arena %lu KB, ordblks %lu, keepcost %lu KB"', c)
        self.assertIn("dbgio_disable();\n    const size_t largest=heap_probe_largest(4096,free_ram,heap_probe_fits,NULL);\n    dbgio_enable();", c)
        self.assertIn('printf("LOADRAM %lu KB free, arena free %lu KB, %s: %s | %s\\n"', c)
        self.assertIn('printf("HEAP after load: free %lu KB, arena free %lu KB, %s\\n"', c)
        self.assertEqual(c.count('heap_frag_row("load failed");'), 3)
        self.assertIn('heap_frag_row("menu buffers");', c)
        self.assertIn('heap_frag_row("vmu save");', c)


class PlayerBodySource(unittest.TestCase):
    """level.c: the body of a map with vehicles is the seated driver; only the render buffers are reserved there."""

    def setUp(self):
        self.c = (ROOT / "src/level.c").read_text(encoding="utf-8")
        start = self.c.index("static void player_body_load(")
        self.body = self.c[start:self.c.index("OpenCE structures.c sphere_intersects_cluster_portal", start)]

    def test_vehicle_map_has_no_cushion(self):
        self.assertIn("const int vehicle_map = vehicle_ready;", self.body)
        self.assertIn("player_body_reserve(vehicle_map, render_buffer_missing(), PLAYER_BODY_RAM_RESERVE)", self.body)
        self.assertIn("player_body_fits(vehicle_map, free_ram_largest, body_bytes, render_buffer_missing(), PLAYER_BODY_RAM_RESERVE)", self.body)
        self.assertNotRegex(self.body, r"render_buffer_bytes\(\)\s*\+\s*PLAYER_BODY_RAM_RESERVE", "the cushion is never added by hand again")
        self.assertNotRegex(self.body, r"sys_free_ram\(\)\s*<\s*body_bytes", "the decline goes through player_body_fits")

    def test_serial_rows(self):
        self.assertIn('printf("Player body: RAM %lu KB free (largest block %lu KB), needs', self.body)   # printed on success too: every number of the a30 report
        self.assertIn("VEHICLE MAP: the seated Chief will not be drawn", self.body)
        self.assertIn("loading_set_stage_hook(load_ram_row);", self.c)
        self.assertIn('printf("LOADRAM %lu KB free', self.c)
        loading = (ROOT / "src/loading.c").read_text(encoding="utf-8")
        self.assertRegex(loading, r"if\(stage_hook && strcmp\(current_stage,stage \? stage : T\(STR_LOADING_STAGE\)\)\) stage_hook\(")   # once per stage, before current_stage changes

    def test_the_seated_chief_needs_the_body(self):
        """why it must not be skipped: the seat draw and the seat clips read player_body."""
        self.assertRegex(self.c, r"if \(!vehicle_ready \|\| player_body < 0 \|\| !models\[player_body\]\.graph\) return;")
        self.assertRegex(self.c, r"c->model = \(uint16_t\)player_body; c->actor = -1; c->device = -1; c->scale = 1\.0f; c->seated = 1;")


class LadderData(unittest.TestCase):
    def write(self, text):
        handle = tempfile.NamedTemporaryFile("w", suffix=".json", delete=False, encoding="utf-8")
        handle.write(text)
        handle.close()
        self.addCleanup(lambda: Path(handle.name).unlink())
        return handle.name

    def test_validation(self):
        with self.assertRaises(ValueError):
            ram_ladder.load(self.write('{"version": 2, "maps": {}}'))
        with self.assertRaises(ValueError):
            ram_ladder.load(self.write('{"version": 1, "maps": {"a30": {"a30_a": ["death_body"]}}}'))   # not a step: the body is the driver
        with self.assertRaises(ValueError):
            ram_ladder.load(self.write('{"version": 1, "maps": {"a30": {"a30_a": ["light_grid", "light_grid"]}}}'))
        self.assertEqual(ram_ladder.load(self.write('{"version": 1, "maps": {}}')), {})

    def test_skipped_suffixes(self):
        manifest = {"a30": {"a30_a": ["light_grid"]}}
        self.assertEqual(ram_ladder.skipped_suffixes("a30", "a30_a", manifest), {".dcl"})
        self.assertEqual(ram_ladder.skipped_suffixes("a30", "a30_b", manifest), set())   # not listed: nothing degrades
        self.assertEqual(ram_ladder.skipped_suffixes("b40", "b40_a", manifest), set())

    def test_the_manifest_is_valid_and_names_real_bsps(self):
        manifest = ram_ladder.load()
        self.assertNotIn("a30", manifest, "a30 lighting is back: the lean body graph (convert_anims.py body_keep) freed the RAM the provisional light_grid steps made")
        for name, bsps in manifest.items():
            index = ROOT / "assets_build" / name / "bsp/bsp_index.json"
            if index.exists():
                for bsp in bsps:
                    self.assertIn(bsp, json.loads(index.read_text(encoding="utf-8")))

    def test_staging_and_floor_read_it(self):
        stage = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        self.assertIn("ram_ladder.skipped_suffixes(name, f.stem, ladder)", stage)
        floor = (ROOT / "tools/assets/campaign_floor.py").read_text(encoding="utf-8")
        self.assertIn('".dcl" not in ram_ladder.skipped_suffixes(name, bsp, ladder)', floor)

    @unittest.skipUnless((ROOT / "assets_build/a30/bsp/a30_a.dcl").exists(), "a30 not built")
    def test_floor_drops_the_light_grid_of_a_listed_bsp(self):
        import campaign_floor
        plain = campaign_floor.floors("a30")["a30_a"]
        self.assertEqual(plain["ladder"], [])
        self.assertGreater(plain["light_bytes"], 100000)
        real = ram_ladder.load
        ram_ladder.load = lambda path=None: {"a30": {"a30_a": ["light_grid"]}}   # the mechanism, with a step listed
        try:
            rows = campaign_floor.floors("a30")["a30_a"]
        finally:
            ram_ladder.load = real
        self.assertEqual(rows["ladder"], ["light_grid"])
        self.assertEqual(rows["light_bytes"], 0)
        self.assertEqual(rows["floor"], plain["floor"] - plain["light_bytes"])
        self.assertGreater(ram_ladder.freed_bytes(ROOT / "assets_build/a30", "a30", "a30_a", {"a30": {"a30_a": ["light_grid"]}}), 100000)


if __name__ == "__main__":
    unittest.main()

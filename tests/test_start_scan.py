"""K2-C4: a body put down beside placed scenery on OpenCE's mover (tests/start_scan_test.c): the a30_b "boulder 209" shove-through, found and explained.

The finding (docs/PERF_NOTES.md "K2-C4"): near (-421.8, 189.0, 66.8) of a30_b a start 0.28 wu from scenery placement 209 was shoved 2.4 wu in its first walking step, ended 0.2 wu below the
floor and fell through the terrain. Placement 209 is NOT a boulder: its render model (tag 80) is scenery\\trees\\tree_pine, and the start is INSIDE the pine's solid hull (its trunk and
the flare above it), more than the 0.8 wu OpenCE's own repair (biped_fix_position: 18 fudge vectors x collision_fix_pill) can move a body. An illegal start: the features cannot push a body
out of a hull (a polygon's slab covers its front side only), the clip planes of collision_move_point disagree (the floor's offset plane is above the hull's lowered ceiling plane) and their
intersection is a point 2 wu away at the floor's bottom. OpenCE's compiled collision_move_pill does the same on such input (tests/test_bipmove.py
test_start_inside_a_feature_equals_compiled_opence). What the port can and now does: make every start OpenCE could make legal legal (the whole biped_fix_position loop in
actor_mover.c pill_repair, the props' solid in the gate and in lift_out_of_solid), count the ones it cannot (amove_total_repair_failed), and keep every LEGAL start (free pill, centre and head
sphere outside every hull) off the shove-through class: zero in this scan.

Needs assets_build/<map> (bsp/*.dcc / .dcm, campaign/objcoll.pak / objfeat.pak, placements.json) and host gcc; every case skips without them."""
import json
import math
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
from opence_path import UNAVAILABLE, opence_source  # noqa: E402

OPENCE = opence_source()   # None: OPENCE_SOURCE unset or missing
# every BSP of the four maps that have an objfeat.pak and scenery rows
LEGAL_CASES = (("a10", "a10a"), ("a10", "a10b"), ("a10", "a10c"), ("a10", "a10d"), ("a10", "a10e"), ("a10", "a10f"), ("a10", "a10g"), ("a10", "x10hangar"), ("a30", "a30_a"), ("a30", "a30_b"),
               ("a50", "a50_exterior"), ("a50", "a50_hangar"), ("a50", "a50_muster"), ("b30", "b30a"), ("b30", "b30b"))
OVERLAP_CASES = (("a30", "a30_a"), ("a30", "a30_b"), ("a50", "a50_hangar"), ("a10", "a10b"))


def compiler():
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc and os.name == "nt" and Path("C:/msys64/mingw64/bin/gcc.exe").exists():
        cc = "C:/msys64/mingw64/bin/gcc.exe"
    if not cc:
        raise unittest.SkipTest("host C compiler missing")
    return cc


class StartScan(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = compiler()
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.tmp.name) / ("start_scan_test.exe" if os.name == "nt" else "start_scan_test")
        cls.env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Ithird_party/SH4DER-PVR/third_party/sh4zam/include", "-Dmemalign(a,n)=malloc(n)", "tests/start_scan_test.c", "src/actor_mover.c",
                        "src/bipmove.c", "src/objcoll.c", "src/collision.c", "-lm", "-o", str(cls.exe)], cwd=ROOT, env=cls.env, check=True)
        cls.cache = {}

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def files(self, map_name, bsp):
        root = ROOT / "assets_build" / map_name
        need = [root / "bsp" / f"{bsp}.dcc", root / "bsp" / f"{bsp}.dcm", root / "campaign/objcoll.pak", root / "campaign/objfeat.pak", root / "placements.json"]
        if not all(p.exists() for p in need):
            self.skipTest(f"{map_name}/{bsp} not built")
        rows = json.loads((root / "placements.json").read_text())
        scenery = Path(self.tmp.name) / f"{bsp}.txt"
        if not scenery.exists():   # the placement index is the row index: the harness reports it and the reviewer's "209" is one
            # where the game puts it: the bake writes pos + the editor offset and yaw + the yaw offset (convert_placements.py; F-REC-B13 moved a10 scenery:92 and :101)
            scenery.write_text("".join("%d %f %f %f %f %f %f %d\n" % (e["model_tag"], *(q + o for q, o in zip(e["pos"], e.get("pl_offset") or (0.0, 0.0, 0.0))), e["rot"][0] + math.radians(e.get("pl_yaw_offset") or 0), *e["rot"][1:], i) for i, e in enumerate(rows)
                                       if bsp in e["bsps"] and e["model_tag"] is not None and not e.get("pl_disabled") and e["kind_id"] in (0, 6, 7)))
        return need[:4], scenery

    def run_exe(self, map_name, bsp, *args):
        (dcc, dcm, pak, feat), scenery = self.files(map_name, bsp)
        run = subprocess.run([str(self.exe), str(dcc), str(dcm), str(pak), str(feat), str(scenery), *map(str, args)], cwd=ROOT, env=self.env, capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        return run.stdout

    @staticmethod
    def numbers(out):
        got = {}
        for key, value in re.findall(r"([a-z_]+) (-?\d+(?:\.\d+)?)", "\n".join(l for l in out.splitlines() if not l.startswith(("BAD", "MODEL")))):
            got[key] = float(value)
        return got

    def scan(self, cases, family, per, frames, *dist):
        def one(case):
            try:
                return case, self.numbers(self.run_exe(*case, "scan", family, per, frames, *dist)), None
            except unittest.SkipTest as e:
                return case, None, e
        with ThreadPoolExecutor(min(8, len(cases))) as pool:
            return list(pool.map(one, cases))

    def test_legal_starts_are_never_shoved_or_buried(self):
        """The threshold is zero: a start whose pill is free (centre and head sphere outside every hull and the structure, no feature overlap over 3 mm), 0.1 - 1.0 wu from a prop's hull on a
        floor, walked 8 headings by the player and by a marine row actor, never moves a body over 0.8 wu in one frame and never ends with the centre inside the ground or a hull."""
        total = 0
        ran = 0
        for case, n, skipped in self.scan(LEGAL_CASES, "legal", 12, 40):
            if skipped:
                continue
            ran += 1
            total += int(n["starts"])
            self.assertEqual((n["player_shove"], n["player_embedded"], n["actor_shove"], n["actor_embedded"]), (0, 0, 0, 0), f"{case}: {n}")
        if not ran:
            self.skipTest("no built map with an objfeat.pak")
        self.assertGreater(total, 2500, f"the legal scan found {total} starts (vacuous)")

    def test_legal_starts_sunk_into_the_floor_like_the_spawn_rows_are_lifted(self):
        """The compiled spawn rows put the feet 0.15 - 0.3 wu under the floor (docs/PERF_NOTES.md K1b item 3). The same legal spots with the body 0.2 wu under its rest height: lift_out_of_solid /
        pill_repair put it on the floor (props' solid included now) and nothing shoves or buries it."""
        total = 0
        ran = 0
        for case, n, skipped in self.scan(LEGAL_CASES, "legal", 6, 30, 0.1, 1.0, 0.2):
            if skipped:
                continue
            ran += 1
            total += int(n["starts"])
            self.assertEqual((n["player_shove"], n["player_embedded"], n["actor_shove"], n["actor_embedded"]), (0, 0, 0, 0), f"{case}: {n}")
        if not ran:
            self.skipTest("no built map with an objfeat.pak")
        self.assertGreater(total, 1200)

    def test_overlapping_starts_are_repaired_or_counted(self):
        """The pill overlaps a feature (centre free). Before K2-C4 the repair was one collision_fix_pill call at the spot and its answer was taken unchecked: 2.3 - 5.6% of these starts walked
        into a shove or a burial on these BSPs; with biped_fix_position's loop and its check (pill_repair) it is under 2%, and the starts the loop cannot make free are counted."""
        ran = 0
        for case, n, skipped in self.scan(OVERLAP_CASES, "overlap", 12, 40, 0.02, 1.0):
            if skipped:
                continue
            ran += 1
            # a50_hangar: 84 overlap starts since the 2026-11-15 01:15 a50 rebake (the same with and without the #375 collision change; 1 bad of 84, inside the 2 % below); Lead re-pin
            if case == ("a50", "a50_hangar"):
                self.assertGreaterEqual(n["starts"], 84, f"{case}: {n}")
            else:
                self.assertGreater(n["starts"], 100, f"{case}: {n}")
            bad = n["unfixable_bad"] + n["fixable_bad"]
            self.assertLessEqual(bad, 0.02 * n["starts"], f"{case}: {bad} of {n['starts']} starts shoved or buried: {n}")
            self.assertLessEqual(n["unfixable_starts"], 0.03 * n["starts"], f"{case}: {n}")
        if not ran:
            self.skipTest("no built map with an objfeat.pak")

    def test_starts_inside_a_hull_are_counted_when_nothing_within_reach_is_free(self):
        """A centre inside a prop's hull (the reviewer's case). OpenCE's biped_fix_position reaches 0.8 wu (0.4 fudge + 0.4 collision_fix_pill) and returns FALSE past it; the port has no other anchor
        to try (players.c:2096), so it leaves the body and counts it (amove_total_repair_failed). What the loop can free walks like a legal start: at most 3% of the repaired ones are bad."""
        (case, n, skipped), = self.scan((("a30", "a30_b"),), "inside", 12, 40, 0.02, 1.0)
        if skipped:
            self.skipTest(str(skipped))
        self.assertGreater(n["starts"], 500, n)
        self.assertGreater(n["unfixable_starts"], 0.05 * n["starts"], f"the deep ones are not repairable and must be counted: {n}")
        repaired = n["starts"] - n["unfixable_starts"]
        self.assertLessEqual(n["fixable_bad"], 0.03 * repaired, n)

    def test_the_reviewers_start_is_inside_the_pine_and_unfixable(self):
        """a30_b (-421.8, 189.0, 66.99) heading any: scenery placement 209 (render model tag 80 = scenery\\trees\\tree_pine, NOT a boulder) holds the sphere centre inside its hull, the repair finds
        nothing free within 0.8 wu and counts it; the legal starts on rings 1.8 - 2.6 wu around the same tree walk fine (the report said they do)."""
        models = ROOT / "assets_build/a30/models.json"
        if not models.exists():
            self.skipTest("a30 not built")
        tag80 = next(m for m in json.loads(models.read_text()) if m["tag"] == 80)
        self.assertIn("tree_pine", tag80["name"])
        rows = json.loads((ROOT / "assets_build/a30/placements.json").read_text())
        self.assertEqual(rows[209]["model_tag"], 80)
        out = self.run_exe("a30", "a30_b", "repro", -421.8, 189.0, 66.99, 209, 1.8, 2.6)
        got = self.numbers(out)
        self.assertEqual(got["objects_solid"], 1)
        self.assertEqual(got["structure_solid"], 0)
        self.assertLess(got["start_to_origin"], 0.3)
        self.assertGreaterEqual(got["repro_repair_failed"], 1, out)       # nothing free within OpenCE's reach: counted
        self.assertGreater(got["ring_starts"], 20, out)
        self.assertEqual(got["ring_bad"], 0, out)


class FidelityChecks(unittest.TestCase):
    """The fudge vectors and the loop are OpenCE's (bipeds.c:555 fudge_vectors, :1115 biped_fix_position)."""

    def test_fudge_vector_table_is_opence_first_18(self):
        if OPENCE is None or not (OPENCE / "units/bipeds.c").exists():
            self.skipTest(UNAVAILABLE)
        src = OPENCE / "units/bipeds.c"
        ours = (ROOT / "src/actor_mover.c").read_text(encoding="utf-8", errors="replace")
        theirs = src.read_text(encoding="utf-8", errors="replace")
        def numbers(text):
            return [float(x.rstrip("f")) for x in re.findall(r"-?\d+\.\d*f?", text)]
        block = theirs[theirs.index("fudge_vectors[27]"):]
        want = numbers(block[:block.index("};")])
        mine = ours[ours.index("fudge_vectors[18][3]"):]
        got = numbers(mine[:mine.index("};")])
        self.assertEqual(len(want), 81)
        self.assertEqual(got, want[:54])
        self.assertIn("biped_fix_position", ours)
        # the factor and the distance: maximum_radius_fudge_factor 2.0 * pill_width (players.c:2085 passes 2.f with use_radius_as_multiplier) and collision_fix_pill at pill_width * 2 (:1271)
        self.assertIn("shz_fmaf(2.0f * r, fudge_vectors[i][0], base[0])", ours)
        self.assertIn("bipmove_fix_pill(M.bsp, at, 2.0f * r, height, r, fixed)", ours)


if __name__ == "__main__":
    unittest.main()

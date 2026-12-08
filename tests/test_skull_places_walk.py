"""GitHub #474 (a10 skull cannot be picked up), #331, #473: every skull place against the baked collision, and the gates of the take path.
Host walk: tests/skull_walk_test.c loads each place's BSP collision (assets_build/<map>/bsp/<bsp>.dcc), checks the place is in open space, and that a standing and a crouched player can stand on
floor with the body centre within SKULL_TAKE_REACH (1.0 wu) of it and see it (gameplay_nearest_skull's rules, level.c). Where a walk seed is known a flood over the collision proves a walkable path
to the place (doors, lifts and scripts are not modelled: the places without a seed are geometry-only). The source pins keep the take path's gates (armed, cutscene, vehicle) and the carry /
HEAD START / ALL SKULLS paths from drifting. Tests skip when assets_build is absent.
Run:  PATH="/c/Program Files/Python312:/c/msys64/mingw64/bin:$PATH" python -m unittest tests.test_skull_places_walk"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "assets_build"
# place row (header order) -> collision BSP and an optional walk seed (feet, a floor the player walks on in that BSP) and flood radius (wu)
PLACES = [
    ("b30", 0, "b30b", None),
    ("d40", 1, "d40b", None),    # the pit is not walkable by the static collision (F-SKULL-PLACES-GBP-PINATA): geometry only
    ("a10", 2, "a10a", (-55.43, 0.80, 0.20, 12.0)),
    ("a30", 3, "a30_a", (31.65, -103.46, 58.91, 70.0)),
    ("a30", 4, "a30_a", None),   # the flood from the first seed does not reach it (a door / path not in the static collision): geometry only
    ("b30", 5, "b30a", (-66.71, 17.96, 1.22, 90.0)),
    ("c40", 6, "c40_c", (362.69, -712.74, 74.03, 70.0)),
]
_TMP = None
_EXE = None


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


def exe():
    global _TMP, _EXE
    if _EXE is None:
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            raise unittest.SkipTest("no C compiler")
        _TMP = tempfile.mkdtemp(prefix="skull_walk_")
        out = str(Path(_TMP) / "skull_walk_test.exe")
        cmd = [cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"),
               "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/kosmaths/include"), "-ffp-contract=off",
               str(ROOT / "tests/skull_walk_test.c"), str(ROOT / "src/collision.c"), str(ROOT / "src/bipmove.c"), "-lm", "-o", out]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode:
            raise AssertionError("skull_walk_test.c does not build:\n" + r.stdout + r.stderr)
        _EXE = out
    return _EXE


def tearDownModule():
    global _TMP, _EXE
    if _TMP:
        shutil.rmtree(_TMP, ignore_errors=True)
    _TMP, _EXE = None, None


def header_places():
    rows = re.findall(r'\{ "(\w+)", (\d+), (\d+), \{ 0, 0 \}, \{ ([-\d.]+)f, ([-\d.]+)f, ([-\d.]+)f \} \}', read("src/skull_places.h"))
    return [(m, int(s), int(b), (float(x), float(y), float(z))) for m, s, b, x, y, z in rows]


def walk(map_, bsp, pos, seed):
    dcc = BUILD / map_ / "bsp" / (bsp + ".dcc")
    if not dcc.is_file():
        raise unittest.SkipTest("assets_build/%s/bsp/%s.dcc absent" % (map_, bsp))
    args = [exe(), str(dcc)] + ["%.4f" % v for v in pos]
    if seed:
        args += ["%.4f" % v for v in seed]
    r = subprocess.run(args, capture_output=True, text=True)
    if r.returncode:
        raise AssertionError("skull_walk_test %s failed (%d): %s" % (bsp, r.returncode, r.stderr))
    out = r.stdout.split("\n")
    m = re.match(r"REACH standing (\d+) sight (\d+) crouched (\d+) sight (\d+)", out[1])
    return out[0], [int(v) for v in m.groups()], (int(out[2].split()[1]) if seed else None)


class SkullPlacesWalk(unittest.TestCase):
    def test_the_table_is_the_audited_one(self):
        rows = header_places()
        self.assertEqual(len(rows), len(PLACES), "a skull place was added or removed: add it to PLACES here (and say how a player reaches it)")
        for (m, s, b, _), (pm, ps, _, _) in zip(rows, PLACES):
            self.assertEqual((m, s), (pm, ps))

    def test_every_place_is_in_open_space_and_in_take_reach_of_floor(self):
        for (m, s, _, pos), (_, _, bsp, seed) in zip(header_places(), PLACES):
            with self.subTest(map=m, skull=s, bsp=bsp):
                leaf, (st, st_sight, cr, cr_sight), _ = walk(m, bsp, pos, None)
                self.assertEqual(leaf, "OPEN", "the place is inside solid geometry")
                self.assertGreater(st_sight, 0, "no standing spot with the body centre within 1.0 wu that sees the place (above reach or behind a wall)")
                self.assertGreater(cr_sight, 0, "no crouched spot within reach that sees the place")
                self.assertGreaterEqual(st_sight, 20, "the take disc is a few cells: a player has to hit it exactly")

    def test_every_place_with_a_seed_is_walkable_to(self):
        for (m, s, _, pos), (_, _, bsp, seed) in zip(header_places(), PLACES):
            if not seed:
                continue
            with self.subTest(map=m, skull=s, bsp=bsp):
                _, _, flood = walk(m, bsp, pos, seed)
                self.assertGreater(flood, 0, "the walk flood from the seed never gets the body centre within 1.0 wu of the place")


class SkullTakePathPins(unittest.TestCase):
    def level(self):
        return read("src/level.c")

    def offer_body(self):
        lv = self.level()
        i = lv.index("static int skull_take_offer(const float feet[3]) {")
        return lv[i:i + 1200]

    def test_take_offer_gates(self):
        body = self.offer_body()
        for gate in ("skull_world_ok()", "gameplay.player.dead", "cinematic_on", "player_vehicle>=0"):
            self.assertIn(gate, body.split("\n")[1])
        self.assertIn("SKULL_TAKE_REACH", self.level())
        self.assertIn("gameplay_nearest_skull(&gameplay,feet,SKULL_TAKE_REACH,&combat_world)", self.level())

    def test_a10_unarmed_player_can_take_a_skull(self):
        """GitHub #474: a10a is the cryo BSP before the pistol (campaign_armed 0): skull_take_offer returns 0 and the action button is read only inside the armed block, so a skull
        placed in the cryo deck could never be taken. Fixed in a6737ee4: no campaign_armed gate in the offer, and the action button is read while unarmed too (pinned here)."""
        self.assertNotIn("!campaign_armed", self.offer_body().split("\n")[1])
        # the prompt while unarmed: the action button's hold reaches reload_hold outside the armed weapon block
        lv = self.level()
        self.assertIn("            if(campaign_mode && !campaign_armed)   /* #474", lv)
        self.assertIn("                (void)reload_command(((co.held >> ACT_RELOAD) & 1) && !gthrow_busy(&player_throw) && vehicle_offer.result<VEH_ACT_ENTER_VEHICLE && control_offer<0 && !control_latch, dt);\n            update_weapon_swap(feet);", lv)

    def test_carry_and_head_start_and_all_skulls_paths(self):
        lv = self.level()
        self.assertIn("static inline int skull_all_on(void) { return skull_all_opt && menu_dev_image && skull_world_ok(); }", lv)   # dev images only
        self.assertIn("static inline int skull_head_start(void) { return skull_world_ok() && (profile_head_start_on() || skull_all_on()); }", lv)
        self.assertIn('if(skull_head_start()) { skull_held=(uint8_t)(SKULL_BOOM+1u);skull_carry_map=(int8_t)map_current();', lv)   # HEAD START: Boom in hand every level
        self.assertIn("if(!campaign_mode || (int)skull_carry_map!=(int)map_current()) { skull_held=0;skull_two=0; }", lv)   # another map puts it back
        self.assertIn("skull_held=checkpoint.skull_held;", lv)   # a death revert gives it back
        self.assertIn("skull_carry_map = (int8_t)map_current();", lv)   # a take records the map


if __name__ == "__main__":
    unittest.main()

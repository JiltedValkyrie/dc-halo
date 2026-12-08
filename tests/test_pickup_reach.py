"""Pickup reach (her ask 2026-10-29, Halo: DCE DEPARTURE): campaign pickups (.pl kinds 3 / 4: weapons, ammo, health, grenades) are drawn to
PICKUP_REACH_SCALE x the MODEL_FAR of the menu's own DRAW DISTANCE, at most PICKUP_REACH_CAP; DYNAMIC (S2 and its floors, the underground hold) moves
only model_far and cannot pull the pickups under that (nor the half reach outside every cluster, lone_far). Source pins, the real level.c functions
compiled on the host and run over every static x live DRAW DISTANCE percent, and the player docs' metres pinned to that output."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"
DOCS = ROOT / "docs"
WU_M = 3.048


def read(name):
    return (SRC / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


LEVEL = read("level.c")


def body(sig):
    start = LEVEL.index(sig)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


def define(text, name):
    return float(re.search(r"#define %s ([0-9.]+)f" % name, text).group(1))


def function(name):
    """the definition in level.c: signature line ending in `{`, up to the closing brace in column 0 (as test_object_distance.py)"""
    return re.search(rf"^static [^\n(]*\b{name}\([^\n]*\)\s*\{{[^\n]*\n.*?^\}}", LEVEL, re.S | re.M).group()


SCALE = define(LEVEL, "PICKUP_REACH_SCALE")
CAP = define(LEVEL, "PICKUP_REACH_CAP")
DYN = read("dyndist.h")
DYN_START, DYN_FLOOR, DYN_VEH_FLOOR = (define(DYN, n) for n in ("DYN_START_PCT", "DYN_FLOOR_PCT", "DYN_VEHICLE_FLOOR_PCT"))

HARNESS = r"""
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>
typedef struct { int kind; } placement_t;
static float model_far, pickup_far_static;
#define MODEL_FAR model_far
"""

MAIN = r"""
int main(void) {   /* static (the menu's DRAW DISTANCE, as video_apply_options) x live (dd_frame) percent */
    for (int s = 30; s <= 100; s += 5)
        for (int l = 30; l <= 100; l += 5) {
            placement_t pick = {4}, kit = {3}, door = {5};
            pickup_far_static = MODEL_FAR_BASE * (float)s * 0.01f;
            model_far = MODEL_FAR_BASE * (float)l * 0.01f;
            printf("%d %d %.4f %.4f %.4f %.4f\n", s, l, (double)pickup_reach(), (double)lone_far(&pick), (double)lone_far(&kit), (double)lone_far(&door));
        }
    return 0;
}
"""

_TABLE = []


def table(case):
    """{(static %, live %): (pickup_reach, lone_far weapon, lone_far equipment, lone_far door)} from the real level.c code"""
    if not _TABLE:
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            case.skipTest("host C compiler unavailable")
        defines = "\n".join(re.search(rf"^#define {n} .*$", LEVEL, re.M).group() for n in ("MODEL_FAR_BASE", "PICKUP_REACH_SCALE", "PICKUP_REACH_CAP"))
        source = HARNESS + defines + "\n" + function("pickup_reach") + "\n" + function("lone_far") + "\n" + MAIN
        with tempfile.TemporaryDirectory() as folder:
            c = Path(folder) / "pickup_reach.c"
            exe = Path(folder) / "pickup_reach.exe"
            c.write_text(source)
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(c), "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout
        rows = {}
        for row in out.strip().splitlines():
            s, l, *vals = row.split()
            rows[(int(s), int(l))] = tuple(float(v) for v in vals)
        _TABLE.append(rows)
    return _TABLE[0]


def preset_percents():
    """QUALITY's DRAW DISTANCE per preset in percent (menu.h); Balanced's DYNAMIC counts its start (video_apply_options)"""
    menu_h = read("menu.h")
    pct = {name: int(re.search(r"#define VIDEO_DRAW_%s VIDEO_DRAW_INDEX\((\d+)\)" % name, menu_h).group(1)) for name in ("PERFORMANCE", "FIDELITY", "XTREME")}
    assert "#define VIDEO_DRAW_DEFAULT VIDEO_DRAW_DYNAMIC" in menu_h
    pct["BALANCED"] = int(DYN_START)
    return pct


class PickupReachTests(unittest.TestCase):
    def test_constants(self):
        self.assertEqual(SCALE, 2.0)
        self.assertEqual(CAP, 50.0)

    def test_rule_source(self):
        self.assertIn("return shz_fminf(PICKUP_REACH_CAP, PICKUP_REACH_SCALE * shz_fmaxf(pickup_far_static, MODEL_FAR));", body("static float pickup_reach(void) {"))
        rule = body("static float object_reach_rule(")
        self.assertIn("if (pl->kind <= 4) return pickup_reach();", rule)   # inside the kinds 3..7 branch
        apply = body("static void video_apply_options(const video_t *video) {")
        i = apply.index("model_far = MODEL_FAR_BASE * draw_scale;")
        self.assertIn("pickup_far_static = model_far;", apply[i:i + 200])   # set from the menu's value, before any DYNAMIC frame
        self.assertNotIn("pickup_far_static", body("static void dd_frame(void) {"))   # the controller never writes it
        draw = function("draw_models")
        self.assertIn("const float lone = lone_far(pl);", draw)              # outside every cluster: the same static floor
        self.assertIn("!ff_lowest_tier(pl) && dist2 > lone * lone", draw)
        self.assertNotIn("MODEL_FAR * 0.5f", draw)

    def test_static_steps_double_and_cap(self):
        tab = table(self)
        for s in range(30, 101, 5):
            r = tab[(s, s)][0]
            self.assertAlmostEqual(r, min(50.0, 2.0 * 15.0 * s / 100.0), places=3)
            self.assertLessEqual(r, 50.0)
        self.assertAlmostEqual(tab[(30, 30)][0], 9.0, places=3)
        self.assertAlmostEqual(tab[(90, 90)][0], 27.0, places=3)
        self.assertAlmostEqual(tab[(100, 100)][0], 30.0, places=3)

    def test_dynamic_cannot_shrink(self):
        tab = table(self)
        for s in range(30, 101, 5):
            for live in range(30, 101, 5):
                r, lone_w, lone_e, lone_door = tab[(s, live)]
                self.assertAlmostEqual(r, min(50.0, 2.0 * 15.0 * max(s, live) / 100.0), places=3)   # a DYNAMIC rise still adds
                self.assertGreaterEqual(r + 1e-4, tab[(s, s)][0])                                       # a DYNAMIC drop never takes
                # outside every cluster: half MODEL_FAR; pickups (weapon, equipment) never under half the menu's, a door follows the live value
                self.assertAlmostEqual(lone_w, 0.5 * 15.0 * max(s, live) / 100.0, places=3)
                self.assertAlmostEqual(lone_e, lone_w, places=4)
                self.assertAlmostEqual(lone_door, 0.5 * 15.0 * live / 100.0, places=3)
        self.assertGreater(DYN_VEH_FLOOR, DYN_FLOOR)
        self.assertEqual((DYN_START, DYN_FLOOR), (90.0, 30.0))

    def test_far_clip(self):
        # map_far >= 90 (export_map_info.py); the clip fog starts at (ATMOFOG_CLIP_OPAQUE - ATMOFOG_CLIP_FADE) x clip and is opaque at ATMOFOG_CLIP_OPAQUE x clip.
        self.assertIn("min(max(far, 90.0), 400.0)", (ROOT / "tools" / "assets" / "export_map_info.py").read_text(encoding="utf-8"))
        fog = read("atmofog.h")
        opaque, fade = define(fog, "ATMOFOG_CLIP_OPAQUE"), define(fog, "ATMOFOG_CLIP_FADE")
        tab = table(self)
        for s in range(30, 101, 5):   # a fixed step: the clip moves with the reach; the reach ends before the fog starts
            self.assertLess(tab[(s, s)][0], 90.0 * s / 100.0 * (opaque - fade))
        # DYNAMIC at its floor: the reach (its 90% start) runs to the clip and the fog is opaque short of it (level.c comment; the docs say the fog may thin)
        r = tab[(int(DYN_START), int(DYN_FLOOR))][0]
        clip = 90.0 * DYN_FLOOR / 100.0
        self.assertLessEqual(r, clip + 1e-4)
        self.assertGreater(r, clip * opaque)

    def test_docs_match_the_c(self):
        """GAME_GUIDE (Object distance row) and CONTROLS.md give the metres the real pickup_reach yields for every QUALITY preset and the 100% step"""
        tab = table(self)
        guide = (DOCS / "GAME_GUIDE.md").read_text(encoding="utf-8")
        row = max((line for line in guide.splitlines() if line.startswith("| Object distance |")), key=len)   # the Video settings row, not the preset table's
        controls = next(line for line in (DOCS / "CONTROLS.md").read_text(encoding="utf-8").splitlines() if line.startswith("- **Object distance**"))
        per_unit = round(tab[(100, 100)][0] * WU_M)   # metres x draw distance
        self.assertIn("weapons and equipment lying in the level draw to %d m x draw distance" % per_unit, row)
        self.assertIn("%d m x draw distance" % per_unit, controls)
        for preset, pct in list(preset_percents().items()) + [("100%", 100)]:
            want = "%d m at %d%%" % (round(tab[(pct, pct)][0] * WU_M), pct)
            self.assertIn(want, row, preset)
            self.assertIn(want, controls, preset)
        for text in (row, controls):
            self.assertIn("fog may thin", text)
            self.assertIn("never draw them shorter", text)
        self.assertNotIn("7.5 / 9 / 11.25 / 13.5", controls)
        self.assertNotIn("14 m at 30%", row)


if __name__ == "__main__":
    unittest.main()

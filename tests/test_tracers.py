"""Campaign bullet tracers (FEATURE_GAPS #172, F-BULLET-TRACERS): every Nth hitscan round leaves a faint tracer.

OpenCE items/weapons.c:2574-2586 (rounds_between_tracers, the tag's `projectiles between contrails`); src/bullet_tracer.h is the cadence and the fade;
level.c fire_player_shot counts the rounds and draw_projectiles draws the tracer (4 vertices, additive, the existing streak path). Visual only.
Run: python -m unittest tests.test_tracers"""
import importlib.util
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
sys.path.insert(0, str(ROOT / "tools/assets"))
import export_weapons as ex  # noqa: E402

A30_WEAPONS = ROOT / "assets_build/a30/weapons.bin"
WPN_RIFLE = 1


def level_src():
    return (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body_of(src, head, end="\n}\n"):
    body = src[src.index(head):]
    return body[:body.index(end)]


class Host(unittest.TestCase):
    @unittest.skipUnless(CC, "no host compiler")
    def test_cadence_and_fade(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            str(ROOT / "tests/bullet_tracer_test.c"), "-lm", "-o", str(exe)], check=True)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(0, r.returncode, r.stdout)
            self.assertIn("bullet_tracer ok", r.stdout)


class Wiring(unittest.TestCase):
    def test_fire_counts_every_hitscan_round_and_draws_the_tracer_rounds(self):
        body = body_of(level_src(), "static void fire_player_shot(const float aim[3], const float *origin_in, const float *muzzle) {", "\n}\n")
        self.assertIn("static unsigned tracer_round_seq[WPN_TYPES][2];", level_src())
        self.assertIn("const int tracer_round=weapon_tracers_known() && bullet_tracer_round(&tracer_round_seq[weapon.kind][weapon.last_trigger&1u], t->rounds_between_tracers, t->rof_final);", body)
        # the count happens before the contrail gate, so a round with no streak still counts (OpenCE: the counter is per trigger, not per streak)
        self.assertLess(body.index("bullet_tracer_round("), body.index("if(pd && (pd->contrail_tag!=WPN_NONE || firefight_mode))"))
        # the campaign: only the tracer rounds; FIREFIGHT keeps its own tracer, the sniper its own trail
        self.assertIn("else if(tracer_round) add_bullet_tracer(start,end);", body)
        self.assertIn("if(weapon.kind == WPN_SNIPER) add_sniper_trail(start,end);", body)
        self.assertIn("else if(firefight_mode) add_tracer(start,end,FFB_TRACER_LIFE,FFB_TRACER_SIZE,FFB_FRIEND_RGB);", body)
        self.assertNotIn("add_tracer(start,end,0.07f,0.012f,0xffffe0a0u);", body)

    def test_faint_tracer_is_one_streak_quad_fading(self):
        src = level_src()
        draw = body_of(src, "static void draw_projectiles(void) {", "\n}\n")
        faint = body_of(draw, "        if (t->faint) {", "            continue;\n        }\n")
        self.assertIn("bullet_tracer_scale(t->age, t->life)", faint)
        self.assertIn("draw_streak(t->sheet, 1, t->b, from, t->size,", faint)   # the existing additive streak, hit (b) to the withdrawing muzzle end (v2)
        self.assertIn("shz_vec3_lerp(a, hit, bullet_tracer_retreat(t->age, t->life))", faint)
        # the streak quad is 4 vertices (emit_streak_quad) and is gated by draw_streak's reserve (verts_left) and sheet check
        quad = body_of(src, "static void emit_streak_quad(", "\n}\n")
        self.assertIn("emit_quad4(sheet, add, px, py, vi, argb, argb, 0.0f);", quad)   # #177: the shared 4-vertex loop
        quad4 = body_of(src, "static void emit_quad4(", "\n}\n")
        self.assertIn("for (int k = 0; k < 4; k++) {", quad4)
        self.assertIn("verts_left = verts_left > 4 ? verts_left - 4 : 0;", quad4)
        dstreak = body_of(src, "static void draw_streak(", "\n}\n")
        self.assertIn("if (verts_left <= 12 || !fx_sheet_ready(sheet)) return;", dstreak)
        self.assertNotIn("gameplay", faint)
        self.assertIn("streak_min_px = BT_MIN_PX;", faint)   # #193: its own floor, restored after
        self.assertIn("streak_min_px = old_min;", faint)
        self.assertNotIn("damage", faint)

    def test_add_bullet_tracer_touches_only_the_tracer_pool(self):
        src = level_src()
        add = body_of(src, "static void add_bullet_tracer(const float a[3], const float b[3]) {", "\n}\n")
        self.assertIn("add_tracer(a, b, BT_LIFE_S, BT_SIZE_WU, BT_RGB);", add)
        self.assertIn(".faint = 1;", add)
        self.assertNotIn("gameplay", add)
        self.assertNotIn("weapon.", add)
        self.assertIn("t->faint = 0;", body_of(src, "static void add_tracer(", "\n}\n"))

    def test_no_new_texture_or_fill_budget(self):
        header = (ROOT / "src/bullet_tracer.h").read_text(encoding="utf-8")
        self.assertNotIn("bitm", header.lower())
        self.assertNotIn("malloc", header)
        src = level_src()
        self.assertIn("#define MAX_TRACERS 24", src)   # the pool is unchanged: the rounds of one trigger never fill it (15 rounds/s / 4 x 0.5 s = 2 live)

    def test_no_per_frame_printf_added(self):
        src = level_src()
        draw = body_of(src, "static void draw_projectiles(void) {", "\n}\n")
        self.assertNotIn("printf", body_of(draw, "        if (t->faint) {", "            continue;\n        }\n"))


class Exporter(unittest.TestCase):
    def test_trigger_record_layout_and_gap_byte(self):
        # the record is the 128 B head (ex.TRIGGER) and 2 effects of 32 B: 192 B (weapon.h wpn_trigger_def_t)
        self.assertEqual((128, 192), (struct.calcsize(ex.TRIGGER), struct.calcsize(ex.TRIGGER) + 2 * struct.calcsize(ex.EFFECT)))
        # the gap is the head's second last byte (hitscan, then rounds_between_tracers, then 2 pad)
        self.assertEqual((1, 3), struct.unpack(ex.TRIGGER, bytes(124) + b"" + bytes(2))[-2:])
        self.assertEqual(3, ex.tracer_gap({"projectiles between contrails": 3}))
        self.assertEqual(0, ex.tracer_gap({"projectiles between contrails": 0}))
        self.assertEqual(255, ex.tracer_gap({"projectiles between contrails": 300}))
        self.assertEqual(0, ex.tracer_gap({"projectiles between contrails": -1}))

    def test_assault_rifle_gap_in_a30_bin(self):
        """The a30 weapons.bin trigger 0 of the assault rifle: the tag says 3. A bin from before #172 reads 0 (no gap) and is skipped until rebaked."""
        if not A30_WEAPONS.exists():
            self.skipTest("no a30 weapons.bin")
        spec = importlib.util.spec_from_file_location("test_weapons_bin", ROOT / "tests/test_weapons.py")
        tw = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(tw)
        b = tw.Bin(A30_WEAPONS)
        head, _ = b.trigger(WPN_RIFLE, 0)
        if head[-1] == 0:
            self.skipTest("a30 weapons.bin predates #172 (rounds_between_tracers 0): rebake a30")
        self.assertEqual(3, head[-1])



class StaleBin(unittest.TestCase):
    """Lead 2026-11-08 (Parity P172): weapons.bin v17 carries the cadence byte; a v16 bin is read but the tracers stay OFF, with one WEAPONS line at load."""
    def test_v17_and_the_loud_stale_path(self):
        w = (ROOT / "src/weapon.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("#define WEAPONS_BIN_VERSION 17", w)
        self.assertIn("h.version != WEAPONS_BIN_V16 && h.version != WEAPONS_BIN_VERSION", w)
        self.assertIn("table.tracers = h.version >= WEAPONS_BIN_VERSION;", w)
        self.assertIn("bullet tracers OFF, rebake weapons", w)
        self.assertIn("int weapon_tracers_known(void) { return table.loaded && table.tracers; }", w)
        import re
        self.assertRegex((ROOT / "tools/assets/export_weapons.py").read_text(encoding="utf-8"), re.compile(r"^VERSION = 17 ", re.M))


if __name__ == "__main__":
    unittest.main()

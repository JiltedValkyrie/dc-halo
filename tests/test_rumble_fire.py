"""Gunfire rumble (Halo: DCE DEPARTURE, campaign and FIREFIGHT; docs/archive/feature/RUMBLE.md): src/rumble_fire.h, src/rumble.c, the call sites in src/level.c. Halo 2 and OpenCE both play a short envelope per
trigger pull (no oscillation anywhere: this test also checks that in her disc's maps when they are there); OpenCE's own call chain (items/weapons.c -> damage.c -> player_effect_start ->
rumble_player_impulse) was missing from the port."""
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))


def read(path):
    return (ROOT / path).read_text(encoding="utf-8").replace("\r\n", "\n")


class Host(unittest.TestCase):
    def test_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/rumble_fire_test.c"), "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("rumble_fire_test: ok", out.stdout)


    def test_pack_behaviour(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc or not (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include/sh4zam/shz_sh4zam.h").exists():
            self.skipTest("needs a compiler and SH4ZAM")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "b.exe"
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "tests/rumble_stub"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "third_party/SH4DER-PVR/include"),
                            str(ROOT / "tests/rumble_behavior_test.c"), "-o", str(exe), "-lm"], check=True)   # src/rumble.c itself, with a stubbed purupuru_rumble
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn("rumble_behavior_test: ok", out.stdout)


class Wiring(unittest.TestCase):
    def test_both_modes_call_it_with_halo_2(self):
        level = read("src/level.c")
        self.assertIn("rumble_fire_weapon(weapon.kind, (ev & WPN_EV_FIRE2) != 0);", level)
        self.assertIn("if (player)   /* the gunner feels each round", level)
        self.assertIn("shots[s].trigger);", level)
        self.assertNotIn("shots[s].trigger, firefight_mode", level)   # one path: Halo 2's envelopes in the campaign and FIREFIGHT (user-approved 2026-10-25)
        self.assertNotIn("if (firefight_mode) rumble_fire_weapon", level)
        self.assertEqual(level.count("rumble_fire_weapon("), 1)
        self.assertEqual(level.count("rumble_fire_vehicle("), 1)

    def test_rumble_c_uses_sh4zam_and_the_header(self):
        c = read("src/rumble.c")
        self.assertIn("#define RF_SQRTF(x) shz_sqrtf(x)", c)
        self.assertIn("shz_sincosf", c)
        self.assertIn('#include "rumble_fire.h"', c)
        self.assertIn("&rf_h2[cls]", c)   # Halo 2's table in both modes; rf_ce stays tabled as OpenCE's original
        self.assertNotIn("rf_ce)[cls]", c)
        self.assertIn("rf_motor_value(RF_H2,", c)
        self.assertIn("static void fire_kick(int cls) {", c)
        self.assertIn("rf_power_step_scaled(level, strength_percent)", c)   # RUMBLE STRENGTH: the one point everything passes to the pack
        self.assertEqual(c.count("purupuru_rumble("), 1)

    def test_pause_stops_the_motor(self):
        level = read("src/level.c")
        for fn in ("static int resident_pause(void) {", "static void resident_help_screen(int index) {"):
            body = level[level.index(fn):]
            body = body[:body.index("while(!pause_menu->launch_level) {")]
            self.assertIn("rumble_pause(1);", body, fn)   # the pack stops when the pause starts, a running scripted effect waits (rumble_clear would drop it)
            self.assertNotIn("rumble_clear();", body, fn)
            end = level[level.index(fn):]
            end = end[:end.index(chr(10) + "}" + chr(10))]
            self.assertEqual(end.count("rumble_pause(0);"), 1, fn)   # and goes on at the resume
        pause = level[level.index("static int resident_pause(void) {"):]
        pause = pause[:pause.index("int action=pause_menu->launch_level;")]
        self.assertIn("rumble_apply_strength();", pause)   # a RUMBLE STRENGTH change in the paused menu holds on resume
        self.assertEqual(level.count("rumble_set_strength("), 1)   # only rumble_apply_strength
        self.assertIn("float shake = pause_active ? 0.0f : rumble_scripted_scale();", level)   # a paused frame does not jitter behind the menu

    def test_rumble_strength_wiring(self):
        level = read("src/level.c")
        self.assertIn("rumble_set_strength(menu_rumble_percent(pause_menu ? pause_menu->rumble_strength : RUMBLE_STRENGTH_DEFAULT));", level)
        self.assertEqual(level.count("rumble_update("), 1)   # only rumble_tick calls it
        self.assertEqual(level.count("rumble_tick("), 3)
        if (ROOT / "docs/archive/feature/RUMBLE.md").exists():
            d = read("docs/archive/feature/RUMBLE.md")
            for needle in ("RUMBLE STRENGTH", "byte 321", "OFF, 25"):
                self.assertIn(needle, d)
        for path in ("docs/CONTROLS.md",):   # README has no SETTINGS section (Video settings only)
            self.assertIn("RUMBLE STRENGTH", read(path))

    def test_weapon_kinds_map_to_classes(self):
        c = read("src/rumble.c")
        for kind, cls in (("WPN_PISTOL", "RF_PISTOL"), ("WPN_RIFLE", "RF_RIFLE"), ("WPN_PLASMA_PISTOL", "RF_PLASMA_PISTOL"), ("WPN_PLASMA_RIFLE", "RF_PLASMA_RIFLE"),
                          ("WPN_SNIPER", "RF_SNIPER"), ("WPN_SHOTGUN", "RF_SHOTGUN"), ("WPN_ROCKET", "RF_ROCKET"), ("WPN_NEEDLER", "RF_NEEDLER")):
            self.assertIn(f"[{kind}] = {cls}", c)
        self.assertIn("wpn_kind == WPN_PLASMA_PISTOL && secondary ? RF_PLASMA_PISTOL_CHARGED", c)
        w = read("src/weapon.h")
        self.assertIn("enum { WPN_PISTOL, WPN_RIFLE, WPN_PLASMA_PISTOL, WPN_PLASMA_RIFLE, WPN_SNIPER, WPN_SHOTGUN, WPN_ROCKET, WPN_NEEDLER, WPN_TYPES };", w)

    def test_the_doc(self):
        if not (ROOT / "docs/archive/feature/RUMBLE.md").exists():
            self.skipTest("docs/archive is git-ignored")
        d = read("docs/archive/feature/RUMBLE.md")
        for needle in ("0x222cb0", "0x222e90", "0x13b390", "items/weapons.c", "player_rumble.c", "No oscillation", "RF_SCALE", "RF_MIN_SECONDS"):
            self.assertIn(needle, d)


H2_TAGS = {   # class -> (a map holding a sized copy of the tag, tag short name): src/rumble_fire.h rf_h2, in the table's order
    "RF_PISTOL": ("single_player_shared.map", "magnum_trigger"), "RF_RIFLE": ("single_player_shared.map", "smg_trigger"),
    "RF_PLASMA_PISTOL": ("single_player_shared.map", "plasma_pistol_trigger"), "RF_PLASMA_PISTOL_CHARGED": ("single_player_shared.map", "plasma_pistol_charge_trigger"),
    "RF_PLASMA_RIFLE": ("single_player_shared.map", "plasma_rifle_upper_trigger"), "RF_SNIPER": ("single_player_shared.map", "sniper_rifle_trigger"),
    "RF_SHOTGUN": ("single_player_shared.map", "shotgun_trigger"), "RF_ROCKET": ("03a_oldmombasa.map", "rocket_launcher_trigger"),
    "RF_NEEDLER": ("single_player_shared.map", "needler_trigger"), "RF_HOG_GUN": ("single_player_shared.map", "warthog_chaingun_trigger"),
    "RF_TANK_GUN": ("single_player_shared.map", "scorpion_cannon_trigger"), "RF_GHOST": ("single_player_shared.map", "ghost_bolt_trigger"),
    "RF_BANSHEE": ("single_player_shared.map", "banshee_bolt_trigger"), "RF_BANSHEE_FUEL_ROD": ("single_player_shared.map", "banshee_bomb_trigger"),
}
CURVES = {"linear": "RF_CURVE_LINEAR", "early": "RF_CURVE_EARLY", "very_early": "RF_CURVE_VERY_EARLY", "late": "RF_CURVE_LATE", "very_late": "RF_CURVE_VERY_LATE", "cosine": "RF_CURVE_COSINE"}
TRN = "linear early very_early late very_late cosine one zero".split()


def decode(mp, tag):
    """A jpt! tag's rumble motors: the block at +0x6c of 0x4c byte elements, motors at +0x24 {f32 duration, tag data {size, address} of a mapping function}:
    [(element type, [(duration, function blob) x 2])]."""
    base = mp.off(tag[2])
    n, off = mp.block(base, 108)
    out = []
    for i in range(n):
        e = mp.m[off + i * 0x4c: off + (i + 1) * 0x4c]
        motors = []
        for m in range(2):
            o = 0x24 + m * 12
            dur = struct.unpack_from("<f", e, o)[0]
            size, addr = struct.unpack_from("<II", e, o + 4)
            motors.append((dur, mp.m[mp.off(addr):mp.off(addr) + size] if size else b""))
        out.append((struct.unpack_from("<h", e, 0)[0], motors))
    return out


def open_maps(*names):
    try:
        import h2map
        return [h2map.H2Map(h2map.require_maps(n)[n]) for n in names]
    except (SystemExit, Exception) as e:   # no Halo 2 maps here
        raise unittest.SkipTest(f"needs her Halo 2 maps: {str(e)[:60]}")


class HerDisc(unittest.TestCase):
    def test_table_matches_her_maps(self):
        names = ("single_player_shared.map", "03a_oldmombasa.map")
        maps = dict(zip(names, open_maps(*names)))
        header = read("src/rumble_fire.h")
        rows = header[header.index("static const rf_kick_t rf_h2"):header.index("static const rf_kick_t rf_ce")]
        entries = re.findall(r"\{ M\(([\d.f]+), ([\d.f]+), ([\d.f]+), (RF_CURVE_\w+)\), +M\(([\d.f]+), ([\d.f]+), ([\d.f]+), (RF_CURVE_\w+)\) \}", rows)
        self.assertEqual(len(entries), len(H2_TAGS))
        for (cls, (mapname, name)), got in zip(H2_TAGS.items(), entries):
            mp = maps[mapname]
            tag = next(t for t in mp.tags if t[0] == "jpt!" and t[4].split("\\")[-1] == name)
            etype, motors = decode(mp, tag)[0]
            self.assertEqual(etype, 2, name)   # 2: alive and dead
            for k, (dur, blob) in enumerate(motors):
                self.assertEqual(blob[0], 2, f"{name} motor {k} is a transition function")   # type 2 = transition, 3 would be periodic
                p0, p1 = struct.unpack_from("<ff", blob, 20)   # after the 20 byte function header: the (low range) start and end
                want = got[4 * k:4 * k + 4]
                self.assertAlmostEqual(float(want[0].rstrip("f")), p0, places=3, msg=f"{cls} {name} m{k} start")
                self.assertAlmostEqual(float(want[1].rstrip("f")), p1, places=3, msg=f"{cls} {name} m{k} end")
                self.assertAlmostEqual(float(want[2].rstrip("f")), dur, places=3, msg=f"{cls} {name} m{k} duration")
                self.assertEqual(want[3], CURVES[TRN[blob[2]]], f"{cls} {name} m{k} curve")

    def test_no_periodic_rumble_function_in_her_maps(self):
        maps = open_maps("single_player_shared.map", "shared.map", "01b_spacestation.map", "03a_oldmombasa.map")
        periodic = total = 0
        for mp in maps:
            for t in mp.tags:
                if t[0] != "jpt!":
                    continue
                for _etype, motors in decode(mp, t):
                    for dur, blob in motors:
                        if dur > 0 and len(blob) >= 4:
                            total += 1
                            periodic += blob[0] == 3
        self.assertGreater(total, 800)
        self.assertEqual(periodic, 0)   # type 3 = periodic (function_13b390 @0x13b390): none of her maps' rumble motors uses one


if __name__ == "__main__":
    unittest.main()

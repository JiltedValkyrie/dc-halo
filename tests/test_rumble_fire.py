"""Gunfire rumble (Halo: DCE DEPARTURE in FIREFIGHT only; docs/RUMBLE.md): src/rumble_fire.h, src/rumble.c, the call sites in src/level.c. Halo 2 and OpenCE both play a short envelope per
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
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/rumble_fire_test.c"), "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("rumble_fire_test: ok", out.stdout)


class Wiring(unittest.TestCase):
    def test_both_modes_call_it_with_their_profile(self):
        level = read("src/level.c")
        self.assertIn("rumble_fire_weapon(weapon.kind, (ev & WPN_EV_FIRE2) != 0, firefight_mode);", level)
        self.assertIn("if (player)   /* the gunner feels each round", level)
        self.assertIn("shots[s].trigger, firefight_mode);", level)
        self.assertNotIn("if (firefight_mode) rumble_fire_weapon", level)   # the campaign rumbles too (her answer): OpenCE's own table
        self.assertEqual(level.count("rumble_fire_weapon("), 1)
        self.assertEqual(level.count("rumble_fire_vehicle("), 1)

    def test_rumble_c_uses_sh4zam_and_the_header(self):
        c = read("src/rumble.c")
        self.assertIn("#define RF_SQRTF(x) shz_sqrtf(x)", c)
        self.assertIn("shz_sincosf", c)
        self.assertIn('#include "rumble_fire.h"', c)
        self.assertIn("(firefight ? rf_h2 : rf_ce)[cls]", c)   # FIREFIGHT: Halo 2's table, the campaign: OpenCE's
        self.assertIn("rf_motor_value(motor->h2 == 1 ? RF_H2 : RF_CE,", c)
        self.assertIn("static void fire_kick(int cls, int firefight) {", c)

    def test_weapon_kinds_map_to_classes(self):
        c = read("src/rumble.c")
        for kind, cls in (("WPN_PISTOL", "RF_PISTOL"), ("WPN_RIFLE", "RF_RIFLE"), ("WPN_PLASMA_PISTOL", "RF_PLASMA_PISTOL"), ("WPN_PLASMA_RIFLE", "RF_PLASMA_RIFLE"),
                          ("WPN_SNIPER", "RF_SNIPER"), ("WPN_SHOTGUN", "RF_SHOTGUN"), ("WPN_ROCKET", "RF_ROCKET"), ("WPN_NEEDLER", "RF_NEEDLER")):
            self.assertIn(f"[{kind}] = {cls}", c)
        self.assertIn("wpn_kind == WPN_PLASMA_PISTOL && secondary ? RF_PLASMA_PISTOL_CHARGED", c)
        w = read("src/weapon.h")
        self.assertIn("enum { WPN_PISTOL, WPN_RIFLE, WPN_PLASMA_PISTOL, WPN_PLASMA_RIFLE, WPN_SNIPER, WPN_SHOTGUN, WPN_ROCKET, WPN_NEEDLER, WPN_TYPES };", w)

    def test_the_doc(self):
        d = read("docs/RUMBLE.md")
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

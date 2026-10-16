"""weapons.bin (tools/assets/export_weapons.py) against the a10 tag values, and the host C tests of weapon.c and gameplay.c."""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WEAPONS = ROOT / "assets_build/a10/weapons.bin"
COLLISION = ROOT / "assets_build/a10/bsp/a10a.dcc"
sys.path.insert(0, str(ROOT / "tools/assets"))
import export_weapons as ex  # noqa: E402

NONE = 0xFFFFFFFF


def run_c(test, sources, args=(), defines=()):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *defines, "-I", str(ROOT / "src"),
                        "-I", str(ROOT / "third_party/sh4zam/include"), str(ROOT / "tests" / test),
                        *[str(ROOT / "src" / s) for s in sources], "-lm", "-o", str(exe)], check=True)
        return subprocess.run([str(exe), *map(str, args)], capture_output=True, text=True, cwd=ROOT).stdout


class HostTests(unittest.TestCase):
    def test_gameplay(self):
        out = run_c("gameplay_test.c", ["gameplay.c"])
        self.assertIn("; ok", out, out)

    def test_weapon(self):
        if not COLLISION.exists():
            self.skipTest("a10a.dcc not built")
        args = [COLLISION] + ([WEAPONS] if WEAPONS.exists() else [])
        out = run_c("weapon_test.c", ["weapon.c", "collision.c"], args, ["-Dmemalign(a,n)=malloc(n)"])
        self.assertNotIn("FAIL", out, out)
        self.assertTrue(out.rstrip().endswith("ok"), out)


@unittest.skipUnless(WEAPONS.exists(), "weapons.bin not built")
class WeaponsBinTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = WEAPONS.read_bytes()
        h = struct.unpack_from(ex.HEADER, cls.data, 0)
        cls.header = h
        magic, version, nw, nt, ng, nv, ni, wo, to, go, vo, io = h
        cls.weapons = [struct.unpack_from(ex.WEAPON, cls.data, wo + 160 * i) for i in range(nw)]
        cls.triggers = [cls.data[to + 192 * i: to + 192 * (i + 1)] for i in range(nt)]
        cls.grenades = [struct.unpack_from(ex.GRENADE, cls.data, go + 64 * i) for i in range(ng)]
        cls.variants = {v[0]: v for v in (struct.unpack_from(ex.VARIANT, cls.data, vo + 144 * i) for i in range(nv))}
        cls.items = {i[0]: i for i in (struct.unpack_from(ex.ITEM, cls.data, io + 16 * k) for k in range(ni))}

    def trigger(self, weapon, index=0):
        t = self.triggers[self.weapons[weapon][6] + index]   # first_trigger
        head = struct.unpack_from(ex.TRIGGER, t, 0)
        effects = [struct.unpack_from(ex.EFFECT, t, 128 + 32 * e) for e in range(2)]
        return head, effects

    def test_layout(self):
        magic, version, nw, nt, ng, nv, ni, wo, to, go, vo, io = self.header
        self.assertEqual((magic, version, nw, ng), (b"DCWP", 2, 4, 2))
        self.assertEqual(len(self.data), io + 16 * ni)
        self.assertEqual([w[0] for w in self.weapons], [2136, 1164, 2747, 2512])   # record index = WPN_* kind
        self.assertNotIn(1485, [w[0] for w in self.weapons])                     # vehicle weapons stay out
        self.assertEqual(sorted(self.variants), list(self.variants))

    def test_magazine_weapons(self):
        pistol, rifle = self.weapons[0], self.weapons[1]
        # rounds_total_initial, rounds_total_maximum, rounds_loaded_maximum, recoil ticks
        self.assertEqual((pistol[8], pistol[9], pistol[10], pistol[14]), (60, 120, 12, 5))
        self.assertEqual((rifle[8], rifle[9], rifle[10], rifle[14]), (240, 600, 60, 0))
        fp_ticks = lambda w: w[34:42]
        fp_sound = lambda w: w[42:50]
        self.assertEqual((fp_ticks(pistol)[0], fp_sound(pistol)[0]), (67, 2151))   # reload while empty: 66 ticks
        self.assertEqual((fp_ticks(rifle)[0], fp_sound(rifle)[0]), (87, 1209))
        # fp model, hud interface, ammo equipment, ammo rounds, model
        self.assertEqual((pistol[25], pistol[27], pistol[31], pistol[32], pistol[51]), (2144, 2152, 2127, 120, 29))
        self.assertEqual((rifle[25], rifle[27], rifle[31], rifle[32], rifle[51]), (1206, 1212, 1223, 240, 1165))
        head, effects = self.trigger(0)
        self.assertAlmostEqual(head[1], 3.5)
        self.assertEqual((effects[0][3], effects[0][5]), (2190, 2199))   # fire, empty sound
        self.assertEqual(head[-1], 1)                                      # hitscan
        self.assertEqual(head[34], 25.0)                                   # damage_min
        head, effects = self.trigger(1)
        self.assertAlmostEqual(head[1], 15.0)
        self.assertEqual((effects[0][3], effects[0][5]), (1366, 1382))   # the rifle has its own dry fire sound

    def test_plasma_weapons(self):
        pp, pr = self.weapons[2], self.weapons[3]
        self.assertEqual((pp[1][:2], pp[5], pp[10]), (b"pp", 2, 0))       # two triggers, no magazine
        self.assertAlmostEqual(pp[19], 0.65, places=5)                     # heat loss per second
        self.assertEqual(pr[1][:2], b"pr")
        head, effects = self.trigger(2, 0)
        self.assertEqual((head[16], head[17]), (18, 1350))                  # charging / charged ticks
        self.assertAlmostEqual(head[23], 0.16, places=5)                    # heat per round
        self.assertEqual((effects[0][3], effects[0][4]), (2596, 2598))
        self.assertEqual(head[-1], 0)                                       # bolts are projectiles
        head, _ = self.trigger(2, 1)
        self.assertAlmostEqual(head[23], 1.0, places=5)
        head, _ = self.trigger(3)
        self.assertEqual((head[1], head[2]), (7.0, 10.0))
        self.assertAlmostEqual(head[23], 0.08, places=5)

    def test_grenades(self):
        frag, plasma = self.grenades
        self.assertEqual((frag[0], frag[1], frag[2]), (2112, 3023, 0))
        self.assertEqual((frag[5], frag[6], frag[11], frag[13]), (1.5, 0.5, 2122, 2.5))   # arming, timer, damage, radius
        self.assertEqual(frag[-1], 1617)
        self.assertEqual((plasma[0], plasma[1], plasma[6], plasma[10]), (3041, 3053, 2.0, 3061))   # timer, attached damage

    def test_variants(self):
        name = lambda b: b.split(b"\0")[0].decode()
        v = self.variants[2406]   # crewman security pistol
        self.assertEqual((v[3], name(v[-2]), name(v[-1]), v[11], v[12]), (2136, "hp", "right hand", 90, 140))
        v = self.variants[2412]   # elite minor plasma rifle
        self.assertEqual((v[3], name(v[-1]), v[4], v[6], v[7]), (2512, "right hand elite", 1, 1, 2))
        self.assertAlmostEqual(v[8], 0.5)
        v = self.variants[2648]   # grunt minor plasma pistol
        self.assertEqual((v[3], name(v[-1]), v[4], v[6], v[7]), (2747, "right hand", 1, 1, 1))
        v = self.variants[2408]   # marine: four voices, a major upgrade
        self.assertEqual((v[1], v[15], v[16:20]), (2410, 4, (447, 566, 805, 923)))
        v = self.variants[1745]   # captain: unarmed
        self.assertEqual((v[3], name(v[-1]), v[15]), (NONE, "", 0))
        self.assertEqual(len(self.variants), 14)

    def test_items(self):
        kinds = {m: (i[2], i[3], i[4], i[6]) for m, i in self.items.items()}
        messages = {m: i[7] for m, i in self.items.items()}
        # hud item message strings: pistol 20, its ammo 21 (+1, hud.c:757), rifle 4 / 5, frag 2, health 36, over shield 38
        self.assertEqual([messages[m] for m in (29, 2128, 1165, 1224, 2113, 2096, 2103)], [20, 21, 4, 5, 2, 36, 38])
        self.assertEqual([w[33] for w in self.weapons], [20, 4, 6, 22])
        self.assertEqual(kinds[2128], (ex.ITEM_AMMO, 0, 0xFF, 120))     # pistol ammo: the magazine object's 120 rounds
        self.assertEqual(kinds[1224], (ex.ITEM_AMMO, 1, 0xFF, 240))
        self.assertEqual(kinds[2113], (ex.ITEM_GRENADE, 0xFF, 0, 1))     # one grenade per pickup
        self.assertEqual(kinds[2103][0], ex.ITEM_SHIELD)
        self.assertEqual(kinds[2096], (ex.ITEM_HEALTH, 0xFF, 0xFF, 100))
        self.assertEqual(kinds[29], (ex.ITEM_WEAPON, 0, 0xFF, 48))
        self.assertEqual(kinds[1165], (ex.ITEM_WEAPON, 1, 0xFF, 180))


if __name__ == "__main__":
    unittest.main()

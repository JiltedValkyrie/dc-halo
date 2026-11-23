"""sfx/sfxuse.bin v2 (tools/assets/sfx_use.py, src/sfx_use.h): the weapon kinds a map cannot give the player (the lead's ruling 2026-10-31, R7): every
starting profile (the coop one too), the weapon palette (placements and the named objects scripts create), every actor variant's weapon (units drop what
they carry) and the starting / netgame item collections. Real data: a50 skips the pistol only; every other campaign map skips nothing."""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import sfx_use  # noqa: E402

CAMPAIGN = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
EXPECTED_SKIP = {"a50": 0x01}   # bit 0 = WPN_PISTOL (export_weapons.ORDER)


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
@unittest.skipUnless(XISO, xiso_config.REASON)
class Format(unittest.TestCase):
    def test_v2_round_trip_and_header(self):
        data = sfx_use.pack([5, 9], [7], 0x21)
        self.assertEqual(sfx_use.read(data), ([5, 9], [7], 0x21))
        self.assertEqual(struct.unpack_from("<4s3I", data), (b"DCSU", 2, 2, 1))
        h = (ROOT / "src" / "sfx_use.h").read_text(encoding="utf-8")
        self.assertIn("(head[1] == 1u || head[1] == 2u)", h)   # a v1 file still loads (no kind skipped)
        self.assertIn("static inline int sfx_use_skips_kind(const sfx_use_t *u, unsigned kind)", h)

    def test_level_skips_every_sound_family_of_a_skipped_kind(self):
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        self.assertIn("if (sfx_use_skips_kind(&sfx_use,k)) continue;", level)                       # fire / empty / first person / melee
        self.assertIn("const wpn_def_t *zd=sfx_use_skips_kind(&sfx_use,k) ? NULL : weapon_def(k);", level)   # zoom
        self.assertIn("if (!sfx_use_skips_kind(&sfx_use,k)) PRELOAD_ONCE(weapon_charge_sound(k));", level)    # charge


@unittest.skipUnless(XISO, xiso_config.REASON)
class RealMaps(unittest.TestCase):
    def test_reachable_kinds_per_map(self):
        try:
            import halotags as ht
            from export_weapons import ORDER
        except Exception as e:
            self.skipTest(f"tools unavailable: {e}")
        done = 0
        for name in CAMPAIGN:
            try:
                m = ht.load_map(name)
            except Exception:
                continue
            reach, where = sfx_use.weapon_kinds_reachable(m, ORDER)
            mask = sum(1 << k for k in range(len(ORDER)) if k not in reach)
            self.assertEqual(mask, EXPECTED_SKIP.get(name, 0), f"{name}: {where}")
            done += 1
            if name == "a50":
                self.assertNotIn(0, where)                                                    # no profile, palette, actor or collection names the pistol
                self.assertTrue(any("coop" in w for k in where for w in where[k]))             # the coop profile was read
        if not done:
            self.skipTest("no source maps")


if __name__ == "__main__":
    unittest.main()

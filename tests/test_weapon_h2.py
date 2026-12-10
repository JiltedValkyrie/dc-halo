"""The Halo 2 weapon kind in the multiplayer weapons.bin (#530): the bake step's record layout, and src/weapon.c reading it (tests/weapon_h2_test.c).
Needs a baked campaign weapons.bin as the starting file (assets_build/a30), one without the Halo 2 rows; skipped without it."""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))

SHIELD, BODY = 0.5, 2.0   # the synthetic armor table's multipliers: not 1.0, so a table that is ignored shows

SYNTHETIC = {
    "map": "synthetic",
    "spartan": {"body": 45.0, "shield": 70.0, "shield_armor": "energy_shield_thin", "body_armor": "hard_metal_thin"},
    "damage_table": {"groups": [""] * 13 + ["bullet_fast"], "armors": ["energy_shield_thin", "hard_metal_thin"], "palette": [1.0, SHIELD, BODY],
                     "index": [[0, 0]] * 13 + [[1, 2]]},
    "weapons": [{
        "tag": "objects\\weapons\\rifle\\battle_rifle\\battle_rifle", "mode": "burst",
        "magazines": [{"loaded_max": 36, "total_max": 108, "reloaded": 36, "initial_total": 108}],
        "barrels": [{"rps_min": 15.0, "rps_max": 15.0, "shots_min": 3, "shots_max": 3, "recovery": 0.26,
                     "projectile_data": {"range": 40.0},
                     "damage_effect": {"headshot": True, "damage_lower": 6.0, "damage_upper": 6.0, "group_a_index": 13, "group_b_index": 0}}],
    }, {
        "tag": "objects\\weapons\\pistol\\magnum\\magnum", "mode": "semi",
        "magazines": [{"loaded_max": 12, "total_max": 48, "reloaded": 12, "initial_total": 36}],
        "barrels": [{"rps_min": 0.0, "rps_max": 0.0, "shots_min": 1, "shots_max": 1, "recovery": 0.1,
                     "projectile_data": {"range": 40.0},
                     "damage_effect": {"headshot": True, "damage_lower": 8.0, "damage_upper": 8.0, "group_a_index": 13, "group_b_index": 0}}],
    }],
}


class HostTests(unittest.TestCase):
    def test_weapons_bin_with_a_halo_2_kind(self):
        source = ROOT / "assets_build/a30/weapons.bin"
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not source.exists() or not cc:
            self.skipTest("no baked a30 weapons.bin or no host gcc")
        import mp_h2_weapons
        data = source.read_bytes()
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            with_gun, without = tmp / "h2.bin", tmp / "plain.bin"
            with_gun.write_bytes(mp_h2_weapons.build(data, SYNTHETIC, {"battle_rifle": {"tag": 0x4242, "drop_sound": 7, "drop_soft_sound": 8, "empty_sound": 9, "pickup_sound": 10, "melee_sound": 11,
                                                                                         "melee_ticks": 30, "melee_key_frame": 5, "melee_sound_frame": 1},
                                                                     "magnum": {"tag": 0x4243, "melee_ticks": 29}}))
            without.write_bytes(mp_h2_weapons.build(data, None))
            exe = tmp / "t.exe"
            built = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-DDCE_MULTIPLAYER=1", "-DWPN_H2_ON=1", "-Dmemalign(a,n)=malloc(n)",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/weapon_h2_test.c"), str(ROOT / "src/weapon.c"), str(ROOT / "src/collision.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(built.returncode, 0, built.stderr)
            out = subprocess.run([str(exe), str(with_gun), str(without), str(SHIELD), str(BODY)], capture_output=True, text=True, cwd=ROOT).stdout
        self.assertNotIn("FAIL", out, out)
        self.assertTrue(out.rstrip().endswith("ok"), out)

    def test_each_gun_of_the_table_gets_its_own_records(self):
        source = ROOT / "assets_build/a30/weapons.bin"
        if not source.exists():
            self.skipTest("no baked a30 weapons.bin")
        import struct
        import mp_h2_guns as guns
        import mp_h2_weapons as w
        import export_weapons as ew
        data = source.read_bytes()
        first = guns.GUNS[0]
        second = dict(first, key="second", label=b"SG  ", weapon="objects\\weapons\\rifle\\second\\second")
        both = dict(SYNTHETIC, weapons=[SYNTHETIC["weapons"][0], dict(SYNTHETIC["weapons"][0], tag=second["weapon"])])
        tags = {g["key"]: {"tag": 100 + i, "model_tag": 200 + i, "melee_ticks": 30} for i, g in enumerate((first, second))}
        header = lambda b: dict(zip(w.HEADER_NAMES, struct.unpack_from(w.HEADER, b, 0)))
        old = guns.GUNS
        guns.GUNS = (first,)   # a table of one gun, then of two: the records follow the table
        try:
            one = w.build(data, dict(SYNTHETIC, weapons=SYNTHETIC["weapons"][:1]), tags)
            guns.GUNS = (first, second)
            two = w.build(data, both, tags)
        finally:
            guns.GUNS = old
        h0, h1, h2 = header(data), header(one), header(two)
        for field in ("weapon_count", "trigger_count", "projectile_count", "damage_count", "item_count"):
            self.assertEqual((h1[field] - h0[field], h2[field] - h0[field]), (1, 2), field)
        items = [struct.unpack_from(ew.ITEM, two, h2["item_off"] + k * struct.calcsize(ew.ITEM)) for k in range(h2["item_count"])]
        self.assertEqual([it[3] for it in items[-2:]], [w.CE_KINDS, w.CE_KINDS + 1])   # each gun's pickup names its own kind
        self.assertEqual(len(two) - h2["h2_off"], 2 * struct.calcsize(w.H2_ROW))      # one Halo 2 row a kind

    def test_the_campaign_file_is_not_touched(self):
        source = ROOT / "assets_build/a30/weapons.bin"
        if not source.exists():
            self.skipTest("no baked a30 weapons.bin")
        import mp_h2_guns as guns
        import mp_h2_weapons
        data = source.read_bytes()
        out = mp_h2_weapons.build(data, None)
        self.assertEqual(data, source.read_bytes())
        self.assertEqual(len(out) - len(data), 260 * len(guns.GUNS))   # a weapon record, a melee record and the Halo 2 row for each gun (the block header sizes shift nothing else)
        with self.assertRaises(ValueError):
            mp_h2_weapons.build(out, None)   # a file with the kinds already in it is refused


if __name__ == "__main__":
    unittest.main()

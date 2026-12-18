"""weapons.bin (tools/assets/export_weapons.py) against the a10 tag values, and the host C tests of weapon.c and gameplay.c."""
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[1]
WEAPONS = ROOT / "assets_build/a10/weapons.bin"
COLLISION = ROOT / "assets_build/a10/bsp/a10a.dcc"
sys.path.insert(0, str(ROOT / "tools/assets"))
import export_weapons as ex  # noqa: E402

NONE = 0xFFFFFFFF

CAMPAIGN_KINDS = 9   # src/weapon.h WPN_TYPES in the campaign: eight Halo CE kinds and the sword


def weapon_kinds(path):
    """The player weapon kinds in a weapons.bin: its weapons less its vehicle weapons."""
    import mp_h2_weapons as mw
    h = dict(zip(mw.HEADER_NAMES, struct.unpack_from(mw.HEADER, path.read_bytes(), 0)))
    return h["weapon_count"] - h["vehicle_weapon_count"]


def skip_before_sword(test, *paths):
    """Skip `test` on a weapons.bin baked before the campaign sword kind: the game refuses it
    until the map's weapons step is rebaked."""
    for path in paths:
        if weapon_kinds(path) != CAMPAIGN_KINDS:
            test.skipTest(f"{path.parent.name} weapons.bin predates the sword kind: rebake it")


def run_c(test, sources, args=(), defines=()):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *defines, "-I", str(ROOT / "src"),
                        "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests" / test),
                        *[str(ROOT / "src" / s) for s in sources], "-lm", "-o", str(exe)], check=True)
        return subprocess.run([str(exe), *map(str, args)], capture_output=True, text=True, cwd=ROOT).stdout


class HostTests(unittest.TestCase):
    def test_gameplay(self):
        a10, c40, b30 = (ROOT / f"assets_build/{m}/weapons.bin" for m in ("a10", "c40", "b30"))
        args = [p for p in (a10, c40) if p.exists()] if a10.exists() else []
        if len(args) == 2 and b30.exists():
            args.append(b30)   # the AI melee tests (hunter, energy sword elite) read b30's variant rows
        out = run_c("gameplay_test.c", ["gameplay.c", "weapon.c", "collision.c"], args, ["-Dmemalign(a,n)=malloc(n)"])
        self.assertIn("; ok", out, out)
        self.assertNotIn("FAIL", out, out)

    def test_actor_charge_is_fed_to_the_fire_model(self):
        # the Hunter's fuel rod charges 37 ticks and fires once on release (items/weapons.c:2967-3435): gameplay.c hands the trigger's charge to ai_fire_step
        # (shots per second bounded in tests/gameplay_test.c), so an actor's fuel rod is not pulled every 3 ticks
        gameplay = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        self.assertIn("uint8_t charge_ticks;", (ROOT / "src/ai_fire.h").read_text(encoding="utf-8"))
        for name in ("attack", "gunner_attack"):   # both firing paths: the on-foot actor (hunter) and the seated gunner
            body = gameplay[gameplay.index(f"static int {name}(" if name == "gunner_attack" else f"static void {name}("):]
            body = body[:body.index("\n}\n")]
            self.assertIn("in.charge_ticks = ai_fire_charge_ticks(p, t);", body, name)

    def test_actor_charging_triggers_are_the_fuel_rods(self):
        # ai_fire_charge_ticks tells the one-trigger fuel rods (rate 10) from the two-trigger plasma pistol (rate 0) by the rate: a charging trigger with another shape needs a look
        reports = sorted(ROOT.glob("assets_build/*/weapons.json"))
        if not reports:
            self.skipTest("no map baked")
        for report in reports:
            data = json.loads(report.read_text(encoding="utf-8"))
            names = [t["weapon"] for t in data["ai_triggers"]]
            for t in data["ai_triggers"]:
                if t["charging_ticks"]:
                    self.assertGreater(max(t["rate_of_fire"]), 0.0, f"{report}: {t['weapon']}")
                    self.assertEqual(names.count(t["weapon"]), 1, f"{report}: {t['weapon']} is one trigger")

    def test_weapon(self):
        if not COLLISION.exists():
            self.skipTest("a10a.dcc not built")
        c40 = ROOT / "assets_build/c40/weapons.bin"
        skip_before_sword(self, *[p for p in (WEAPONS, c40) if p.exists()])
        args = [COLLISION] + ([WEAPONS] if WEAPONS.exists() else []) + ([c40] if WEAPONS.exists() and c40.exists() else [])
        with tempfile.TemporaryDirectory() as tmp:
            if len(args) == 3:   # argv[4]: a fresh v11 export (the spatter corruption tests), when the map can be exported
                try:
                    v11 = Path(tmp) / "weapons_v11.bin"
                    v11.write_bytes(fresh_a10_weapons())
                    args.append(v11)
                except unittest.SkipTest:
                    pass
            out = run_c("weapon_test.c", ["weapon.c", "collision.c"], args, ["-Dmemalign(a,n)=malloc(n)"])
        self.assertNotIn("FAIL", out, out)
        self.assertTrue(out.rstrip().endswith("ok"), out)


H2_ROW, H2_VITALS, H2_BLASTS = 12, 24, 60   # src/weapon.h: wpn_h2_t, wpn_h2_vitals_t, wpn_h2_blasts_t


class Bin:
    """weapons.bin (v10, or v11 with the spatter blocks) split into its blocks (tools/assets/export_weapons.py)."""

    def __init__(self, path):
        self.data = path.read_bytes()
        self.version = struct.unpack_from("<H", self.data, 4)[0]
        h = struct.unpack_from(ex.HEADER if self.version >= 14 else ex.HEADER_V13 if self.version >= 11 else ex.HEADER_V10, self.data, 0)
        self.header = h
        (magic, version, nw, nt, ng, nv, ni, wo, to, go, vo, io, npj, nr, po, ro, dfo, afo, dmo, pdo, bdo, ndm, nbd, player, _, mo,
         nvw, nmt, vfo, mto, so, vc, _pad, vc0, vc1, vc2, dfn_off, ndef, _pad3, appear_off, tint_off, ntint, _pad4, pick_off, palette_off, npal, _pad5) = h[:47]
        assert version in (10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20)
        self.vehicle_collision, self.vehicle_collision_damage = vc, (vc0, vc1, vc2)
        self.player_body = player
        d = self.data
        every = [struct.unpack_from(ex.WEAPON, d, wo + 208 * i) for i in range(nw)]
        # a multiplayer host's file (header h2_off, the u32 after percep_off): the Halo 2 kinds follow the eight, then the vehicle weapons; the trailer after the
        # perception rows is one wpn_h2_t (12 B) a kind, the vitals row and the blast row (src/weapon.h wpn_h2_vitals_t, wpn_h2_blasts_t)
        self.h2_off = h[52] | h[53] << 16 if version >= 14 else 0
        nh2 = nw - 8 - nvw if self.h2_off else 0   # (#581: the scope section after the blast row has its own size, so the kinds are counted from the header)
        self.weapons, self.h2_weapons, self.vehicle_weapons = every[:8], every[8:8 + nh2], every[8 + nh2:]   # v6: the vehicle weapons follow the kinds
        assert nvw == nw - 8 - nh2
        self.triggers = [d[to + 192 * i: to + 192 * (i + 1)] for i in range(nt)]
        self.grenades = [struct.unpack_from(ex.GRENADE, d, go + 76 * i) for i in range(ng)]
        self.variants = {v[0]: v for v in (struct.unpack_from(ex.VARIANT, d, vo + 144 * i) for i in range(nv))}
        self.items = {i[0]: i for i in (struct.unpack_from(ex.ITEM, d, io + 16 * k) for k in range(ni))}
        self.projectiles = [struct.unpack_from(ex.PROJECTILE, d, po + 200 * i) for i in range(npj)]
        self.responses = [struct.unpack_from(ex.RESPONSE, d, ro + 60 * i) for i in range(nr)]
        self.difficulty = struct.unpack_from(ex.DIFFICULTY, d, dfo)
        self.aifire = [struct.unpack_from(ex.AIFIRE, d, afo + struct.calcsize(ex.AIFIRE) * i) for i in range(nv)]
        self.damages = [struct.unpack_from(ex.DAMAGE, d, dmo + struct.calcsize(ex.DAMAGE) * i) for i in range(ndm)]
        self.projdmg = [struct.unpack_from(ex.PROJDMG, d, pdo + 4 * i) for i in range(npj)]
        self.bodies = [struct.unpack_from(ex.BODY, d, bdo + 512 * i) for i in range(nbd)]
        self.melee = [struct.unpack_from(ex.MELEE, d, mo + 40 * i) for i in range(8)]   # the eight kinds only
        self.melee_sounds = struct.unpack_from(ex.MELEE_MATERIALS, d, mo + 40 * (8 + nh2))
        self.melee_off = mo
        assert mo == bdo + 512 * nbd   # the melee block follows the bodies
        assert vfo == mo + 40 * (8 + nh2) + 132 and mto == vfo + struct.calcsize(ex.AIFIRE) * nvw and so == mto + 228 * nmt   # v6 blocks
        self.vfire = [struct.unpack_from(ex.AIFIRE, d, vfo + struct.calcsize(ex.AIFIRE) * i) for i in range(nvw)]
        self.mounts = [struct.unpack_from(ex.MOUNT, d, mto + 228 * i) for i in range(nmt)]
        self.trigger_sounds = struct.unpack_from("<%dI" % nt, d, so)
        self.super_sounds = struct.unpack_from("<%dI" % npj, d, so + 4 * nt)
        # v18: a shock row per projectile ends the sounds
        shock_size = struct.calcsize(ex.SHOCK) if version >= 18 else 0
        shocks_at = so + 4 * (nt + npj)
        self.shocks = [struct.unpack_from(ex.SHOCK, d, shocks_at + shock_size * i)
                       for i in range(npj)] if shock_size else []
        # v19: a card row per trigger, then a glow and a smoke card per projectile
        card_size = struct.calcsize(ex.CARD) if version >= 19 else 0
        cards_at = shocks_at + shock_size * npj
        self.cards = [struct.unpack_from(ex.CARD, d, cards_at + card_size * i)
                      for i in range(nt + 2 * npj)] if card_size else []
        # v20: one detonation effect tag per projectile ends the sounds, after the card rows
        effect_at = cards_at + card_size * (nt + 2 * npj)
        self.effect_tags = []
        effect_bytes = 0
        if version >= 20:
            self.effect_tags = list(struct.unpack_from("<%dI" % npj, d, effect_at))
            effect_bytes = struct.calcsize("<%dI" % npj)
        assert dfn_off == effect_at + effect_bytes   # v7: the defense block follows
        self.defenses = [struct.unpack_from(ex.DEFENSE, d, dfn_off + 76 * i) for i in range(ndef)]
        assert appear_off == dfn_off + 76 * ndef and tint_off == appear_off + 16 * nv   # v8: appear (per variant), then the tints
        self.appear = [struct.unpack_from(ex.APPEAR, d, appear_off + 16 * i) for i in range(nv)]
        self.tints = [struct.unpack_from(ex.TINT, d, tint_off + 72 * i) for i in range(ntint)]
        assert pick_off == tint_off + 72 * ntint and palette_off == pick_off + 8 * nv   # v9: the picks (per variant), then the palette
        self.picks = [struct.unpack_from(ex.CCPICK, d, pick_off + 8 * i) for i in range(nv)]
        self.palette = [struct.unpack_from(ex.PALETTE, d, palette_off + 8 * i) for i in range(npal)]
        self.end = palette_off + 8 * npal
        self.spatter_count = 0
        self.spatter_links, self.spatter = [], []
        if version >= 11:   # v11: the spatter link (per projectile x body column, 2 B), then the spatter rows (12 B); the file ends after them
            slo, sro, snum, _pad6 = h[47:51]
            assert slo == palette_off + 8 * npal and sro == slo + 2 * npj * ex.SPATTER_COLUMNS
            self.spatter_count = snum
            self.spatter_links = [struct.unpack_from(ex.SPATTER_LINK, d, slo + 2 * i) for i in range(npj * ex.SPATTER_COLUMNS)]
            self.spatter = [struct.unpack_from(ex.SPATTER, d, sro + 12 * i) for i in range(snum)]
            self.end = sro + 12 * snum
        self.percep = []
        if version >= 14:   # v14: one 52 B perception row per variant after the spatter rows (src/weapon.h wpn_percep_t), v15 60 B (+ grenade_dive, dive_distance; a v14 row reads 0 there); the file ends after them
            percep_off = h[51]
            assert percep_off == self.end
            stride = 60 if version >= 15 else 52
            self.percep = [struct.unpack_from(ex.PERCEP if version >= 15 else ex.PERCEP_V14, d, percep_off + stride * i) + (() if version >= 15 else (0.0, 0.0)) for i in range(nv)]
            self.end = percep_off + stride * nv
        if self.h2_off:   # the Halo 2 trailer ends the file
            assert self.h2_off == self.end
            self.end = self.h2_off + H2_ROW * nh2 + H2_VITALS + H2_BLASTS
            if len(d) > self.end:   # #581: the Halo 2 scopes (tools/assets/h2_scopes.py section); a file baked before them ends here
                magic, size = d[self.end:self.end + 4], struct.unpack_from("<I", d, self.end + 4)[0]
                assert magic == b"SCP1" and size % 4 == 0
                self.end += size
            if len(d) > self.end:   # #582: the Halo 2 camera section (mp_h2_weapons.cam_section); a file baked before it ends here
                magic, size = d[self.end:self.end + 4], struct.unpack_from("<I", d, self.end + 4)[0]
                assert magic == b"CAM1" and size % 4 == 0
                self.end += size
            if len(d) > self.end:   # #583: the Halo 2 lunge section (mp_h2_weapons.lunge_section); a file baked before it ends here
                magic, size = d[self.end:self.end + 4], struct.unpack_from("<I", d, self.end + 4)[0]
                assert magic == b"LNG1" and size == 8 + 32 * nh2
                self.end += size
            # the Halo 2 rumble (mp_h2_weapons.rumble_section): head, 16 B rows,
            # 4 B a kind, 4 B a projectile
            if len(d) > self.end:
                magic, size, rows, _first, count = struct.unpack_from("<4sI3H", d, self.end)
                body = 16 + 16 * rows + 4 * nh2 + 4 * count
                assert magic == b"RMB1" and size == body + (-body % 4)
                self.end += size
        self.variant_tags = sorted(self.variants)   # the variant block is sorted by tag; aifire[i] is variant_tags[i]

    def trigger(self, weapon, index=0):
        t = self.triggers[self.weapons[weapon][6] + index]   # first_trigger
        head = struct.unpack_from(ex.TRIGGER, t, 0)
        effects = [struct.unpack_from(ex.EFFECT, t, 128 + 32 * e) for e in range(2)]
        return head, effects

    def projectile(self, weapon, index=0):
        """The projectile record of a weapon's trigger (head[26] is projectile_def)."""
        head, _ = self.trigger(weapon, index)
        return self.projectiles[head[26]] if head[26] != 0xFFFF else None

    def response(self, projectile, material):
        return self.responses[projectile[-33:][material]]

    def spatter_of(self, projectile_index, material, potential=0):
        """The spatter row (SPATTER fields) of a projectile's material response: None when the material has no blood column (not a body
        material), when its effect has none, and in a v10 file (no links)."""
        if not self.spatter_links:
            return None
        column = ex.SPATTER_COLUMN[material]
        if column == ex.NO_COLUMN:
            return None
        link = self.spatter_links[projectile_index * ex.SPATTER_COLUMNS + column][potential]
        return None if link == ex.NO_SPATTER else self.spatter[link]

    def diff(self, row):
        """The four values [easy, normal, hard, impossible] of a difficulty row by its tag name."""
        i = ex.DIFF_ROWS.index(row)
        return list(self.difficulty[4 * i:4 * i + 4])

    def fire(self, variant_tag):
        """Named AI fire fields of an actor variant (the aifire block, ex.AIFIRE)."""
        f = self.aifire[self.variant_tags.index(variant_tag)]
        floats = f[7:59]
        names = ("body_vitality", "shield_vitality", "maximum_firing_range", "rate_of_fire", "projectile_error", "first_burst_delay_lo",
                 "first_burst_delay_hi", "new_target_pattern_time", "target_track_fraction", "target_lead_fraction",
                 "weapon_damage_modifier", "damage_per_second", "special_damage_modifier", "special_projectile_error",
                 "burst_origin_radius", "burst_origin_angle", "burst_return_lo", "burst_return_hi", "burst_return_angle",
                 "burst_duration_lo", "burst_duration_hi", "burst_separation_lo", "burst_separation_hi", "burst_max_angular_velocity",
                 "new_target", "moving", "berserk", "melee_range", "melee_abort_range", "berserk_melee_range", "berserk_melee_abort_range",
                 "melee_attack_delay", "grenade_chance", "grenade_check_time", "encounter_grenade_timeout",
                 "grenade_stimulus", "grenade_trajectory", "grenade_min_enemies", "grenade_enemy_radius", "grenade_velocity", "grenade_range_lo", "grenade_range_hi",
                 "grenade_collateral_radius")
        out = dict(firing_tag=f[0], body=f[1], combat_range_cwu=f[2], gp_kind=f[3], special_fire_mode=f[4], defense=f[59])
        i = 0
        for name in names:
            if name in ("new_target", "moving", "berserk"):
                out[name] = tuple(floats[i:i + 4])
                i += 4
            else:
                out[name] = floats[i]
                i += 1
        assert i == 52
        return out

    def body(self, index):
        """Named fields of a collision body (ex.BODY): header values, materials [(type, flags, leak, shield, body, z_lo, z_hi)],
        bands per view [[(z_lo, material)]]."""
        b = self.bodies[index]
        count, bands = b[16], []
        mats = [b[22 + 7 * m: 29 + 7 * m] for m in range(count)]
        for v in range(ex.BODY_VIEWS):
            base = 78 + 16 * v
            bands.append([(b[base + 2 * k], b[base + 2 * k + 1]) for k in range(b[18 + v])])
        return dict(coll_tag=b[0], max_body=b[1], max_shield=b[2], recharge_velocity=b[3], recharge_time=b[4], stun_time=b[5],
                    min_stun=b[6], failure_threshold=b[7], failure_leak=b[8], friendly_resistance=b[9], standing=b[10], crouching=b[11],
                    flags=b[12], shield_material=b[13], indirect=b[14], failure_function=b[15], head=b[17], materials=mats, bands=bands)

    def modifier(self, projectile_index, material, slot=0):
        """material_modifiers[material] of one of a projectile's damage effects (slot: impact, attached, area, super), None when absent."""
        d = self.projdmg[projectile_index][slot]
        return None if d == 255 else self.damages[d][3 + material]


@unittest.skipUnless(WEAPONS.exists(), "weapons.bin not built")
class WeaponsBinTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        b = Bin(WEAPONS)
        cls.bin = b
        cls.data, cls.header, cls.weapons, cls.triggers = b.data, b.header, b.weapons, b.triggers
        cls.grenades, cls.variants, cls.items = b.grenades, b.variants, b.items

    def trigger(self, weapon, index=0):
        return self.bin.trigger(weapon, index)

    def test_layout(self):
        skip_before_sword(self, WEAPONS)
        magic, version, nw, nt, ng, nv, ni, wo, to, go, vo, io, npj, nr, po, ro = self.header[:16]
        # v11 (the spatter blocks) once assets_build is rebuilt; v10 until then
        self.assertIn(version, (10, 11, 12, 13, 14, 15, 16, 17, 18, 19))
        self.assertEqual((magic, nw, ng), (b"DCWP", 11, 2))   # + campaign sword kind
        self.assertEqual(len(self.data), self.bin.end)                           # the blocks follow each other exactly
        self.assertEqual(wo, struct.calcsize(ex.HEADER if version >= 14 else ex.HEADER_V13 if version >= 11 else ex.HEADER_V10))
        self.assertEqual([w[0] for w in self.weapons], [2136, 1164, 2747, 2512, NONE, NONE, NONE, NONE])   # record index = WPN_* kind
        self.assertNotIn(1485, [w[0] for w in self.weapons])                     # vehicle weapons stay out
        self.assertEqual(sorted(self.variants), list(self.variants))

    def test_missing_weapons_are_zeroed(self):
        for w in self.weapons[4:]:   # a10 has no sniper, shotgun, rocket launcher or needler
            self.assertEqual((w[0], w[1], w[5], w[25], w[26], w[27], w[59]), (NONE, b"\0\0\0\0", 0, NONE, NONE, NONE, NONE))
            self.assertEqual(w[34:46], (0,) * 12)
            self.assertEqual(w[46:58], (NONE,) * 12)
            self.assertEqual(w[60], 0)   # no zoom

    def test_magazine_weapons(self):
        pistol, rifle = self.weapons[0], self.weapons[1]
        # rounds_total_initial, rounds_total_maximum, rounds_loaded_maximum, recoil ticks
        self.assertEqual((pistol[8], pistol[9], pistol[10], pistol[14]), (60, 120, 12, 5))
        self.assertEqual((rifle[8], rifle[9], rifle[10], rifle[14]), (240, 600, 60, 0))
        fp_ticks = lambda w: w[34:46]
        fp_sound = lambda w: w[46:58]
        self.assertEqual((fp_ticks(pistol)[0], fp_sound(pistol)[0]), (67, 2151))   # reload while empty: 66 ticks
        self.assertEqual((fp_ticks(rifle)[0], fp_sound(rifle)[0]), (87, 1209))
        # fp model, hud interface, ammo equipment, ammo rounds, model
        self.assertEqual((pistol[25], pistol[27], pistol[31], pistol[32], pistol[59]), (2144, 2152, 2127, 120, 29))
        self.assertEqual((rifle[25], rifle[27], rifle[31], rifle[32], rifle[59]), (1206, 1212, 1223, 240, 1165))
        head, effects = self.trigger(0)
        self.assertAlmostEqual(head[1], 3.5)
        self.assertEqual((effects[0][3], effects[0][5]), (2190, 2199))   # fire, empty sound
        self.assertEqual(head[-2], 1)                                      # hitscan
        self.assertEqual(head[34], 25.0)                                   # damage_min
        self.assertEqual(fp_ticks(rifle)[ex.FP_SLOTS.index(11)], 11)       # the rifle's put-away clip
        self.assertEqual(fp_ticks(pistol)[ex.FP_SLOTS.index(11)], 0)
        self.assertEqual((pistol[60], pistol[62], pistol[63]), (1, 2.0, 2.0))   # the pistol zooms once, at 2x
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
        self.assertEqual(head[-2], 0)                                       # bolts are projectiles
        head, _ = self.trigger(2, 1)
        self.assertAlmostEqual(head[23], 1.0, places=5)
        head, _ = self.trigger(3)
        self.assertEqual((head[1], head[2]), (7.0, 10.0))
        self.assertAlmostEqual(head[23], 0.08, places=5)

    def test_grenades(self):
        frag, plasma = self.grenades
        self.assertEqual((frag[0], frag[1], frag[2]), (2112, 3023, 0))
        self.assertEqual((frag[5], frag[6], frag[11], frag[13]), (1.5, 0.5, 2122, 2.5))   # arming, timer, damage, radius
        self.assertEqual((frag[17], frag[18], plasma[18]), (1617, 5, 6))   # explosion sound; projectile defs (after the 5 weapon ones)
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
        self.assertEqual((v[1], v[15], v[17:21]), (2410, 4, (447, 566, 805, 923)))
        v = self.variants[1745]   # captain: unarmed
        self.assertEqual((v[3], name(v[-1]), v[15]), (NONE, "", 0))
        self.assertEqual(len(self.variants), 14)

    def test_items(self):
        kinds = {m: (i[2], i[3], i[4], i[6]) for m, i in self.items.items()}
        messages = {m: i[7] for m, i in self.items.items()}
        # hud item message strings: pistol 20, its ammo 21 (+1, hud.c:759), rifle 4 / 5, frag 2, health 36, over shield 38
        self.assertEqual([messages[m] for m in (29, 2128, 1165, 1224, 2113, 2096, 2103)], [20, 21, 4, 5, 2, 36, 38])
        self.assertEqual([w[33] for w in self.weapons], [20, 4, 6, 22, 0, 0, 0, 0])
        self.assertEqual(kinds[2128], (ex.ITEM_AMMO, 0, 0xFF, 120))     # pistol ammo: the magazine object's 120 rounds
        self.assertEqual(kinds[1224], (ex.ITEM_AMMO, 1, 0xFF, 240))
        self.assertEqual(kinds[2113], (ex.ITEM_GRENADE, 0xFF, 0, 1))     # one grenade per pickup
        self.assertEqual(kinds[2103][0], ex.ITEM_SHIELD)
        self.assertEqual(kinds[2096], (ex.ITEM_HEALTH, 0xFF, 0xFF, 100))
        self.assertEqual(kinds[29], (ex.ITEM_WEAPON, 0, 0xFF, 48))
        self.assertEqual(kinds[1165], (ex.ITEM_WEAPON, 1, 0xFF, 180))

    def test_projectiles(self):
        b = self.bin
        self.assertEqual((len(b.projectiles), len(b.responses)), (10, 75 if b.version >= 16 else 54))   # v16: + the decal size responses (F-DECAL-SIZES); v6: + the hog bullet, the tank shell and the tank bullet (cinematic vehicles)
        pistol, rifle, pp = b.projectile(0), b.projectile(1), b.projectile(2)
        self.assertEqual((pistol[0], pistol[5]), (2159, 40.0))
        self.assertAlmostEqual(pistol[2], 10.0, places=4)
        self.assertAlmostEqual(pistol[3], 10.0, places=4)
        self.assertEqual(rifle[0], 1231)
        self.assertAlmostEqual(rifle[2], 10.8, places=4)
        self.assertAlmostEqual(rifle[3], 10.8, places=4)
        self.assertEqual(b.trigger(1)[0][26], 1)                           # projectile_def indexes the projectile block
        self.assertEqual(b.projectile(2, 1)[0], 2805)                      # plasma pistol trigger 1: the charged bolt
        # bullets: glass (9) and leaves (29) are overpenetrated, a hunter shield (32) reflects, stone (2) disappears
        resp = b.response
        self.assertEqual([resp(pistol, m)[0] for m in (9, 29, 32, 2)], [3, 3, 2, 0])
        # the AR overpenetrates flesh (11, 13, 21) with 0.7 friction
        self.assertEqual([resp(rifle, m)[0] for m in (11, 13, 21)], [3, 3, 3])
        self.assertAlmostEqual(resp(rifle, 11)[12], 0.7, places=5)
        # plasma pistol bolt: 0.833 -> 0.5, gravity 0.1, a light and no model: an energy bolt
        self.assertAlmostEqual(pp[2], 0.8333333, places=5)
        self.assertAlmostEqual(pp[6], 0.1 * ex.GLOBAL_GRAVITY, places=9)
        self.assertEqual((pp[42], pp[40] != 0), (1, True))
        self.assertAlmostEqual(pp[7], (pp[2] ** 2 - pp[3] ** 2) / (2 * (pp[16] - pp[15])), places=6)   # projectiles.c:1113
        # frag grenade: arming 1.5 s = 45 ticks, timer after the first bounce, area 80 / 120 / 120 inside 1.5 to 2.5 wu, core 0.4
        frag = b.projectiles[b.grenades[0][18]]
        self.assertEqual((frag[0], frag[1], frag[41], frag[42]), (3023, 2, 1, 3))   # timer starts after the first bounce (1)
        self.assertAlmostEqual(frag[12], 1.0 / 45.0, places=6)
        self.assertEqual([round(x, 3) for x in frag[24:30]], [80.0, 120.0, 120.0, 1.5, 2.5, 0.4])
        self.assertEqual(frag[30], 32)
        stone = resp(frag, 2)
        self.assertEqual((stone[0], round(stone[13], 3), round(stone[14], 3)), (2, 0.7, 0.8))   # reflect, friction 0.7 / 0.8
        plasma = b.projectiles[b.grenades[1][18]]
        self.assertAlmostEqual(plasma[13], 1.0 / 60.0, places=6)           # timer 2.0 s
        self.assertEqual([round(x, 3) for x in plasma[21:24]], [80.0, 120.0, 120.0])   # attached damage to the parent

    def test_actor_weapons(self):
        b = self.bin
        elite = b.variants[2412]   # elite minor plasma rifle
        self.assertEqual((elite[23], elite[25]), (4, 15.0))                # ai_trigger = the plasma rifle's trigger, 15 wu/s
        self.assertIn(elite[24], (0, 2513))                                # held_model: the plasma rifle's model (0: exported before held_model)
        self.assertEqual(b.variants[2648][23], 2)                          # grunt plasma pistol
        self.assertEqual(b.variants[2406][23], 0)                          # crewman pistol
        self.assertEqual(b.variants[1745][23], 0xFFFF)                     # captain: unarmed
        self.assertEqual(len(b.triggers), 8)                               # a10 has no actor weapon of its own; v6: + hog gun 1, scorpion cannon 2


def near(a, b, tol=1e-5):
    return abs(a - b) <= tol


@unittest.skipUnless(WEAPONS.exists(), "weapons.bin not built")
class WeaponsBinV4Tests(unittest.TestCase):
    """The v4 blocks of the a10 weapons.bin against the numbers of the real tags (matg, actv, jpt!, coll)."""

    @classmethod
    def setUpClass(cls):
        cls.bin = Bin(WEAPONS)

    def assertRow(self, row, expected):
        for got, want in zip(self.bin.diff(row), expected):
            self.assertAlmostEqual(got, want, places=5, msg=row)

    def test_melee(self):
        b = self.bin
        pistol, rifle = b.melee[0], b.melee[1]
        # (damage sound, animation sound, damage min / lo / hi, response min / lo / hi, damage idx, response idx, frames, key frame, sound frame)
        self.assertEqual(pistol[:2], (2142, 2148))
        self.assertEqual([round(x, 3) for x in pistol[2:8]], [40.0, 50.0, 60.0, 0.0, 0.0, 0.0])
        self.assertEqual(pistol[10:12], (45, 4))
        self.assertEqual(rifle[:2], (1202, 1210))
        self.assertEqual(rifle[10:12], (37, 3))
        self.assertEqual([m[10] for m in b.melee[4:]], [0, 0, 0, 0])                           # a10 has no sniper, shotgun, rocket launcher or needler
        self.assertEqual(b.melee_sounds[0], 3133)
        self.assertEqual(b.melee_sounds[32], NONE)                                             # hunter shield: no sound
        self.assertLess(pistol[8], len(b.damages))                                             # its jpt! is in the damage block
        self.assertEqual(b.damages[pistol[8]][0], 2)                                           # side effect 2 (lethal to the unsuspecting), kept as baked

    def test_header_and_sizes(self):
        b = self.bin
        self.assertEqual((struct.calcsize(ex.HEADER_V10), struct.calcsize(ex.HEADER_V13), struct.calcsize(ex.HEADER), struct.calcsize(ex.PERCEP)), (144, 156, 164, 60))   # v11: + spatter_link_off, spatter_off, spatter_count, pad; v14: + percep_off, pad x 2; v15: the row is 56 B (v14 52)
        self.assertEqual(struct.calcsize(ex.SPATTER), 12)   # v11: the 12 B packed row (was 32 B)
        self.assertEqual([struct.calcsize(f) for f in (ex.DIFFICULTY, ex.AIFIRE, ex.DAMAGE, ex.PROJDMG, ex.BODY)], [320, 224, 164, 4, 512])
        self.assertEqual((len(b.aifire), len(b.variants), len(b.projdmg), len(b.projectiles)), (14, 14, 10, 10))
        self.assertEqual((len(b.damages), len(b.bodies), b.player_body), (20, 6, 5))   # 8 of the projectiles, 8 more: the melee jpt!s, 3 the vehicle projectiles and the run-over (v6)
        # 20: the detonation effect tags; 19: the card rows; 18: the shock rows;
        # 17: the trigger's rounds_between_tracers byte;
        # 16: the decal size bytes (F-DECAL-SIZES)
        self.assertEqual((ex.VERSION, struct.calcsize(ex.PERCEP_V14)), (20, 52))
        self.assertEqual([struct.calcsize(f) for f in (ex.MELEE, ex.MELEE_MATERIALS)], [40, 132])

    def test_difficulty_rows(self):
        self.assertRow("enemy damage", (0.3, 1.0, 1.4, 1.8))
        self.assertRow("enemy vitality", (0.6, 1.0, 1.2, 1.4))
        self.assertRow("enemy shield", (0.6, 1.0, 1.2, 1.4))
        self.assertRow("enemy recharge", (0.5, 1.0, 1.5, 2.0))
        self.assertRow("friend vitality", (0.8, 1.0, 1.2, 1.4))
        self.assertRow("friend shield", (0.8, 1.0, 1.2, 1.4))
        self.assertRow("friend recharge", (0.5, 1.0, 1.5, 2.0))
        self.assertRow("rate of fire", (0.8, 1.0, 1.2, 1.5))
        self.assertRow("projectile error", (0.75, 1.0, 0.8, 0.5))
        self.assertRow("burst error", (1.25, 1.0, 0.8, 0.5))
        self.assertRow("new target delay", (1.4, 1.0, 0.6, 0.3))
        self.assertRow("burst separation", (1.2, 1.0, 0.8, 0.5))
        self.assertRow("guidance vs player", (0.5, 0.5, 0.75, 1.0))
        self.assertRow("grenade chance scale", (0.2, 1.0, 1.5, 2.0))
        self.assertRow("grenade timer scale", (1.2, 1.0, 0.8, 0.5))
        self.assertRow("melee delay base", (1.5, 0.0, 0.0, 0.0))
        self.assertRow("melee delay scale", (2.0, 1.0, 0.8, 0.5))
        self.assertRow("major upgrade", (0.15, 0.25, 0.5, 0.75))
        self.assertRow("major upgrade 1", (0.05, 0.1, 0.3, 0.5))
        self.assertRow("major upgrade 2", (0.25, 0.5, 0.75, 1.0))
        self.assertEqual(len(ex.DIFF_ROWS), 20)

    def test_every_a10_variant(self):
        """The numbers of the a10 actv tags (docs/archive/campaign/CAMPAIGN_RUNTIME.md aim research), field for field."""
        b = self.bin
        deg = math.radians
        grunt_minor = b.fire(2648)
        self.assertEqual((grunt_minor["firing_tag"], grunt_minor["gp_kind"], grunt_minor["special_fire_mode"]), (2648, 2, 0))
        self.assertTrue(all(near(a, e) for a, e in ((grunt_minor["rate_of_fire"], 5.0), (grunt_minor["projectile_error"], deg(3.0)),
                                                    (grunt_minor["weapon_damage_modifier"], 0.5), (grunt_minor["body_vitality"], 30.0),
                                                    (grunt_minor["shield_vitality"], 0.0), (grunt_minor["first_burst_delay_lo"], 0.5),
                                                    (grunt_minor["first_burst_delay_hi"], 0.9), (grunt_minor["burst_origin_radius"], 0.4),
                                                    (grunt_minor["burst_return_angle"], deg(15.0)), (grunt_minor["burst_duration_hi"], 0.7),
                                                    (grunt_minor["burst_separation_lo"], 1.2), (grunt_minor["new_target_pattern_time"], 11.0))))
        self.assertEqual([round(x, 4) for x in grunt_minor["new_target"]], [1.0, 1.25, 0.75, 2.0])
        self.assertEqual([round(x, 4) for x in grunt_minor["moving"]], [0.75, 0.0, 0.0, 2.0])
        expected = {   # tag: (rof, error degrees, damage modifier, body, shield, origin radius, first delay hi)
            2873: (6.0, 1.0, 0.5, 60.0, 0.0, 0.3, 0.6),            # grunt major
            2412: (5.0, 1.5, 0.5, 100.0, 100.0, 0.3, 1.25),        # elite minor
            2644: (7.0, 1.0, 0.5, 100.0, 150.0, 0.2, 0.5),         # elite major
            2877: (7.0, 1.5, 0.5, 100.0, 100.0, 0.3, 1.25),        # elite minor ranged
            2408: (10.0, 2.0, 0.6, 60.0, 45.0, 0.25, 0.75),        # marine
            2410: (10.0, 2.0, 0.5, 75.0, 45.0, 0.25, 0.75),        # marine major
            2406: (0.0, 2.0, 0.5, 25.0, 0.0, 0.0, 0.0),            # crewman pistol
            1745: (0.0, 1.0, 0.0, 25.0, 0.0, 0.1, 0.75),           # captain
        }
        for tag, (rof, err, mod, body, shield, origin, delay) in expected.items():
            f = b.fire(tag)
            got = (f["rate_of_fire"], math.degrees(f["projectile_error"]), f["weapon_damage_modifier"], f["body_vitality"], f["shield_vitality"],
                   f["burst_origin_radius"], f["first_burst_delay_hi"])
            for g, e in zip(got, (rof, err, mod, body, shield, origin, delay)):
                self.assertAlmostEqual(g, e, places=3, msg=tag)
        elite = b.fire(2412)
        self.assertEqual((round(elite["burst_return_lo"], 4), round(elite["burst_return_hi"], 4)), (0.275, 0.5))
        self.assertEqual([round(x, 4) for x in elite["new_target"]], [0.75, 1.5, 0.75, 2.0])
        self.assertEqual([round(x, 4) for x in elite["berserk"]], [0.75, 0.75, 0.75, 3.0])
        self.assertEqual((elite["melee_range"], elite["melee_abort_range"], elite["berserk_melee_range"], elite["melee_attack_delay"]), (1.75, 2.0, 2.5, 5.0))
        self.assertEqual(b.fire(2644)["melee_attack_delay"], 4.0)
        # every variant: the variant block keeps the actv's own vitality, the aifire block the one the object gets (actors.c:2400)
        for tag in b.variant_tags:
            v, f = b.variants[tag], b.fire(tag)
            body = b.body(f["body"]) if f["body"] != 0xFFFF else None
            if v[13] > 0 or v[14] > 0:
                self.assertEqual((f["body_vitality"], f["shield_vitality"]), (v[13], v[14]), tag)
            else:
                self.assertEqual((f["body_vitality"], f["shield_vitality"]), (body["max_body"], body["max_shield"]) if body else (0.0, 0.0), tag)
            self.assertEqual(f["firing_tag"], tag)            # no a10 weapon carries `actor firing parameters`
            self.assertTrue(f["defense"] == 0xFF or f["defense"] < 4, tag)   # v7: the actr's defense row index, 0xFF none
        # 19b9298a (PANIC_ROWS_OFF_MAPS = (), tests/test_panic_rows_a10.py): a10 has no Jackal but its grunts and elites carry the panic rows: 5 of the 14 variants, 4 distinct rows
        rows = [self.bin.fire(tag)["defense"] for tag in b.variant_tags]
        self.assertEqual((len(rows), sum(r != 0xFF for r in rows), sorted({r for r in rows if r != 0xFF})), (14, 5, [0, 1, 2, 3]))

    def test_variant_vitality_is_not_zero(self):
        """docs/archive/feature/WEAPON_AUDIT.md claimed `variant vitality overrides are 0 in every a10 entry`; the actv tags hold real numbers."""
        got = {tag: (v[13], v[14]) for tag, v in self.bin.variants.items()}
        self.assertEqual(got[2408], (60.0, 45.0))
        self.assertEqual(got[2410], (75.0, 45.0))
        self.assertEqual(got[2412], (100.0, 100.0))
        self.assertEqual(got[2644], (100.0, 150.0))
        self.assertEqual(got[2648], (30.0, 0.0))
        self.assertEqual(got[2873], (60.0, 0.0))
        self.assertEqual(got[2406], (25.0, 0.0))
        self.assertTrue(all(g != (0.0, 0.0) for g in got.values()))

    def test_projectile_damage_modifiers(self):
        b = self.bin
        mat = {n: i for i, n in enumerate(ex.MATERIAL_NAMES)}
        self.assertEqual(len(ex.MATERIAL_NAMES), 33)
        self.assertEqual((mat["dirt"], mat["grunt"], mat["elite"], mat["cyborg armor"], mat["cyborg energy shield"], mat["human armor"],
                          mat["human skin"], mat["elite energy shield"], mat["hunter shield"]), (0, 11, 14, 21, 22, 23, 24, 30, 32))
        pistol, rifle, pp, charged, pr = (b.trigger(0)[0][26], b.trigger(1)[0][26], b.trigger(2, 0)[0][26], b.trigger(2, 1)[0][26], b.trigger(3)[0][26])
        # (projectile, material): modifier
        for (proj, name), want in {(pistol, "elite energy shield"): 0.8, (pistol, "jackal energy shield"): 0.0, (pistol, "cyborg armor"): 1.5,
                                   (pistol, "cyborg energy shield"): 1.0, (rifle, "elite energy shield"): 0.7, (rifle, "jackal energy shield"): 0.0,
                                   (pr, "elite energy shield"): 2.0, (pr, "cyborg armor"): 0.5, (pr, "cyborg energy shield"): 2.0,
                                   (pp, "elite energy shield"): 2.0, (pp, "cyborg armor"): 0.6, (pp, "cyborg energy shield"): 0.6,
                                   (charged, "elite energy shield"): 1.5, (charged, "human armor"): 0.2, (charged, "human skin"): 0.2}.items():
            self.assertAlmostEqual(b.modifier(proj, mat[name]), want, places=5, msg=(proj, name))
        # impact flags: the headshot bit on the pistol only (damage.c:226), unchanged in the projectile record, equal in the damage record
        self.assertEqual([b.projectiles[p][20] for p in (pistol, rifle, pp, charged, pr)], [2, 0, 4, 4, 2052])
        for i, p in enumerate(b.projectiles):
            d = b.projdmg[i][0]
            if d != 255:
                self.assertEqual(b.damages[d][2], p[20], i)
        self.assertEqual(b.damages[b.projdmg[charged][0]][0], 3)          # side effect EMP
        frag = b.grenades[0][18]
        self.assertEqual(b.projdmg[frag][:2], (255, 255))                  # a frag has no impact or attached damage, only the explosion
        self.assertNotEqual(b.projdmg[frag][2], 255)
        self.assertEqual(b.modifier(frag, mat["glass"], 2), 4.0)

    def test_bodies(self):
        b = self.bin
        player = b.body(b.player_body)
        self.assertEqual((player["max_body"], player["max_shield"], player["shield_material"]), (75.0, 75.0, 22))
        self.assertAlmostEqual(player["stun_time"], 6.0)
        self.assertAlmostEqual(player["recharge_time"], 4.0)
        self.assertAlmostEqual(player["recharge_velocity"], 1.0 / 120.0, places=6)
        self.assertEqual(player["min_stun"], 0.0)
        self.assertEqual({m[0] for m in player["materials"]}, {21})           # every cyborg material is `cyborg armor`
        self.assertEqual(sum(m[1] & 1 for m in player["materials"]), 1)
        elite = b.body(b.fire(2412)["body"])
        self.assertEqual((elite["max_body"], elite["max_shield"], elite["shield_material"]), (100.0, 100.0, 30))
        self.assertEqual([(m[0], m[1], m[2], m[3], round(m[4], 2)) for m in elite["materials"]],
                         [(14, 1, 0.0, 1.0, 1.0), (14, 0, 0.0, 1.0, 0.5), (14, 0, 0.0, 1.0, 1.0), (14, 0, 0.0, 1.0, 0.8)])   # head arms body legs
        head = elite["materials"][elite["head"]]
        self.assertTrue(0.69 < head[5] < 0.72 and 0.95 < head[6] <= 1.0, head)   # head surfaces from 0.70 of the standing height
        marine = b.body(b.fire(2408)["body"])
        self.assertEqual((marine["max_body"], marine["max_shield"], marine["shield_material"]), (50.0, 50.0, 23))
        self.assertEqual([(m[0], m[1], round(m[2], 2), round(m[3], 2), round(m[4], 2)) for m in marine["materials"]],
                         [(24, 1, 0.2, 1.0, 1.0), (23, 0, 0.2, 1.0, 1.0), (23, 0, 0.2, 0.8, 0.8)])
        grunt = b.body(b.fire(2648)["body"])
        self.assertEqual((grunt["max_body"], grunt["max_shield"], grunt["shield_material"]), (40.0, 0.0, 0))
        self.assertEqual([(m[0], m[1], m[3], round(m[4], 2)) for m in grunt["materials"]], [(11, 1, 0.0, 1.0), (11, 0, 0.0, 0.8), (11, 0, 0.0, 1.0)])
        self.assertTrue(0.6 < grunt["materials"][0][5] < 0.7)
        for index in range(len(b.bodies)):
            body = b.body(index)
            for view in body["bands"]:
                self.assertEqual([z for z, _ in view], sorted(z for z, _ in view))
                self.assertTrue(all(m < len(body["materials"]) for _, m in view))
                self.assertTrue(not view or view[0][0] == -1.0)

    def test_actor_projectile_damage_path(self):
        """The data a stage-2 AI fire model multiplies: elite plasma rifle bolt 12-14 x modifier 0.5, against the cyborg."""
        b = self.bin
        bolt = b.projectiles[b.trigger(3)[0][26]]
        self.assertEqual((bolt[17], bolt[18], bolt[19]), (10.0, 12.0, 14.0))
        self.assertEqual(b.fire(2412)["weapon_damage_modifier"], 0.5)


class ExporterUnitTests(unittest.TestCase):
    """export_weapons.py pieces that no shipped map exercises: the weapon's firing parameters, the vitality fallback, the height bands."""

    class Node(dict):
        def keys(self):
            return list(super().keys())

    class Tag:
        def __init__(self, index, path, node):
            self.index, self.path, self.node = index, path, node

    def actv(self, **over):
        base = {"body vitality": 0.0, "shield vitality": 0.0, "actor definition": None, "melee range": 0.0, "melee abort range": 0.0,
                "berserk melee range": 0.0, "berserk melee abort range": 0.0, "grenade chance": 0.0, "grenade check time": 0.0,
                "encounter grenade timeout": 0.0, "maximum firing distance": 10.0, "rate of fire": 3.0, "projectile error": 0.01,
                "first burst delay time": (0.1, 0.2), "new target firing pattern time": 2.0, "target tracking": 0.5, "target leading": 0.25,
                "weapon damage modifier": 0.4, "damage per second": 0.0, "special damage modifier": 0.0, "special projectile error": 0.0,
                "burst origin radius": 0.3, "burst origin angle": 0.1, "burst return length": (0.2, 0.3), "burst return angle": 0.2,
                "burst duration": (0.5, 0.6), "burst separation": (1.0, 2.0), "burst angular velocity": 0.0, "special fire mode": 0}
        for prefix in ("new target", "moving", "berserk"):
            for s in ("burst duration", "burst separation", "rate of fire", "projectile error"):
                base[f"{prefix} {s}"] = 0.0
        base.update(over)
        return self.Node(base)

    def test_vitality_falls_back_to_the_collision_model_only_when_both_are_zero(self):
        body = {"max_body": 50.0, "max_shield": 25.0, "index": 3}
        for raw, want in (((0.0, 0.0), (50.0, 25.0)), ((30.0, 0.0), (30.0, 0.0)), ((0.0, 10.0), (0.0, 10.0)), ((60.0, 45.0), (60.0, 45.0))):
            tag = self.Tag(7, "characters\\grunt\\v", self.actv(**{"body vitality": raw[0], "shield vitality": raw[1]}))
            packed, info = ex.ai_fire_record(tag, tag, "characters\\grunt\\grunt", body)
            self.assertEqual((info["body_vitality"], info["shield_vitality"]), want, raw)
            f = struct.unpack(ex.AIFIRE, packed)
            self.assertEqual((f[7], f[8], f[1], f[3]), (want[0], want[1], 3, 2))     # floats start at 7; body index; gp_kind grunt
        packed, info = ex.ai_fire_record(tag, tag, "characters\\crewman\\crewman", None)
        self.assertEqual((struct.unpack(ex.AIFIRE, packed)[1], info["body"]), (0xFFFF, 0xFFFF))

    def test_the_weapons_firing_parameters_replace_the_ranged_combat_fields(self):
        variant = self.Tag(7, "v", self.actv(**{"rate of fire": 1.0, "melee range": 1.75, "grenade chance": 0.5, "body vitality": 30.0}))
        firing = self.Tag(9, "f", self.actv(**{"rate of fire": 9.0, "weapon damage modifier": 0.7, "melee range": 99.0, "grenade chance": 9.0}))
        _, info = ex.ai_fire_record(variant, firing, "characters\\elite\\elite", None)
        self.assertEqual((info["firing_tag"], info["firing_from_weapon"], info["rate_of_fire"], info["weapon_damage_modifier"]), (9, True, 9.0, 0.7))
        self.assertEqual((info["melee_range"], info["grenade_chance"], info["body_vitality"]), (1.75, 0.5, 30.0))   # melee, grenades, vitality: the variant's
        self.assertEqual(info["gp_kind"], 4)

    def test_gp_kind_follows_the_spawn_row_rule(self):
        """gp_kind is the kind of tools/assets/actor_kinds.py, the rule convert_campaign.py's spawn rows use (the Flood tokens come before "elite")."""
        tag = self.Tag(1, "v", self.actv())
        for path, kind in (("characters\\hunter\\hunter", 5), ("characters\\elite\\elite", 4), ("characters\\jackal\\jackal major", 3),
                           ("characters\\grunt\\grunt specops", 2), ("characters\\marine_armored\\marine_armored", 1), ("characters\\crewman\\crewman", 0),
                           ("characters\\floodcombat elite\\floodcombat elite", 6), ("characters\\floodcombat_human\\floodcombat_human", 6),
                           ("characters\\flood_infection\\flood_infection nopop", 7), ("characters\\floodcarrier\\floodcarrier", 8),
                           ("characters\\sentinel\\sentinel", 9), ("characters\\monitor\\monitor_no_light", 10)):
            self.assertEqual(ex.ai_fire_record(tag, tag, path, None)[1]["gp_kind"], kind, path)

    @staticmethod
    def plane(x, y0, y1, z0, z1, material):
        """A vertical rectangle facing +/- x as two triangles (material, (a, b, c))."""
        a, b, c, d = (x, y0, z0), (x, y1, z0), (x, y1, z1), (x, y0, z1)
        return [(material, (a, b, c)), (material, (a, c, d))]

    def test_height_bands(self):
        # legs 0-0.3 (material 2), torso 0.3-0.7 (material 1), head 0.7-1.0 (material 0), seen from the front at x = +0.1
        tris = []
        for x in (0.1, -0.1):
            tris += self.plane(x, -0.1, 0.1, 0.0, 0.3, 2) + self.plane(x, -0.1, 0.1, 0.3, 0.7, 1) + self.plane(x, -0.1, 0.1, 0.7, 1.0, 0)
        views, extents = ex.height_bands(tris, 1.0)
        step = 1.0 / ex.SLICES
        for view in (0, 3):
            self.assertEqual([m for _, m in views[view]], [2, 1, 0])
            self.assertEqual(views[view][0][0], -1.0)
            self.assertTrue(abs(views[view][1][0] - 0.3) <= step and abs(views[view][2][0] - 0.7) <= step, views[view])
        self.assertEqual({m: (round(lo, 3), round(hi, 3)) for m, (lo, hi) in extents.items()}, {2: (0.0, 0.3), 1: (0.3, 0.7), 0: (0.7, 1.0)})
        # a backpack (material 3) behind the torso and head at x = -0.2: the front view still sees torso and head, the back view the pack
        pack = self.plane(-0.2, -0.1, 0.1, 0.4, 0.9, 3)
        views, _ = ex.height_bands(tris + pack, 1.0)
        self.assertEqual([m for _, m in views[0]], [2, 1, 0])
        self.assertEqual([m for _, m in views[3]], [2, 1, 3, 0])            # the pack hides the torso and the lower head from behind
        # nothing: no bands, no extents
        self.assertEqual(ex.height_bands([], 1.0), ([[], [], [], []], {}))

    def test_merge_runs(self):
        runs = ex.merge_runs([1] * 10 + [2] + [3] * 10 + [1] * 5)
        self.assertEqual([r[0] for r in runs], [1, 3, 1])                   # the one-slice run is noise
        self.assertEqual(sum(r[2] for r in runs), 26)
        many = ex.merge_runs([i % 12 for i in range(48) for _ in range(4)][:ex.SLICES])
        self.assertLessEqual(len(many), ex.BODY_BANDS)
        self.assertEqual(sum(r[2] for r in many), ex.SLICES)


C40 = ROOT / "assets_build/c40/weapons.bin"


def fresh_weapons(map_name="a10"):
    """The weapons.bin the exporter makes now for a map, in memory (the map needs HALO_XISO in config/config.local). Nothing is written."""
    import halotags as ht
    iso = ht.config().get("HALO_XISO")
    if not iso or not os.path.exists(iso):
        raise unittest.SkipTest("HALO_XISO not configured")
    return ex.build(ht.load_map(map_name))[0]


def fresh_a10_weapons():
    return fresh_weapons("a10")


class FreshWeaponsBinTests(unittest.TestCase):
    """A fresh export (v11, the spatter blocks) of a10, pinned to the tags: the assault rifle bullet's blood in the body columns (grunt 11, hunter
    armour 12, elite 14, the Chief's armour 21, the shields 16 / 22 / 30, human skin 24) and none for a material with no column (hunter skin 13)."""

    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        path = Path(cls.dir.name) / "weapons.bin"
        path.write_bytes(fresh_a10_weapons())
        cls.bin = Bin(path)

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    def test_v14_perception_rows(self):
        import math
        b = self.bin
        self.assertEqual(len(b.percep), len(b.variants))   # one row per variant, parallel to them
        seeing = [r for r in b.percep if r[1] > 0.0]
        self.assertTrue(seeing, "some variant has an actr with a max vision distance")
        for r in b.percep:
            self.assertTrue(all(math.isfinite(v) and v >= 0.0 for v in r[1:]), r)   # the reader refuses anything else
            if r[1] == 0.0:
                self.assertEqual(r, (0,) + (0.0,) * 14)   # no actr: an all zero row, the port keeps its flat sensing

    def test_v11_layout(self):
        b = self.bin
        self.assertIn(b.version, (14, 15, 16, 17, 18, 19, 20))
        self.assertEqual(struct.calcsize(ex.HEADER), 164)
        self.assertEqual(b.header[0:2], (b"DCWP", b.version))
        self.assertEqual(len(b.data), b.end)
        self.assertEqual((struct.calcsize(ex.SPATTER), struct.calcsize(ex.SPATTER_LINK), ex.SPATTER_COLUMNS), (12, 2, 13))
        self.assertEqual((len(b.spatter_links), b.spatter_count), (len(b.projectiles) * ex.SPATTER_COLUMNS, len(b.spatter)))
        self.assertEqual(b.spatter_count, 53)                              # a10: 53 distinct rows after the quantise and the dedupe (c40, the largest, 84)

    def test_assault_rifle_bullet_blood(self):
        """(tint565, burst, trail, marker, burst radius, trail radius, decal radius, trail speed, trail life, decal reach): the sizes are u8 in
        1/100 wu, 1/100 wu, 1/100 wu, 1/20 wu/s, 1/50 s and 1/50 wu; marker 0 incident, 1 negative incident, 2 gravity, 3 normal, 4 reflection, 255 none."""
        b = self.bin
        bullet = b.trigger(1)[0][26]                                       # the assault rifle's trigger's projectile record (weapon 1)
        self.assertEqual(b.spatter_of(bullet, 11)[:10], (0x5DFB, 2, 12, 2, 8, 5, 19, 16, 112, 75))   # grunt: blue (90,190,222), gravity, decal 0.19 wu, reach 1.5 wu
        self.assertIsNone(b.spatter_of(bullet, 11, potential=1))                   # no potential effect
        self.assertEqual(b.spatter_of(bullet, 14)[:10], (0x50AA, 2, 12, 2, 8, 5, 19, 16, 112, 75))   # elite: dark magenta (82,20,82), the grunt's sizes
        self.assertEqual(b.spatter_of(bullet, 12)[:10], (0xFE55, 2, 12, 255, 5, 3, 0, 45, 56, 0))   # hunter armour: pale sparks, no splat
        self.assertEqual(b.spatter_of(bullet, 24)[:10], (0x8104, 2, 8, 2, 7, 5, 19, 35, 112, 75))   # human skin
        self.assertEqual(b.spatter_of(bullet, 20)[:10], (0x3364, 2, 8, 2, 16, 10, 19, 25, 112, 75))  # flood carrier form
        self.assertEqual(b.spatter_of(bullet, 21)[:10], (0xFE55, 2, 12, 1, 5, 3, 5, 45, 56, 100))  # the Chief's armour: the tag's pale peach (the engine draws it red: test_impact_fx.py)
        self.assertIsNone(b.spatter_of(bullet, 13))                                # hunter skin: not a body material, no column, no blood
        self.assertIsNone(b.spatter_of(bullet, 0))                                 # dirt
        # the shields: the Jackal (16) and the Elite (30) shields spray cyan energy sparks; the Chief's shield (22) yellow (RGB565 r5 g6 b5)
        self.assertEqual(b.spatter_of(bullet, 16)[:10], (0x777F, 1, 6, 255, 13, 8, 0, 0, 13, 0))
        self.assertEqual(b.spatter_of(bullet, 30)[:10], (0x777F, 1, 6, 255, 13, 8, 0, 0, 13, 0))
        self.assertEqual(b.spatter_of(bullet, 22)[:10], (0xFE6C, 2, 0, 255, 13, 0, 0, 0, 0, 0))
        for m, cyan in ((16, True), (30, True), (22, False)):
            rec = b.spatter_of(bullet, m)
            r, g, bl = rec[0] >> 11, (rec[0] >> 5) & 63, rec[0] & 31
            if cyan:
                self.assertTrue(bl > r and g > r, (m, r, g, bl))
            else:
                self.assertTrue(r > bl and g > bl, (m, r, g, bl))

    def test_the_colour_is_the_largest_non_white_entry(self):
        """export_weapons.py spatter_tint565 (the v11 fix): the largest non-white particle entry gives the colour, so the pistol's and the plasma rifle's
        Elite and Jackal rows are purple (their white trails no longer win), the plasma pistol's grunt row is its yellow, and a row whose entries are
        all white is white (0xFFFF). a10 projectiles: pistol 0, assault rifle 1, plasma pistol 2, plasma rifle 4 (trigger kinds 0..3)."""
        b = self.bin
        pistol, plasma_pistol, plasma_rifle = b.trigger(0)[0][26], b.trigger(2)[0][26], b.trigger(3)[0][26]
        self.assertEqual((pistol, plasma_pistol, plasma_rifle), (0, 2, 4))
        self.assertEqual(b.spatter_of(pistol, 14)[0], 0x70ED)              # elite: purple (114, 29, 106)
        self.assertEqual(b.spatter_of(pistol, 15)[0], 0x70ED)              # jackal: the same purple
        self.assertEqual(b.spatter_of(plasma_rifle, 14)[0], 0x500F)        # elite: purple (82, 0, 123)
        self.assertEqual(b.spatter_of(plasma_rifle, 15)[0], 0x500F)        # jackal: the same purple
        self.assertEqual(b.spatter_of(plasma_rifle, 12)[0], 0xD324)        # hunter armour: its largest non-white entry, orange-brown
        self.assertEqual(b.spatter_of(plasma_pistol, 11)[0], 0xFF41)       # grunt: the plasma pistol's yellow (255, 234, 8)
        self.assertEqual(b.spatter_of(plasma_rifle, 11)[0], 0xFFFF)        # grunt: every entry white, so white
        white = {(p, m) for p in range(len(b.projectiles)) for m in ex.SPATTER_COLUMN_MATERIALS
                 if (b.spatter_of(p, m) or (0,))[0] == 0xFFFF}
        self.assertEqual(white, {(4, 11), (4, 21), (7, 16), (7, 22)})   # the a10 rows whose every entry is white (projectile 7: a Jackal's and the Chief's shield)


class SpatterColumnTests(unittest.TestCase):
    """The blood columns (v11): the exporter's table and weapon.c's (wpn_spatter_column) are one table, and the columns are the materials gameplay.c
    can put on a body hit (its MAT_ enum: actor_material and the player's cyborg armour / shield)."""

    def test_columns_are_the_body_materials(self):
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        values = {name: int(v) for name, v in re.findall(r"\b(MAT_[A-Z_]+) = (\d+)", gp)}
        body = {"MAT_GRUNT", "MAT_HUNTER_ARMOR", "MAT_ELITE", "MAT_JACKAL", "MAT_JACKAL_SHIELD", "MAT_FLOOD", "MAT_FLOOD_CARRIER", "MAT_CYBORG_ARMOR",
                "MAT_CYBORG_SHIELD", "MAT_HUMAN_SKIN", "MAT_SENTINEL", "MAT_MONITOR", "MAT_ELITE_SHIELD"}
        self.assertEqual(set(ex.SPATTER_COLUMN_MATERIALS), {values[n] for n in body})
        self.assertEqual(ex.SPATTER_COLUMN_MATERIALS, (11, 12, 14, 15, 16, 19, 20, 21, 22, 24, 25, 26, 30))
        self.assertEqual(ex.SPATTER_COLUMNS, 13)

    def test_engine_table_equals_the_exporter(self):
        weapon = (ROOT / "src/weapon.c").read_text(encoding="utf-8")
        i = weapon.index("static const uint8_t spatter_columns[WPN_MATERIALS] = {")
        body = weapon[i:weapon.index("};", i)].split("{", 1)[1]
        table = [int(t, 0) for t in re.findall(r"0x[0-9A-Fa-f]+|\b\d+\b", body)]
        self.assertEqual(len(table), len(ex.SPATTER_COLUMN))
        self.assertEqual(table, ex.SPATTER_COLUMN)
        self.assertEqual(ex.NO_COLUMN, 0xFF)
        self.assertIn("#define WPN_SPATTER_COLUMNS 13", (ROOT / "src/weapon.h").read_text(encoding="utf-8"))

    def test_quantiser_and_static_bytes(self):
        """spatter_u8: a size in 1/step units, a non-zero size at least one unit; a quantised value past 255 raises (no silent clamp); only zero stays zero."""
        self.assertEqual([ex.spatter_u8(0.0, 100), ex.spatter_u8(0.001, 100), ex.spatter_u8(0.19, 100), ex.spatter_u8(2.19, 100)], [0, 1, 19, 219])
        self.assertEqual(ex.spatter_u8(2.55, 100), 255)                       # the last value that fits (2.55 x 100 rounds to 255)
        self.assertEqual(ex.spatter_u8(10.25, 20), 205)
        with self.assertRaises(ValueError) as cm:
            ex.spatter_u8(9.0, 100, "decal radius")
        self.assertIn("decal radius", str(cm.exception))
        self.assertIn("9.0", str(cm.exception))
        self.assertEqual(ex.MAX_SPATTER * struct.calcsize(ex.SPATTER) + ex.MAX_PROJECTILES * ex.SPATTER_COLUMNS * struct.calcsize(ex.SPATTER_LINK),
                         2160)   # the static spatter tables: 128 rows x 12 B + 24 projectiles x 13 columns x 2 B (F-DECAL-SIZES; 2,368 at 32 projectiles, 12,416 B before)

    def test_every_material_the_runtime_produces_has_a_column(self):
        """gameplay.c actor_material and the player's rule in find_hit name the materials a body hit can carry: each has a blood column
        (wpn_spatter_column), so a new return that is not a column fails here, not as a silent missing blood."""
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        values = {name: int(v) for name, v in re.findall(r"\b(MAT_[A-Z_]+) = (\d+)", gp)}
        start = gp.index("static unsigned actor_material(const gameplay_actor_t *a) {")
        body = gp[start:gp.index("\n}\n", start)]
        actor = set(re.findall(r"\bMAT_[A-Z_]+\b", body))
        self.assertTrue({"MAT_GRUNT", "MAT_HUMAN_SKIN", "MAT_ELITE_SHIELD"} <= actor, actor)   # the parse found the switch
        player_lines = [line for line in gp.splitlines() if "hit->material = g->player.shield > 0.0f" in line]
        self.assertEqual(len(player_lines), 1)
        player = set(re.findall(r"\bMAT_[A-Z_]+\b", player_lines[0]))
        self.assertEqual(player, {"MAT_CYBORG_SHIELD", "MAT_CYBORG_ARMOR"})
        for name in sorted(actor | player):
            material = values[name]
            self.assertIn(material, ex.SPATTER_COLUMN_MATERIALS, name)
            self.assertNotEqual(ex.SPATTER_COLUMN[material], ex.NO_COLUMN, name)


class SpatterConstantsTests(unittest.TestCase):
    """The exporter's spatter steps, caps and sentinels (export_weapons.py) are the C defines of src/weapon.h: the decode divides by the C ones,
    the exporter quantises by its own, so the two are pinned by a regex parse of the header."""

    PAIRS = (("RADIUS_STEP", "WPN_SPATTER_RADIUS_STEP"), ("SPEED_STEP", "WPN_SPATTER_SPEED_STEP"), ("TIME_STEP", "WPN_SPATTER_TIME_STEP"),
             ("REACH_STEP", "WPN_SPATTER_REACH_STEP"), ("SPATTER_BURST_CAP", "WPN_SPATTER_BURST_MAX"), ("SPATTER_TRAIL_CAP", "WPN_SPATTER_TRAIL_MAX"),
             ("MAX_SPATTER", "WPN_MAX_SPATTER"), ("SPATTER_COLUMNS", "WPN_SPATTER_COLUMNS"), ("NO_SPATTER", "WPN_NO_SPATTER"),
             ("NO_COLUMN", "WPN_NO_COLUMN"), ("DECAL_MARKER_NONE", "WPN_MARK_NONE"))

    @staticmethod
    def defines():
        text = (ROOT / "src/weapon.h").read_text(encoding="utf-8")
        out = {}
        for name, value in re.findall(r"^#define (WPN_[A-Z_]+)\s+(0x[0-9A-Fa-f]+|\d+(?:\.\d+)?)[uUfF]*\b", text, re.M):
            out[name] = float(int(value, 16)) if value.startswith("0x") else float(value)
        for name, value in re.findall(r"\b(WPN_[A-Z_]+) = (0x[0-9A-Fa-f]+|\d+)\b", text):   # an enum member (WPN_MARK_NONE)
            out[name] = float(int(value, 16)) if value.startswith("0x") else float(value)
        return out

    def test_steps_caps_and_sentinels_equal_the_c_defines(self):
        d = self.defines()
        for py_name, c_name in self.PAIRS:
            self.assertIn(c_name, d, c_name)
            self.assertEqual(float(getattr(ex, py_name)), d[c_name], (py_name, c_name))

    def test_decal_markers_follow_the_c_enum(self):
        text = (ROOT / "src/weapon.h").read_text(encoding="utf-8")
        enum = re.search(r"enum \{ (WPN_MARK_INCIDENT[^}]*)\}", text).group(1)
        names = [n.strip().split(" ")[0] for n in enum.split(",") if n.strip().startswith("WPN_MARK_") and "NONE" not in n]
        self.assertEqual(names, ["WPN_MARK_INCIDENT", "WPN_MARK_NEGATIVE_INCIDENT", "WPN_MARK_GRAVITY", "WPN_MARK_NORMAL", "WPN_MARK_REFLECTION"])
        self.assertEqual(ex.DECAL_MARKERS, tuple(n[len("WPN_MARK_"):].lower().replace("_", " ") for n in names))


def _obj(**kw):
    return SimpleNamespace(**kw)


def _tag(node):
    return _obj(index=1, path="t", node=node)


def _particle(count, radius, tint, lifespan=None):
    """A particle entry of an event: count, radius and velocity (a number or a pair), tint bounds (alpha first, as the tags store them)."""
    return {"count": count, "radius": radius, "velocity": 1.0, "tint lower bound": (1.0,) + tuple(tint), "tint upper bound": (1.0,) + tuple(tint),
            "particle type": _obj(tag=_tag({"lifespan": (lifespan, lifespan)})) if lifespan is not None else None}


def _effect(events, markers=("incident", "gravity")):
    """An effe dependency with the given events (each a dict of particles and parts) and its location markers."""
    return _obj(cls="effe", tag=_tag({"locations": [{"marker name": m} for m in markers], "events": list(events)}))


def _event(particles=(), parts=()):
    return {"particles": list(particles), "parts": list(parts)}


def _decal(location, radius, reach):
    """A deca part: its location index, the deca tag's radius, a unit radius modifier and the velocity upper bound (the decal reach)."""
    return {"type": _obj(cls="deca", tag=_tag({"radius": (radius, radius)})), "location": location, "radius modifier bounds": (1.0, 1.0),
            "velocity bounds": (0.0, reach)}


WHITE = (1.0, 1.0, 1.0)
PURPLE = (0.45, 0.1, 0.45)   # 14 / 6 / 14 in RGB565
PURPLE565 = (14 << 11) | (6 << 5) | 14


class SpatterRecordUnitTests(unittest.TestCase):
    """export_weapons.py spatter_record / spatter_tint565 / the dedupe, on a small fake effect: no HALO_XISO needed (the map tests skip without it)."""

    def test_the_colour_is_the_largest_non_white_entry(self):
        white_trail = _particle(6, 0.1, WHITE)
        purple_mist = _particle(1, 0.05, PURPLE)
        self.assertEqual(ex.spatter_tint565([white_trail, purple_mist]), PURPLE565)   # the white trail has the larger count: not its colour
        self.assertEqual(ex.spatter_tint565([purple_mist, white_trail]), PURPLE565)   # order does not matter
        packed = ex.spatter_record(_effect([_event([white_trail, purple_mist])]))
        self.assertEqual(struct.unpack(ex.SPATTER, packed)[0], PURPLE565)

    def test_white_only_when_every_entry_is_white_and_zero_without_entries(self):
        self.assertEqual(ex.spatter_tint565([_particle(6, 0.1, WHITE), _particle(1, 0.05, (0.985, 0.99, 1.0))]), 0xFFFF)   # >= 0.98 is white
        self.assertNotEqual(ex.spatter_tint565([_particle(6, 0.1, WHITE), _particle(1, 0.05, (0.97, 0.99, 1.0))]), 0xFFFF)  # 0.97 is not
        self.assertEqual(ex.spatter_tint565([]), 0)
        # a decal alone: no particle entry, so tint 0 (the engine's default colour); the row exists for the splat
        packed = ex.spatter_record(_effect([_event(parts=[_decal(0, 0.2, 1.5)])]))
        self.assertEqual(struct.unpack(ex.SPATTER, packed)[0], 0)
        self.assertEqual(struct.unpack(ex.SPATTER, ex.spatter_record(_effect([_event([_particle(6, 0.1, WHITE)])])))[0], 0xFFFF)

    def test_ties_keep_the_first_entry_unless_the_radius_is_larger(self):
        grunt_blue = (0.35, 0.75, 0.87)
        a, b = _particle(3, 0.1, PURPLE), _particle(3, 0.1, grunt_blue)
        self.assertEqual(ex.spatter_tint565([a, b]), ex.spatter_tint565([a]))              # full tie: the first wins
        big = _particle(3, 0.2, grunt_blue)
        self.assertEqual(ex.spatter_tint565([a, big]), ex.spatter_tint565([big]))          # equal count: the larger radius wins

    def test_quantise_rounds_to_the_step_and_keeps_a_non_zero_size(self):
        self.assertEqual([ex.spatter_u8(0.1234, 100), ex.spatter_u8(0.1267, 100), ex.spatter_u8(0.004, 100), ex.spatter_u8(0.0, 100)], [12, 13, 1, 0])
        self.assertEqual(ex.spatter_u8(1.0, 20), 20)
        self.assertEqual(ex.spatter_u8(12.75, 20), 255)
        with self.assertRaises(ValueError):
            ex.spatter_u8(12.8, 20, "trail speed")   # 256 units: past the u8

    def test_an_overflowing_size_raises_in_the_record(self):
        with self.assertRaises(ValueError) as cm:
            ex.spatter_record(_effect([_event(parts=[_decal(0, 3.0, 1.5)])]))
        self.assertIn("decal radius", str(cm.exception))
        self.assertIn("3.0", str(cm.exception))
        with self.assertRaises(ValueError) as cm:
            ex.spatter_record(_effect([_event([_particle(6, 2.6, PURPLE)])]))
        self.assertIn("trail radius", str(cm.exception))

    def test_counts_are_capped_and_the_trail_is_the_largest_count_above_two(self):
        packed = ex.spatter_record(_effect([_event([_particle(1, 0.05, PURPLE), _particle(2, 0.05, PURPLE), _particle(2, 0.05, PURPLE),
                                                    _particle(9, 0.1, PURPLE, lifespan=2.0), _particle(14, 0.1, PURPLE, lifespan=1.0)])]))
        fields = struct.unpack(ex.SPATTER, packed)   # tint, burst, trail, marker, burst r, trail r, decal r, speed, life, reach, pad
        self.assertEqual((fields[1], fields[2]), (ex.SPATTER_BURST_CAP, ex.SPATTER_TRAIL_CAP))   # 1 + 2 + 2 = 5 capped at 2; 14 capped at 12
        self.assertEqual(fields[8], round(1.0 * ex.TIME_STEP))   # the trail with the largest count (14) has life 1 s = 50 units

    def test_identical_rows_share_one_record_and_near_ones_do_after_the_quantise(self):
        reg = ex.Projectiles()
        eff = _effect([_event([_particle(6, 0.1234, PURPLE)])])
        same = _effect([_event([_particle(6, 0.1241, PURPLE)])])   # both quantise to 12 / 100 wu
        other = _effect([_event([_particle(6, 0.2, PURPLE)])])
        self.assertEqual(reg.spatter_index(eff), 0)
        self.assertEqual(reg.spatter_index(same), 0)
        self.assertEqual(reg.spatter_index(other), 1)
        self.assertEqual(len(reg.spatter), 2)
        self.assertEqual(reg.spatter_index(_effect([_event([])])), ex.NO_SPATTER)   # no particle entry and no decal part: no record
        self.assertIsNone(ex.spatter_record(None))


SPATTER_MAPS = {"a10": 53, "a30": 64, "a50": 62, "b30": 68, "b40": 73, "c10": 72, "c20": 72, "c40": 84, "d20": 76, "d40": 80}


def bin_of_bytes(data):
    """Bin for weapons.bin bytes (Bin reads a path, so a temporary file)."""
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "weapons.bin"
        path.write_bytes(data)
        return Bin(path)


class FreshSpatterEveryMapTests(unittest.TestCase):
    """Every shipped map exports with its spatter rows under the table (ex.MAX_SPATTER) after the quantise and the dedupe; the counts are pinned."""

    def test_every_map_fits(self):
        import halotags as ht
        iso = ht.config().get("HALO_XISO")
        if not iso or not os.path.exists(iso):
            self.skipTest("HALO_XISO not configured")
        for name, count in SPATTER_MAPS.items():
            b = bin_of_bytes(fresh_weapons(name))
            self.assertEqual(b.version, ex.VERSION, name)
            self.assertEqual(len(b.spatter), count, name)
            self.assertLessEqual(len(b.spatter), ex.MAX_SPATTER, name)
            for r in b.spatter:   # no size reached the clamp: no radius, speed, life or reach byte is 255 (the clamp would shorten it)
                self.assertTrue(all(v < 255 for v in r[4:10]), (name, r))


@unittest.skipUnless(C40.exists(), "c40 weapons.bin not built")
class C40WeaponsBinTests(unittest.TestCase):
    """c40 has all eight player weapons; the AI-only ones (fuel rod, sentinel beam) append their triggers."""

    @classmethod
    def setUpClass(cls):
        cls.bin = Bin(C40)

    def test_all_eight_present(self):
        b = self.bin
        self.assertEqual([w[0] for w in b.weapons], [1966, 2042, 1198, 895, 2085, 1884, 1818, 2344])
        self.assertEqual([w[5] for w in b.weapons], [1, 1, 2, 1, 1, 1, 1, 1])
        self.assertEqual([w[6] for w in b.weapons], [0, 1, 2, 4, 5, 6, 7, 8])
        self.assertEqual(len(b.triggers), 18)                              # 9 player triggers + sentinel beam + 2 fuel rods; v6: + 6 vehicle triggers
        # v6: + banshee bolt, fuel rod, turret bolt, ghost bolt, mortar, hog bullet; v16 (F-DECAL-SIZES): + the decal-only responses, 110
        self.assertEqual((len(b.projectiles), len(b.responses)), (19, 110 if b.header[1] >= 16 else 78))
        self.assertLessEqual(len(b.projectiles), ex.MAX_PROJECTILES)        # MAX_PROJECTILES, MAX_RESPONSES in src/weapon.c
        self.assertLessEqual(len(b.responses), ex.MAX_RESPONSES)
        self.assertEqual((ex.MAX_PROJECTILES, ex.MAX_RESPONSES), (24, 116))   # F-DECAL-SIZES (Lead / Parity): c40's 19 / 110 with room
        weapon_c = (ROOT / "src/weapon.c").read_text(encoding="utf-8")
        self.assertIn("#define MAX_PROJECTILES 24 ", weapon_c)
        self.assertIn("#define MAX_RESPONSES 116 ", weapon_c)

    def test_sniper(self):
        b = self.bin
        sniper = b.weapons[4]
        self.assertEqual((sniper[60], round(sniper[62], 3), round(sniper[63], 3)), (2, 2.0, 8.0))   # two zoom levels, 2x then 8x
        head, _ = b.trigger(4)
        self.assertEqual(head[-2], 1)                                      # hitscan
        proj = b.projectile(4)
        self.assertEqual((proj[0], round(proj[2], 3), proj[5]), (2121, 33.333, 1000.0))
        self.assertEqual(round(proj[17]), 101)
        self.assertEqual(b.response(proj, 11)[0], 3)                       # flesh is overpenetrated
        self.assertEqual(b.response(proj, 30)[0], 3)                       # and the elite energy shield
        self.assertEqual(sniper[34 + ex.FP_SLOTS.index(10)], 29)

    def test_shotgun(self):
        b = self.bin
        shotgun = b.weapons[5]
        head, _ = b.trigger(5)
        self.assertEqual((head[8], head[-2]), (15, 1))                     # 15 pellets per shot, still hitscan (cutoff 4.0)
        pellet = b.projectile(5)
        self.assertEqual((pellet[0], round(pellet[2], 3), round(pellet[3], 3)), (1919, 4.667, 3.333))
        self.assertEqual((pellet[15], pellet[16]), (1.5, 3.0))             # damage falls off between 1.5 and 3.0 wu
        self.assertAlmostEqual(pellet[7], (pellet[2] ** 2 - pellet[3] ** 2) / (2 * 1.5), places=5)
        # shotgun first person slots: enter 23, exit empty 24, exit full 25
        ticks = [shotgun[34 + ex.FP_SLOTS.index(s)] for s in (23, 24, 25)]
        self.assertEqual(ticks, [15, 42, 24])
        self.assertEqual(shotgun[12] & 2, 2)                               # magazine flag bit 1: reload one shell at a time

    def test_rocket(self):
        b = self.bin
        head, _ = b.trigger(6)
        self.assertEqual(head[-2], 0)
        self.assertEqual(head[27], 0xFFFFFFFF)                             # no impact damage tag: the damage is the explosion
        rocket = b.projectile(6)
        self.assertEqual(rocket[0], 1850)
        self.assertEqual([round(x, 3) for x in rocket[24:30]], [80.0, 300.0, 330.0, 0.5, 2.0, 0.6])   # the rocket's area damage
        self.assertEqual((rocket[42], round(rocket[11], 3)), (2, 0.1))     # a model projectile, collision radius 0.1
        self.assertEqual(b.weapons[6][60], 1)

    def test_needler(self):
        b = self.bin
        needle = b.projectile(7)
        self.assertEqual((needle[0], needle[1]), (2379, 11))               # oriented, ballistic aim, super combining
        self.assertAlmostEqual(needle[13], 1.0 / 22.5, places=6)           # timer 0.75 s
        self.assertAlmostEqual(needle[10], 1.5707964 / 30.0, places=6)     # guided 1.5708 rad/s over 30 ticks
        self.assertEqual([round(x, 3) for x in needle[31:36]], [40.0, 60.0, 60.0, 0.5, 1.0])   # the super combine explosion
        self.assertEqual([round(x, 3) for x in needle[21:24]], [10.0, 10.0, 10.0])   # attached damage
        stone = b.response(needle, 2)
        self.assertEqual((stone[0], stone[1], round(stone[7], 3)), (4, 2, 0.436))   # attach, potential reflect up to 25 degrees

    def test_ai_only_weapons(self):
        b = self.bin
        sentinel = [v for v in b.variants.values() if v[23] == 9]
        self.assertTrue(sentinel)                                          # the sentinel beam: trigger 9, after the player's
        self.assertEqual(sentinel[0][25], 5.0)
        self.assertIn(sentinel[0][24], (0, 0xFFFF))                        # an integrated beam: no held model
        fuel = [v for v in b.variants.values() if v[23] in (10, 11)]
        self.assertTrue(fuel)
        head = struct.unpack_from(ex.TRIGGER, b.triggers[10], 0)
        self.assertEqual(b.projectiles[head[26]][0], 2434)                 # the fuel rod bolt
        self.assertEqual(head[-2], 0)


class AllMapsTests(unittest.TestCase):
    """Every map's weapons.bin has eight records, the first four always present, and consistent indices."""

    def test_hunter_berserk_bytes(self):
        """H2: the AI fire row's spare bytes carry the Hunter's berserk numbers (threshold %, grenade %, then after the defense byte amount per mille, berserk
        firing range lo / hi in 0.1 wu), zeros for every other kind; the quantisation is exact or the export fails."""
        self.assertEqual(struct.calcsize(ex.AIFIRE), 224)
        self.assertEqual(ex.berserk_bytes(None, None, 4), (0, 0, 0, 0, 0))
        with self.assertRaises(ValueError):
            ex.quantise(0.3, 1000, "too big for a byte")
        paths = sorted(p for p in (ROOT / "assets_build").glob("*/weapons.bin"))
        if not paths:
            self.skipTest("no weapons.bin built")
        hunters = 0
        for path in paths:
            rows = Bin(path).aifire
            report = path.with_suffix(".json")
            if report.exists():
                variants = json.loads(report.read_text(encoding="utf-8"))["variants"]
                expected = sum(v["aifire"]["gp_kind"] == 5 for v in variants)
                self.assertEqual(sum(f[3] == 5 for f in rows), expected, path.parent.name)
            for f in rows:
                spare = (f[5], f[6], f[60], f[61], f[62])
                if f[3] == 5:   # GP_HUNTER
                    hunters += 1
                    self.assertIn(spare, ((25, 70, 1, 40, 20), (0, 0, 0, 0, 0)), path.parent.name)   # (0...): a file exported before H2
                else:
                    self.assertEqual(spare, (0, 0, 0, 0, 0), path.parent.name)
        if not hunters:
            if os.environ.get("HALO_TESTS_REQUIRE_ASSETS"):
                self.fail("built weapons.bin files contain no Hunter records")
            print("LOUD SKIP test_weapons: no Hunter records in the built weapons.bin files", file=sys.stderr)
            self.skipTest("built weapons.bin files contain no Hunter records")

    def test_defense_leader_kind(self):
        """J2c: a defense row's third byte is the actr `leader type` as a GP kind + 1 (the Jackals: elite); 0 in a v7 file exported before J2c."""
        self.assertEqual(struct.calcsize(ex.DEFENSE), 76)
        self.assertEqual(ex.LEADER_KINDS["elite"], 4)   # src/gameplay.h GP_ELITE
        paths = sorted(p for p in (ROOT / "assets_build").glob("*/weapons.bin"))
        if not paths:
            self.skipTest("no weapons.bin built")
        for path in paths:
            for row in Bin(path).defenses:
                self.assertIn(row[2], (0, 4 + 1), path.parent.name)

    def test_jackal_shield_tint(self):
        """P2 (docs/archive/feature/ENEMY_BEHAVIOUR.md "Jackal shield colour, P2"): every map with Jackals has one tint row, the `jackal shield` sotr stage 3 of
        the Jackal model (change colour C, A out = recent shield damage, very early, clip and normalize 0.5..1, flashing to color1 red), shared by
        the minor (blue) and the major (gold); no other variant has a tint (rasterizer_xbox_transparent_geometry.c:2328-2384)."""
        self.assertEqual([struct.calcsize(f) for f in (ex.APPEAR, ex.TINT)], [16, 72])
        paths = sorted(p for p in (ROOT / "assets_build").glob("*/weapons.bin"))
        if not paths:
            self.skipTest("no weapons.bin built")
        for path in paths:
            b, name = Bin(path), path.parent.name
            self.assertLessEqual(len(b.tints), ex.MAX_TINTS, name)
            for tag, ap in zip(b.variant_tags, b.appear):
                first, count = ap[12], ap[13]
                self.assertTrue((first == 0xFF and count == 0) or first + count <= len(b.tints), (name, tag))
            jackals = [(tag, ap) for tag, ap in zip(b.variant_tags, b.appear) if ap[13]]
            if not b.tints:
                self.assertEqual(jackals, [], name)
                continue
            self.assertEqual(len(b.tints), 1, name)
            t = b.tints[0]
            self.assertEqual(t[1:6], (6, 2, 1, 2, 1), name)                      # shader 6, change colour C, shield damage, very early, normalize
            self.assertEqual(t[6:10], (0.0, 1.0, 1.0, 1.0), name)              # lower a r g b
            self.assertEqual(t[10:14], (1.0, 1.0, 1.0, 1.0), name)             # upper
            self.assertEqual(t[14:18], (0.0, 1.0, 0.0, 0.0), name)             # color1: red
            self.assertEqual(t[18:21], (0.5, 1.0, 0.0), name)                  # the function's bounds, no scale
            colours = sorted(tuple(ap[6:9]) for _, ap in jackals)
            self.assertEqual(colours, [(33, 54, 255), (255, 173, 26)], name)   # change colour C: minor blue, major gold

    def test_change_colour_palettes(self):
        """Change colours, step 1 (docs/archive/feature/ENEMY_BEHAVIOUR.md): every variant's change colour rows lie in the palette; a unit's permutations keep
        their rising weights ending at 1 (objects.c:3121-3175); a colour the actv sets is one row of weight 1 (actors.c:2415-2437). a30: the
        crewman's uniform A has 8 rows, the armored marine's skin B 2, the Jackal minor's skin A one (the actv's)."""
        self.assertEqual([struct.calcsize(f) for f in (ex.CCPICK, ex.PALETTE)], [8, 8])
        paths = sorted(p for p in (ROOT / "assets_build").glob("*/weapons.bin"))
        if not paths:
            self.skipTest("no weapons.bin built")
        for path in paths:
            b, name = Bin(path), path.parent.name
            self.assertLessEqual(len(b.palette), ex.MAX_PALETTE, name)
            for tag, pk in zip(b.variant_tags, b.picks):
                for c in range(4):
                    first, count = pk[2 * c], pk[2 * c + 1]
                    if first == 0xFF:
                        self.assertEqual(count, 0, (name, tag, c))
                        continue
                    rows = b.palette[first:first + count]
                    self.assertEqual(len(rows), count, (name, tag, c))
                    weights = [r[0] for r in rows]
                    self.assertEqual(weights, sorted(weights), (name, tag, c))
                    self.assertEqual(weights[-1], 65535, (name, tag, c))
        a30 = ROOT / "assets_build/a30/weapons.json"
        if a30.exists():
            import json
            variants = {v["path"]: v for v in json.loads(a30.read_text(encoding="utf-8"))["variants"]}
            self.assertEqual(variants["characters\\crewman\\crewman pistol"]["palette"][1], 8)
            self.assertEqual(variants["characters\\marine_armored\\marine_armored assault rifle"]["palette"][3], 2)
            self.assertEqual(variants["characters\\jackal\\jackal minor plasma pistol"]["palette"][1], 1)

    def test_every_map(self):
        paths = sorted(p for p in (ROOT / "assets_build").glob("*/weapons.bin"))
        if not paths:
            self.skipTest("no weapons.bin built")
        present = {}
        for path in paths:
            b = Bin(path)
            name = path.parent.name
            self.assertIn(b.header[1], (10, 11, 12, 13, 14, 15, 16, 17, 18, 19), name)
            self.assertLessEqual(len(b.spatter), ex.MAX_SPATTER, name)
            for link in b.spatter_links:   # v11: a link names a record or none (v10: no links are read, the lists are empty)
                self.assertTrue(all(x == ex.NO_SPATTER or x < len(b.spatter) for x in link), name)
            for r in b.spatter:   # the exporter's caps (burst 2, trail 12) and the marker range (0..4, or none)
                self.assertTrue(r[1] <= 2 and r[2] <= 12 and (r[3] <= 4 or r[3] == 255), name)
            self.assertEqual(b.header[2], 8 + len(b.h2_weapons) + len(b.vehicle_weapons), name)
            self.assertEqual(len(b.data), b.end, name)
            self.assertEqual([w[0] != NONE for w in b.weapons[:4]], [True] * 4, name)
            for w in b.weapons:   # a kind the map lacks is a zeroed record without triggers
                self.assertEqual(w[0] == NONE, w[5] == 0 and w[25] == NONE and w[27] == NONE and w[59] == NONE, name)
            present[name] = sum(w[0] != NONE for w in b.weapons)
            self.assertLessEqual(len(b.triggers), ex.MAX_TRIGGERS, name)
            self.assertLessEqual(len(b.projectiles), 32 if b.h2_off else ex.MAX_PROJECTILES, name)   # src/weapon.c: the multiplayer ELF's MAX_PROJECTILES is 32
            self.assertLessEqual(len(b.responses), ex.MAX_RESPONSES, name)
            for i in range(len(b.triggers)):
                pd = struct.unpack_from(ex.TRIGGER, b.triggers[i], 0)[26]
                self.assertTrue(pd == 0xFFFF or pd < len(b.projectiles), (name, i))
            for g in b.grenades:
                self.assertLess(g[18], len(b.projectiles), name)
            for p in b.projectiles:
                self.assertTrue(all(r < len(b.responses) for r in p[-33:]), name)
                self.assertGreater(len(set(p[-33:])), 0, name)
            for v in b.variants.values():
                self.assertTrue(v[23] == 0xFFFF or v[23] < len(b.triggers), name)
                if v[3] == NONE:
                    self.assertEqual(v[23], 0xFFFF, (name, v[0]))            # unarmed: no trigger (a melee weapon has none either)
            # hitscan means a fast projectile (HITSCAN_VELOCITY), never a bolt, a needle, a rocket or a grenade
            for i in range(len(b.triggers)):
                head = struct.unpack_from(ex.TRIGGER, b.triggers[i], 0)
                if head[26] != 0xFFFF:
                    self.assertEqual(head[-2], int(b.projectiles[head[26]][2] >= ex.HITSCAN_VELOCITY), (name, i))
        for name, expected in (("a10", 4), ("c40", 8)):   # a10 keeps its four; c40 also has shotgun, rocket and sniper
            with self.subTest(map=name):
                if name not in present:
                    self.skipTest(f"{name} weapons.bin not built")
                self.assertEqual(present[name], expected)

    def test_v4_blocks_every_map(self):
        paths = sorted((ROOT / "assets_build").glob("*/weapons.bin"))
        if not paths:
            self.skipTest("no weapons.bin built")
        first = None
        for path in paths:
            b, name = Bin(path), path.parent.name
            self.assertEqual(len(b.aifire), len(b.variants), name)
            self.assertLessEqual(len(b.damages), ex.MAX_DAMAGES, name)
            self.assertLessEqual(len(b.bodies), ex.MAX_BODIES, name)
            self.assertTrue(b.player_body < len(b.bodies), name)
            player = b.body(b.player_body)
            self.assertEqual((player["max_body"], player["max_shield"], player["shield_material"]), (75.0, 75.0, 22), name)   # the cyborg, every map
            # the difficulty table is the same in all ten maps (one globals tag content): assert it so a per-map difference is noticed
            if first is None:
                first = b.difficulty
            self.assertEqual(b.difficulty, first, name)
            self.assertTrue(all(math.isfinite(x) for x in b.difficulty), name)
            for i, p in enumerate(b.projectiles):
                slots = b.projdmg[i]
                self.assertTrue(all(s == 255 or s < len(b.damages) for s in slots), (name, i))
                if slots[0] != 255:                                         # the impact damage record carries the flags the projectile record does
                    self.assertEqual(b.damages[slots[0]][2], p[20], (name, i))
            for d in b.damages:
                self.assertTrue(d[0] <= 3 and all(math.isfinite(x) for x in d[3:]), name)
            used = {s for slots in b.projdmg for s in slots if s != 255}
            used |= {s for m in b.melee for s in m[8:10] if s != 255}      # the melee jpt!s and their responses
            used |= {b.vehicle_collision} - {0xFFFF}                         # v6: the run-over jpt! (matg falling damage)
            self.assertEqual(used, set(range(len(b.damages))), name)       # no damage effect nothing refers to
            for w, m in zip(b.weapons, b.melee):                           # the melee block (OpenCE units.c:9197 / bipeds.c:4382)
                if w[0] == NONE:
                    self.assertEqual(m, (NONE, NONE, 0, 0, 0, 0, 0, 0, 255, 255, 0, 0, 0), name)   # a weapon the map lacks has no swing
                    continue
                self.assertTrue(m[8] == 255 or m[8] < len(b.damages), name)
                self.assertTrue(m[9] == 255 or m[9] < len(b.damages), name)
                self.assertTrue(all(math.isfinite(x) for x in m[2:8]), name)
                self.assertTrue(m[10] > 0 and 0 <= m[11] < m[10], (name, m))                       # the swing has frames, its key frame inside them
                self.assertEqual(w[2] >> 9 & 1, 0, name)                                           # no player weapon prevents melee
            self.assertEqual(len(b.melee_sounds), 33, name)
            self.assertEqual(b.melee_sounds[0], b.melee_sounds[1], name)                           # dirt and sand share a sound
            for tag in b.variant_tags:
                v, f = b.variants[tag], b.fire(tag)
                self.assertTrue(f["body"] == 0xFFFF or f["body"] < len(b.bodies), (name, tag))
                body = b.body(f["body"]) if f["body"] != 0xFFFF else None
                if v[13] > 0 or v[14] > 0:                                  # actors.c:2400
                    self.assertEqual((f["body_vitality"], f["shield_vitality"]), (v[13], v[14]), (name, tag))
                elif body:
                    self.assertEqual((f["body_vitality"], f["shield_vitality"]), (body["max_body"], body["max_shield"]), (name, tag))
                self.assertTrue(all(math.isfinite(x) for x in b.aifire[b.variant_tags.index(tag)][7:51]), (name, tag))
            for index in range(len(b.bodies)):
                body = b.body(index)
                self.assertLessEqual(len(body["materials"]), ex.BODY_MATERIALS, name)
                self.assertTrue(body["head"] == 0xFF or body["materials"][body["head"]][1] & 1, (name, index))
                for view in body["bands"]:
                    self.assertEqual([z for z, _ in view], sorted(z for z, _ in view), (name, index))
                    self.assertTrue(all(m < len(body["materials"]) for _, m in view), (name, index))

    def test_jackal_bodies_by_map(self):
        """The maps whose actor palette holds a jackal (two units each: the minor and the `jackal major` model) and the jackal's numbers."""
        have = {}
        for path in sorted((ROOT / "assets_build").glob("*/weapons.bin")):
            b = Bin(path)
            jackals = [b.body(i) for i in range(len(b.bodies)) if any(m[0] == 15 for m in b.body(i)["materials"])]   # material `jackal`
            if jackals:
                have[path.parent.name] = len(jackals)
            for jackal in jackals:
                self.assertEqual((jackal["max_body"], jackal["max_shield"], jackal["shield_material"]), (60.0, 100.0, 16))
                self.assertEqual(sum(m[1] & 1 for m in jackal["materials"]), 1)
                self.assertTrue(all(m[2] == 1.0 for m in jackal["materials"] if m[0] == 15))   # shield leak 1.0: nothing is blocked by the shield
        expected = {"a30": 2, "a50": 2, "b30": 2, "b40": 2, "c10": 2, "c40": 2, "d20": 2}
        built = {p.parent.name for p in (ROOT / "assets_build").glob("*/weapons.bin")}
        self.assertEqual(have, {k: v for k, v in expected.items() if k in built})


B40 = ROOT / "assets_build/b40/weapons.bin"


@unittest.skipUnless(B40.exists(), "b40 weapons.bin not built")
class VehicleWeaponTests(unittest.TestCase):
    """weapons.bin v6: the vehicle weapons, their mounts, the gunners' fire rows and the charge / super detonation sounds (CE fidelity G / V1,
    docs/archive/feature/WEAPON_AUDIT.md "Vehicle weapons"), and the runtime (tests/vehweapon_test.c over b40)."""

    @classmethod
    def setUpClass(cls):
        cls.bin = Bin(B40)
        cls.info = __import__("json").loads((B40.parent / "weapons.json").read_text(encoding="utf-8"))

    def test_records_follow_the_kinds(self):
        b, info = self.bin, self.info
        paths = [w["path"] for w in info["vehicle_weapons"]]
        self.assertEqual(paths, ["vehicles\\warthog\\warthog gun", "vehicles\\banshee\\banshee gun", "vehicles\\scorpion\\scorpion cannon",
                                 "vehicles\\c gun turret\\c gun turret gun", "vehicles\\ghost\\ghost gun", "vehicles\\wraith\\wraith mortar"])
        self.assertEqual(len(b.vehicle_weapons), 6)
        self.assertEqual([w[0] for w in b.vehicle_weapons], [w["tag"] for w in info["vehicle_weapons"]])
        for w in b.vehicle_weapons:   # the triggers sit after every player and actor trigger
            self.assertTrue(w[6] >= 9 and w[6] + w[5] <= len(b.triggers))
        # chamber ticks (weapons.c:1603): fuel rod / tank cannon 4 s, ghost / mortar 0.3 s, the hog gun and the turret none
        self.assertEqual([w[61] for w in b.vehicle_weapons], [0, 120, 120, 0, 9, 9])
        self.assertEqual([w["magazine"] for w in info["vehicle_weapons"]], [[0, 0, 0], [1, 9999, 9999], [1, 9999, 9999], [0, 0, 0], [50, 300, 300], [10, 50, 50]])

    def test_gunner_fire_rows(self):
        """actor_combat.c:441: the gunner fires with the weapon's `actor firing parameters`."""
        b, info = self.bin, self.info
        self.assertEqual([w["firing"]["firing_path"] for w in info["vehicle_weapons"]],
                         ["vehicles\\warthog\\warthog gunner", "vehicles\\banshee\\banshee pilot", "vehicles\\scorpion\\scorpion pilot",
                          "vehicles\\c gun turret\\c gun turret gunner", "vehicles\\ghost\\ghost pilot", "vehicles\\wraith\\wraith pilot"])
        for row, w in zip(b.vfire, info["vehicle_weapons"]):
            self.assertEqual(row[0], w["firing"]["firing_tag"])
            self.assertEqual(row[1], 0xFFFF)   # no body: the vehicle's own collision is phase F / V2
            self.assertGreater(row[9], 0.0)    # maximum firing distance

    def test_mounts(self):
        info = self.info
        by_path = {m["path"]: m for m in info["mounts"]}
        self.assertEqual(sorted(m[0] for m in self.bin.mounts), [m[0] for m in self.bin.mounts])   # sorted by vehi tag
        hog, banshee, ghost, turret = (by_path[f"vehicles\\{p}"] for p in ("warthog\\warthog", "banshee\\banshee", "ghost\\ghost", "c gun turret\\c gun turret"))
        self.assertEqual((hog["flags"], len(hog["primary"]), len(hog["secondary"])), (1, 1, 0))
        self.assertAlmostEqual(hog["yaw"][1] - hog["yaw"][0], 2 * math.pi, places=4)     # 2 frames x 90 degrees each way
        self.assertEqual([round(math.degrees(x)) for x in hog["pitch"]], [-15, 35])
        self.assertEqual((banshee["flags"], len(banshee["primary"]), len(banshee["secondary"])), (2, 2, 1))   # no aiming screen, AI cannot rotate
        self.assertEqual((ghost["flags"], ghost["yaw"], len(ghost["primary"])), (3, [0.0, 0.0], 2))
        self.assertEqual(len(turret["primary"]), 3)
        self.assertAlmostEqual(hog["aim_velocity"], math.pi, places=4)

    def test_charge_and_super_sounds(self):
        """The plasma pistol's charge (an lsnd attachment's start sound, no trigger charging effect anywhere) and the needle's super detonation."""
        for path in sorted((ROOT / "assets_build").glob("*/weapons.bin")):
            b = Bin(path)
            info = __import__("json").loads((path.parent / "weapons.json").read_text(encoding="utf-8"))
            self.assertEqual(set(b.trigger_sounds), {NONE}, path.parent.name)   # weapons.c:2972 reads a null tag in every shipped trigger
            pp = info["weapons"][2]
            if not pp.get("missing"):
                self.assertNotEqual(pp["charge_sound"], NONE, path.parent.name)
                self.assertEqual(b.weapons[2][64], pp["charge_sound"])
            for k, p in enumerate(info["projectiles"]):
                self.assertEqual(b.super_sounds[k], p["super_sound"])
                self.assertEqual(p["super_sound"] != NONE, p["path"] == "weapons\\needler\\needle", (path.parent.name, p["path"]))
            self.assertEqual(len(b.data), b.end)

    def test_vehicle_collision_damage(self):
        """matg falling damage `vehicle collision damage` (physics.c:1150, the run-over): 1000 on every map, its jpt! in the damage block."""
        for path in sorted((ROOT / "assets_build").glob("*/weapons.bin")):
            b = Bin(path)
            self.assertLess(b.vehicle_collision, len(b.damages), path.parent.name)
            self.assertEqual(b.vehicle_collision_damage, (1000.0, 1000.0, 1000.0), path.parent.name)

    def test_runtime(self):
        skip_before_sword(self, B40)
        out = run_c("vehweapon_test.c", ["vehweapon.c", "weapon.c", "collision.c"], [B40], ["-Dmemalign(a,n)=malloc(n)"])
        self.assertNotIn("FAIL", out, out)
        self.assertTrue(out.rstrip().endswith("ok"), out)


# Tag indices in b40: the Wraith mortar projectile, and its detonation effect
# (vehicles\wraith\effects\wraith mortar explosion).
WRAITH_MORTAR_PROJECTILE_TAG = 2620
WRAITH_MORTAR_EXPLOSION_TAG = 2626


class WraithDetonationEffectTests(unittest.TestCase):
    """The Wraith mortar starts its own detonation effect (weapons.bin v20). No other projectile
    of b40 has one."""

    def test_wraith_mortar_has_its_detonation_effect(self):
        b = bin_of_bytes(fresh_weapons("b40"))
        self.assertEqual(b.version, ex.VERSION)
        tags = [row[0] for row in b.projectiles]
        index = tags.index(WRAITH_MORTAR_PROJECTILE_TAG)
        self.assertEqual(b.effect_tags[index], WRAITH_MORTAR_EXPLOSION_TAG)
        self.assertEqual({t for t in b.effect_tags if t != NONE}, {WRAITH_MORTAR_EXPLOSION_TAG})


if __name__ == "__main__":
    unittest.main()

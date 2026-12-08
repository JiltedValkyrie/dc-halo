"""The campaign actor kind and faction rule (tools/assets/actor_kinds.py), the Flood / sentinel / monitor numbers compiled into src/gameplay.c against the
cache tags (tools/assets/probe_actor_kinds.py), and the weapons.bin gp_kind of every map."""
import json
import re
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import actor_kinds as ak  # noqa: E402
import export_weapons as ex  # noqa: E402

MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
GAMEPLAY_C = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
MARINE_SPEED = (2.1 + 2.25) / 2   # wu/s: the marine's rifle and pistol move-front clips (probe_actor_kinds.py); the port walks a marine at this speed (F-AI-SPEED, was 1.0)


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()


def tags_available(*names):
    if not XISO:   # no disc: halotags.load_map would exit (MissingConfig is a SystemExit) while the decorators are evaluated
        return False
    try:
        import halotags as ht
        for name in names:
            ht.load_map(name)
            if not (ROOT / "assets_build" / name / "tags.pak").exists():
                return False
        return True
    except Exception:
        return False


@unittest.skipUnless(XISO, xiso_config.REASON)
class RuleTests(unittest.TestCase):
    def test_kind_tokens(self):
        for path, kind in (("characters\\hunter\\hunter", ak.GP_HUNTER), ("characters\\elite\\elite special", ak.GP_ELITE),
                           ("characters\\jackal\\jackal major", ak.GP_JACKAL), ("characters\\grunt\\grunt specops", ak.GP_GRUNT),
                           ("characters\\marine_armored\\marine_armored_sniper", ak.GP_MARINE), ("characters\\marine_suicidal\\marine_suicidal", ak.GP_MARINE),
                           ("characters\\captain\\captain", ak.GP_CREW), ("characters\\crewman\\crewman", ak.GP_CREW), ("characters\\engineer\\engineer", ak.GP_CREW),
                           ("characters\\floodcombat elite\\floodcombat elite", ak.GP_FLOODCOMBAT),
                           ("characters\\floodcombat_human\\floodcombat_human", ak.GP_FLOODCOMBAT),
                           ("characters\\floodcombat elite\\floodcombat elite stealth", ak.GP_FLOODCOMBAT),
                           ("characters\\flood_infection\\flood_infection", ak.GP_INFECTION), ("characters\\flood_infection\\flood_infection nopop", ak.GP_INFECTION),
                           ("characters\\floodcarrier\\floodcarrier", ak.GP_CARRIER), ("characters\\sentinel\\sentinel", ak.GP_SENTINEL_K),
                           ("characters\\monitor\\monitor", ak.GP_MONITOR), ("characters\\monitor\\monitor_no_light", ak.GP_MONITOR),
                           ("CHARACTERS\\FloodCarrier\\FloodCarrier", ak.GP_CARRIER)):
            self.assertEqual(ak.unit_kind(path), kind, path)

    def test_the_flood_elite_is_not_a_covenant_elite(self):
        path = "characters\\floodcombat elite\\floodcombat elite"
        self.assertEqual(ak.unit_kind(path, ak.LEGACY_TOKENS), ak.GP_ELITE)   # the bug: the old rule found "elite" in a Flood unit
        self.assertEqual(ak.unit_kind(path), ak.GP_FLOODCOMBAT)

    def test_factions(self):
        f = ak.spawn_kind_faction
        self.assertEqual(f("characters\\floodcombat_human\\floodcombat_human", "flood"), (ak.GP_FLOODCOMBAT, ak.GP_FLOOD))
        self.assertEqual(f("characters\\flood_infection\\flood_infection", "flood", "default by unit"), (ak.GP_INFECTION, ak.GP_FLOOD))
        self.assertEqual(f("characters\\floodcarrier\\floodcarrier", None), (ak.GP_CARRIER, ak.GP_FLOOD))   # no tag team: the kind says
        self.assertEqual(f("characters\\sentinel\\sentinel", "sentinel"), (ak.GP_SENTINEL_K, ak.GP_SENTINEL))
        self.assertEqual(f("characters\\sentinel\\sentinel", None), (ak.GP_SENTINEL_K, ak.GP_SENTINEL))
        self.assertEqual(f("characters\\monitor\\monitor", "sentinel"), (ak.GP_MONITOR, ak.GP_NEUTRAL))   # the port's non-combatant
        self.assertEqual(f("characters\\monitor\\monitor_no_light", "sentinel", "sentinel"), (ak.GP_MONITOR, ak.GP_NEUTRAL))
        # the encounter's team wins over the unit's (encounters.c:2559, actors.c:3687): d20's enc7_0 holds the Flood on team flood
        self.assertEqual(f("characters\\floodcombat elite\\floodcombat elite", "flood", "flood"), (ak.GP_FLOODCOMBAT, ak.GP_FLOOD))
        self.assertEqual(f("characters\\floodcombat elite\\floodcombat elite", "flood", "covenant"), (ak.GP_FLOODCOMBAT, ak.GP_COVENANT))
        self.assertEqual(f("characters\\floodcombat elite\\floodcombat elite", "flood", 3), (ak.GP_FLOODCOMBAT, ak.GP_COVENANT))   # a game.h team index
        # the older kinds keep the rule a10..b30 were compiled with, whatever the tag says (b30's engineer is team covenant, a friendly crewman here)
        self.assertEqual(f("characters\\engineer\\engineer", "covenant"), (ak.GP_CREW, 1))
        self.assertEqual(f("characters\\elite\\elite", "covenant"), (ak.GP_ELITE, 2))
        self.assertEqual(f("characters\\marine\\marine", "human"), (ak.GP_MARINE, 1))
        self.assertEqual(f("characters\\marine_suicidal\\marine_suicidal", "unused6"), (ak.GP_MARINE, ak.GP_UNUSED6))   # OpenCE team unused6 (game_allegiance.c:142): hostile to every team, the sixth port faction
        self.assertEqual(f("characters\\hunter\\hunter", "covenant", "flood"), (ak.GP_HUNTER, 2))
        self.assertEqual(ak.unit_faction(ak.GP_FLOODCOMBAT, "unused6"), ak.GP_UNUSED6)   # the team wins over the kind
        self.assertEqual(ak.unit_faction(ak.GP_FLOODCOMBAT, "unused7"), ak.GP_FLOOD)   # an unmapped team on a Flood kind falls back to the kind's faction
        self.assertEqual(ak.unit_faction(ak.GP_MARINE, "unused7"), 1)                  # ... and on an older kind to the kind rule

    def test_constants_match_gameplay_h(self):
        header = (ROOT / "src/gameplay.h").read_text(encoding="utf-8")
        kinds = re.search(r"enum \{ GP_CREW(.*?)GP_KINDS \};", header, re.S).group(0)
        names = re.findall(r"GP_[A-Z_]+", kinds)[:-1]
        self.assertEqual(names, ["GP_CREW", "GP_MARINE", "GP_GRUNT", "GP_JACKAL", "GP_ELITE", "GP_HUNTER", "GP_FLOODCOMBAT", "GP_INFECTION", "GP_CARRIER",
                                 "GP_SENTINEL_K", "GP_MONITOR"])
        for i, n in enumerate(names):
            self.assertEqual(getattr(ak, n), i, n)
        self.assertEqual(re.search(r"enum \{ GP_NEUTRAL, (.*?), GP_FACTIONS \}", header).group(1).split(", "), ["GP_HUMAN", "GP_COVENANT", "GP_FLOOD", "GP_SENTINEL", "GP_UNUSED6", "GP_PLAYER"])
        self.assertEqual((ak.GP_NEUTRAL, ak.GP_HUMAN, ak.GP_COVENANT, ak.GP_FLOOD, ak.GP_SENTINEL, ak.GP_UNUSED6), (0, 1, 2, 3, 4, 5))
        # src/campaign.c validates the spawn rows against the same two limits
        campaign = (ROOT / "src/campaign.c").read_text(encoding="utf-8")
        self.assertIn(f"s->kind>{ak.GP_KIND_LAST} || s->faction>CAMPAIGN_FACTION_LAST", campaign)

    def test_export_weapons_uses_the_same_rule(self):
        self.assertIs(ex.GP_KINDS, ak.KIND_TOKENS)
        import convert_campaign as cc
        source = Path(cc.__file__).read_text(encoding="utf-8")
        self.assertNotIn('("hunter",5)', source)   # no second copy of the rule in the converter
        self.assertEqual(source.count("actor_kinds.spawn_kind_faction("), 2)   # the encounter rows and the named bipeds


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless(tags_available(*MAPS), "cache tags / tags.pak of the ten maps not available")
class EveryMapTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import halotags as ht
        cls.units = {}
        cls.unused6 = set()   # (map, unit tag path) of every unit on OpenCE team unused6
        for name in MAPS:
            m = ht.load_map(name)
            for entry in m.by_id[m.scenario_id].node["actor palette"]:
                dep = entry["reference"]
                unit = dep.tag.node["unit"] if dep else None
                if unit:
                    cls.units.setdefault(unit.tag.path, (unit.tag.node["default team"], name))
                    if ak.team_name(unit.tag.node["default team"]) == "unused6":
                        cls.unused6.add((name, unit.tag.path))

    def test_every_older_unit_keeps_its_row(self):
        """No unit of the ten maps that was compiled before the Flood kinds changes its kind or faction (a10, a30, a50, b30 stay byte identical)."""
        for path, (team, name) in sorted(self.units.items()):
            kind, faction = ak.spawn_kind_faction(path, team)
            old = ak.legacy_kind_faction(path)
            if ak.team_name(team) == "unused6":
                continue   # marine_suicidal: the sixth faction (test_unused6_is_only_marine_suicidal_on_c10)
            if kind < ak.GP_FLOODCOMBAT:
                self.assertEqual((kind, faction), old, (name, path))
            else:
                self.assertTrue(any(t in path.lower() for t in ("flood", "sentinel", "monitor")), (name, path))

    def test_unused6_is_only_marine_suicidal_on_c10(self):
        """CAMPAIGN_VERSION 6: the unused6 team is its own faction; no map compiled before c10 has a unit on it, so a10, a30, a50, b30 and b40 spawn rows are unchanged."""
        self.assertEqual(self.unused6, {("c10", "characters\\marine_suicidal\\marine_suicidal")})
        kind, faction = ak.spawn_kind_faction("characters\\marine_suicidal\\marine_suicidal", "unused6")
        self.assertEqual((kind, faction), (ak.GP_MARINE, ak.GP_UNUSED6))

    def test_the_new_kinds_are_exactly_the_flood_sentinel_and_monitor_units(self):
        flood = {p for p in self.units if any(t in p.lower() for t in ("floodcombat", "flood_infection", "floodcarrier", "sentinel", "monitor"))}
        self.assertTrue(flood)
        self.assertEqual({p for p in self.units if ak.unit_kind(p) >= ak.GP_FLOODCOMBAT}, flood)
        for path in flood:
            team = self.units[path][0]
            kind, faction = ak.spawn_kind_faction(path, team)
            if kind == ak.GP_MONITOR:
                self.assertEqual(faction, ak.GP_NEUTRAL, path)
            else:
                # the tag team and the kind's own faction agree: the converter would give the same row from either
                self.assertEqual(faction, ak.FACTION_OF_KIND[kind], path)
                self.assertEqual(ak.unit_faction(kind, None), faction, path)
            # the tag's own team: the monitor is on the sentinel team in OpenCE and a neutral non-combatant in the port (actor_kinds.py docstring)
            self.assertEqual(ak.FACTION_OF_TEAM[ak.team_name(team)], ak.GP_SENTINEL if kind == ak.GP_MONITOR else faction, path)

    def test_weapons_bin_gp_kind_of_every_map(self):
        """Each map's weapons.bin aifire gp_kind is the rule's kind of the variant's unit; the Flood variants are no longer elites or crewmen."""
        seen = 0
        for name in MAPS:
            path = ROOT / "assets_build" / name / "weapons.bin"
            if not path.exists():
                continue
            data = path.read_bytes()
            h = struct.unpack_from(ex.HEADER if struct.unpack_from("<H", data, 4)[0] >= 11 else ex.HEADER_V10, data, 0)   # v10 or v11
            nv, vo, afo = h[5], h[10], h[17]
            info = json.loads((ROOT / "assets_build" / name / "weapons.json").read_text(encoding="utf-8"))
            for i in range(nv):
                tag = struct.unpack_from("<I", data, vo + 144 * i)[0]
                gp_kind = struct.unpack_from(ex.AIFIRE, data, afo + struct.calcsize(ex.AIFIRE) * i)[3]
                variant = next(v for v in info["variants"] if v["tag"] == tag)
                low = variant["path"].lower()
                for token, kind in (("floodcombat", ak.GP_FLOODCOMBAT), ("flood_infection", ak.GP_INFECTION), ("floodcarrier", ak.GP_CARRIER),
                                    ("sentinel", ak.GP_SENTINEL_K), ("monitor", ak.GP_MONITOR)):
                    if token in low:
                        self.assertEqual(gp_kind, kind, (name, variant["path"]))
                        seen += 1
                        break
                else:
                    self.assertLess(gp_kind, ak.GP_FLOODCOMBAT, (name, variant["path"]))
                self.assertEqual(variant["aifire"]["gp_kind"], gp_kind, (name, variant["path"]))
        self.assertGreater(seen, 0, "no Flood / sentinel / monitor variant in any built weapons.bin")


def parse_numbers(text):
    return [float(x) for x in re.findall(r"-?\d+\.\d+(?=f)|-?\d+(?=\s*[,}])", text)]


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless(tags_available("c10", "c20"), "cache tags / tags.pak of c10 and c20 not available")
class GameplayConstantsTests(unittest.TestCase):
    """The numbers of src/gameplay.c kind_defs and melee_* against the tags: a drifting constant fails here."""

    @classmethod
    def setUpClass(cls):
        import probe_actor_kinds as probe
        cls.facts = {}
        for name in ("c10", "c20"):
            for key, f in probe.probe(name).items():
                cls.facts.setdefault(key, f)
        cls.tops = {}
        for name in ("c10", "c20"):
            weapons = json.loads((ROOT / "assets_build" / name / "weapons.json").read_text(encoding="utf-8"))
            for body in weapons["bodies"]:
                cls.tops.setdefault(body["unit_path"], body["model_top"])

    def test_animation_slot_numbers(self):
        import probe_actor_kinds as probe
        if not probe.verify_slots():
            self.skipTest("OpenCE source not at hand")

    def kind_def(self, name):
        m = re.search(r"\[GP_%s - GP_FLOODCOMBAT\]\s*=\s*\{([^}]*)\}" % name, GAMEPLAY_C)
        self.assertTrue(m, name)
        row = [x.strip() for x in m.group(1).split(",")]
        floats = [float(x.rstrip("f")) for x in row[:7]]
        return dict(zip(("health", "shield", "height", "radius", "autoaim", "speed", "turn"), floats), aim=row[7], armed=int(row[8]))

    def melee_def(self, name):
        m = re.search(r"static const melee_def_t %s = \{([^}]*)\};" % name, GAMEPLAY_C)
        self.assertTrue(m, name)
        v = [x.strip() for x in m.group(1).split(",")]
        keys = ("lower", "lo", "hi", "radius", "range", "key_x", "total_x", "charge", "key", "frames", "suicide", "sense")
        return {k: float(x.rstrip("f")) for k, x in zip(keys, v)}

    def height_of(self, f):
        return f["standing"] if f["standing"] > 0.0 else self.tops[f["path"]]

    def check_kind(self, key, name, armed):
        f, c = self.facts[key], self.kind_def(name)
        a = f["actor"]
        self.assertAlmostEqual(c["height"], self.height_of(f), places=2, msg=key)
        self.assertAlmostEqual(c["radius"], f["radius"], places=3, msg=key)
        self.assertAlmostEqual(c["autoaim"], f["autoaim"], places=3, msg=key)
        self.assertAlmostEqual(c["turn"], f["turn"], places=3, msg=key)
        self.assertEqual(c["armed"], armed, key)
        self.assertEqual((c["aim"] == "GP_AIM_INCONSEQUENTIAL"), bool(f["unit_flags"] >> 19 & 1), key)   # _unit_is_inconsequential_bit
        if "move_front" in f:
            self.assertAlmostEqual(c["speed"], f["move_front"][2], delta=0.03, msg=key)   # F-AI-SPEED: the clip's own wu/s (was over MARINE_SPEED)
        else:
            self.assertEqual(c["speed"], 0.0, key)   # the hovering kinds never walk
        return f, c, a

    def test_flood_combat_form(self):
        f, c, a = self.check_kind("floodcombat_human", "FLOODCOMBAT", 1)
        self.assertEqual((c["health"], c["shield"]), (a["body_vitality"], a["shield_vitality"]))   # the unarmed variant: 100 / 0
        elite = self.facts["floodcombat_elite"]
        for got, want in zip((elite["standing"], elite["radius"], elite["autoaim"]), (0.7, 0.2, 0.07)):   # the elite form refined at the variant link
            self.assertAlmostEqual(got, want, places=5)
        self.assertIn("#define GP_FLOOD_ELITE_FORM_HEIGHT 0.65f", GAMEPLAY_C)
        self.assertLess(f["standing"], 0.65)
        self.assertGreater(elite["standing"], 0.65)
        self.assertRegex(GAMEPLAY_C, r"a->height = b->standing_height; a->radius = 0\.20f; a->autoaim_width = 0\.07f;")

    def test_infection_form(self):
        f, c, a = self.check_kind("flood_infection", "INFECTION", 0)
        self.assertAlmostEqual(c["health"], a["body_vitality"], places=3)
        self.assertEqual(c["shield"], 0.0)

    def test_carrier(self):
        f, c, a = self.check_kind("floodcarrier", "CARRIER", 0)
        self.assertEqual((c["health"], c["shield"]), (a["body_vitality"], a["shield_vitality"]))

    def test_sentinel(self):
        f, c, a = self.check_kind("sentinel", "SENTINEL_K", 1)
        self.assertEqual((c["health"], c["shield"]), (a["body_vitality"], a["shield_vitality"]))
        self.assertIn("flying", a["flags"])   # the actr flag the stationary hover stands in for

    def test_monitor(self):
        f, c, a = self.check_kind("monitor", "MONITOR", 0)
        self.assertEqual((c["health"], c["shield"]), (a["body_vitality"], a["shield_vitality"]))
        self.assertIn("flying", a["flags"])

    def check_melee(self, melee, unit, anim="melee_attack"):
        f, c = self.facts[unit], self.melee_def(melee)
        a, j, clip = f["actor"], f["jpt"], f[anim]
        self.assertAlmostEqual(c["lower"], j["lower"], places=3, msg=melee)
        self.assertEqual((c["lo"], c["hi"]), j["upper"], melee)
        self.assertEqual(c["radius"], j["radius"][1], melee)
        self.assertAlmostEqual(c["range"], a["fudge"], places=3, msg=melee)
        self.assertEqual(c["charge"], round(a["charge_time"] * 30), melee)
        self.assertEqual((c["key"], c["frames"]), (clip["key"], clip["frames"]), melee)
        self.assertAlmostEqual(c["key_x"], clip["key_x"], places=3, msg=melee)
        self.assertAlmostEqual(c["total_x"], clip["total_x"], places=3, msg=melee)
        return f, c, a

    def test_melee_defs(self):
        self.check_melee("melee_flood_elite", "floodcombat_elite")
        self.check_melee("melee_flood_human", "floodcombat_human")
        f, c, a = self.check_melee("melee_infection", "flood_infection")
        self.assertEqual(c["suicide"], 0.0)
        self.assertNotIn("suicidal_melee_attack", a["flags"])
        f, c, a = self.check_melee("melee_carrier", "floodcarrier")
        self.assertEqual(c["suicide"], 1.0)
        self.assertIn("suicidal_melee_attack", a["flags"])
        self.assertAlmostEqual(c["sense"], a["suicide_sensing"], places=3)
        self.assertTrue(f["unit_flags"] >> 8 & 1)   # _unit_melee_attack_is_fatal_bit
        self.assertEqual(f["jpt"]["path"], self.facts["floodcombat_elite"]["jpt"]["path"])   # the carrier's bipd names the combat elite's jpt!
        self.assertEqual(f["spawned"], "characters\\flood_infection\\flood_infection")      # the burst of infection forms (not modelled)
        self.assertEqual(f["spawned_count"], (3, 6))
        for name in ("melee_hunter", "melee_sword", "melee_elite"):
            self.assertEqual(self.melee_def(name)["suicide"], 0.0, name)   # the older defs gained the two fields at 0


def melee_numbers(name):
    """The 12 initialiser numbers of `static const melee_def_t <name>` in src/gameplay.c, by field."""
    m = re.search(r"static const melee_def_t %s = \{([^}]*)\};" % name, GAMEPLAY_C)
    assert m, name
    v = [x.strip() for x in m.group(1).split(",")]
    keys = ("lower", "lo", "hi", "radius", "range", "key_x", "total_x", "charge", "key", "frames", "suicide", "sense")
    return {k: float(x.rstrip("f")) for k, x in zip(keys, v)}


def c_define(name):
    m = re.search(r"#define %s\s+(.*?)(?:\s*/\*.*)?$" % name, (ROOT / "src/gameplay.h").read_text(encoding="utf-8"), re.M)
    assert m, name
    return m.group(1).strip()


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless(tags_available("c40"), "cache tags / tags.pak of c40 not available")
class PermutationChargeAndPopTests(unittest.TestCase):
    """Lane C, 2026-10-20: the melee attack permutation chains, the charge rule, the pops of units destroyed after dying and the hover volume, against the c40 tags
    (the map that holds every unit); tools/assets/probe_actor_kinds.py prints the same numbers."""

    @classmethod
    def setUpClass(cls):
        import halotags as ht
        import probe_actor_kinds as probe
        cls.probe = probe
        cls.facts = probe.probe("c40")
        cls.map = ht.load_map("c40")

    # ---- item 2: the permutation drawn at the strike ----
    def check_chain(self, unit, head_name, tail_name, head_def, tail_def):
        chains = self.facts[unit]["melee_chains"]
        head, tail = chains[head_name], chains[tail_name]
        self.assertEqual(head["next"], tail["index"], unit)
        self.assertEqual(tail["next"], -1, unit)
        self.assertEqual((head["weight"], tail["weight"]), (0.5, 1.0), unit)   # the cumulative normalized weights model_animations.c:743 compares the draw with
        self.assertIn("#define GP_MELEE_HEAD_WEIGHT 0.5f", GAMEPLAY_C)
        for name, clip in ((head_def, head), (tail_def, tail)):
            c = melee_numbers(name)
            self.assertEqual((c["frames"], c["key"]), (clip["frames"], clip["key"]), name)
            self.assertAlmostEqual(c["key_x"], clip["key_x"], places=3, msg=name)
            self.assertAlmostEqual(c["total_x"], clip["total_x"], places=3, msg=name)

    def test_the_sword_class_chain(self):
        self.check_chain("elite", "stand sword melee%0", "stand sword melee%1", "melee_sword", "melee_sword_b")

    def test_the_flood_elite_form_chain(self):
        self.check_chain("floodcombat_elite", "stand pistol melee%0", "stand pistol melee%1", "melee_flood_elite", "melee_flood_elite_b")
        self.assertIn("head == &melee_flood_elite ? &melee_flood_elite_b", GAMEPLAY_C)
        self.assertIn("head == &melee_sword ? &melee_sword_b", GAMEPLAY_C)

    def test_every_other_unit_has_one_clip(self):
        for key, f in self.facts.items():
            if key not in ("elite", "floodcombat_elite"):
                self.assertEqual(f["melee_chains"], {}, key)   # no draw: gameplay.c draws only where the chain is, so these strikes use no random number

    def test_the_head_times_the_strike_and_the_picked_clip_the_swing(self):
        """gameplay.c: the strike test reads the head (units.c:1344), melee_update plays melee_picked(head, perm)"""
        self.assertRegex(GAMEPLAY_C, r"melee_swing\(g, a, slot, melee_picked\(def, a->melee_perm\), world\)")
        self.assertRegex(GAMEPLAY_C, r"melee_try_strike\(g, a, def, &t\)")
        self.assertRegex(GAMEPLAY_C, r"a->melee_perm = melee_next\(def\) && frand\(g\) > GP_MELEE_HEAD_WEIGHT \? 1 : 0;")

    @unittest.skipUnless(tags_available(*MAPS), "cache tags / tags.pak of the ten maps not available")
    def test_the_sword_class_labels_of_every_map(self):
        """melee_def_of picks the sword numbers by the weapon CLASS the label selects (units.c:10658): fb, pb and 'c needler' in the elite graph of every map"""
        import halotags as ht
        import convert_anims as ca
        source = re.search(r"static const melee_def_t \*melee_def_of\(.*?\n\}", GAMEPLAY_C, re.S).group(0)
        in_source = set(re.findall(r'strcmp\(v->weapon_label, "([^"]+)"\) == 0', source))
        self.assertEqual(in_source, {"fb", "pb", "c needler"})
        seen = 0
        for name in MAPS:
            m = ht.load_map(name)
            for tag in m.tags:
                if tag.cls != "bipd" or tag.path.lower() not in ("characters\\elite\\elite", "characters\\elite\\elite special"):
                    continue
                antr = tag.node["animation graph"].tag.node
                clips = list(antr["animations"])
                labels = ca.melee_labels(antr)
                sword = {l for l, c in labels.items() if c >= 0 and clips[c]["name"].startswith("stand sword melee")}
                pistol = {l for l, c in labels.items() if c >= 0 and clips[c]["name"] == "stand pistol melee"}
                self.assertEqual(sword, in_source, (name, tag.path))
                self.assertEqual(pistol, {"pr", "hp", "pp", "ne"}, (name, tag.path))
                self.assertEqual(sword | pistol, {l for l, c in labels.items() if c >= 0}, (name, tag.path))
                seen += 1
        self.assertGreater(seen, 8)

    # ---- item 1: the charge rule ----
    def test_actr_flags_of_the_charge_rule(self):
        want = {"floodcombat_human": ("charge_in_attacking_mode",), "floodcombat_elite": ("charge_in_attacking_mode",),
                "flood_infection": ("always_charge",), "floodcarrier": ("always_charge",)}
        for key, f in self.facts.items():
            flags = set(f["actor"]["flags"]) if f["actor"] else set()
            charge = flags & {"always_charge", "charge_in_attacking_mode"}
            self.assertEqual(charge, set(want.get(key, ())), key)   # everything else (sentinel, monitor, marine, covenant) fights
        self.assertIn("swarm_actor", self.facts["flood_infection"]["actor"]["flags"])
        self.assertIn("always_berserk_in_attacking_mode", self.facts["floodcarrier"]["actor"]["flags"])
        body = re.search(r"int gameplay_actor_charges\(.*?\n\}", GAMEPLAY_C, re.S).group(0)
        self.assertIn("case GP_INFECTION: case GP_CARRIER: return 1;", body)
        self.assertIn("case GP_FLOODCOMBAT: return melee_only(a) || !defending;", body)
        self.assertNotIn("GP_SENTINEL_K", body)

    def test_ai_asks_the_charge_rule_before_it_picks_a_position(self):
        ai = (ROOT / "src/ai.c").read_text(encoding="utf-8")
        squad = re.search(r"static void squad_tick\(.*?\n\}", ai, re.S).group(0)
        self.assertLess(squad.index("gameplay_actor_charges(a, defending)"), squad.index("squad_mask(q, defending"))
        self.assertLess(squad.index("gameplay_actor_charges(a, defending)"), squad.index("pick_position("))

    def test_ai_and_gameplay_together_on_the_flood(self):
        import os
        import shutil
        import subprocess
        import tempfile
        cc = shutil.which(os.environ.get("CC", "gcc"))
        bin_ = ROOT / "assets_build/c40/weapons.bin"
        if not cc or not bin_.exists():
            self.skipTest("host gcc or the c40 weapons.bin missing")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "ai_flood.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/ai_flood_test.c"),
                            *[str(ROOT / "src" / s) for s in ("ai.c", "ai_nav.c", "campaign.c", "gameplay.c", "weapon.c", "collision.c")], "-lm", "-o", str(exe)],
                           check=True)
            out = subprocess.run([str(exe), str(bin_)], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn("ai_flood_test ok", out.stdout)
        self.assertNotIn("FAIL", out.stdout)

    def test_the_flood_over_the_real_a10_map(self):
        """tests/ai_flood_walk_test.c: the same units over the real a10a BSP, nav portals and ai.bin (a10 has no Flood: they are placed at its real positions)"""
        import os
        import shutil
        import subprocess
        import tempfile
        cc = shutil.which(os.environ.get("CC", "gcc"))
        bsp = ROOT / "assets_build/a10/bsp"
        need = [bsp / "a10a.dcc", bsp / "a10a.dcb", bsp / "a10a.dcv", ROOT / "assets_build/a10/campaign/ai.bin", ROOT / "assets_build/c40/weapons.bin"]
        if not cc or not all(n.exists() for n in need):
            self.skipTest("host gcc or the built a10 / c40 assets missing")
        c40_dcm = ROOT / "assets_build/c40/bsp/c40_a.dcm"
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "ai_flood_walk.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/ai_flood_walk_test.c"),
                            *[str(ROOT / "src" / s) for s in ("ai.c", "ai_nav.c", "campaign.c", "gameplay.c", "weapon.c", "collision.c", "actor_mover.c", "bipmove.c")],
                            "-lm", "-o", str(exe)], check=True)
            # the old mover (the fallback): coll_slide_height + coll_ground
            out = subprocess.run([str(exe), *map(str, need)], capture_output=True, text=True, cwd=ROOT, env=dict(os.environ, AI_MOVER="old"))
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertIn("ai_flood_walk_test ok", out.stdout)
            self.assertIn("mover_bip 0", out.stdout)
            self.assertNotIn("FAIL", out.stdout)
            if not c40_dcm.exists():
                return
            # OpenCE's biped mover with the real Flood rows: a10a's features with the c40 map's phys section (the combat forms and the climbs_anything infection form)
            sys.path.insert(0, str(ROOT / "tools/assets"))
            import collision_features as cf
            import convert_collision as cc2
            idx, pak = cc2.read_index(ROOT / "assets_build/a10"), cc2.read_pak(ROOT / "assets_build/a10")
            a10a = next(i for i, (c, _) in pak.items() if c == "sbsp" and idx[i][1].replace("\\", "/").split("/")[-1] == "a10a")
            c40 = cf.Dcm(c40_dcm.read_bytes())
            data, _ = cc2.convert_features(pak[a10a][1], c40.data[c40.h["off_phys"]:c40.h["off_phys"] + c40.h["phys_bytes"]])
            dcm = Path(tmp) / "a10a_flood.dcm"
            dcm.write_bytes(data)
            out = subprocess.run([str(exe), *map(str, need), str(dcm)], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn("ai_flood_walk_test ok", out.stdout)
        self.assertIn("mover_bip 1", out.stdout)
        self.assertNotIn("FAIL", out.stdout)

    def test_steering_that_follows_a_moving_body(self):
        """tests/ai_steer_follow_test.c (no assets): a moving player no longer resets a stuck Flood form's detour and strikes (the plan key was the exact bytes of
        last_target), and the A* over the portals runs when the player's cluster changes, not on every step."""
        import os
        import shutil
        import subprocess
        import tempfile
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc missing")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "ai_steer_follow.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/ai_steer_follow_test.c"),
                            *[str(ROOT / "src" / s) for s in ("ai.c", "ai_nav.c", "campaign.c", "gameplay.c", "weapon.c", "collision.c")], "-lm", "-o", str(exe)],
                           check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn("ai_steer_follow_test ok", out.stdout)
        self.assertNotIn("FAIL", out.stdout)

    def test_the_hard_ping_clip_query_is_declared_and_used_by_classify_ping(self):
        """A hard ping ends a melee swing only when the ping has a clip (units.c:6833); gameplay.c asks the level's animator in the tick of the damage (the
        animator runs once a frame, so its own verdict depended on how many ticks the frame held)."""
        header = (ROOT / "src/gameplay.h").read_text(encoding="utf-8")
        self.assertIn("typedef int (*gameplay_ping_clip_fn)(void *user, int actor, unsigned kind, unsigned side, unsigned part);", header)
        self.assertIn("void gameplay_set_ping_clip_query(gameplay_ping_clip_fn query, void *user);", header)
        classify = re.search(r"static void classify_ping\(.*?\n\}", GAMEPLAY_C, re.S).group(0)
        self.assertIn("ping_clip_query(", classify)
        self.assertIn("swing_is_fatal(a)", classify)
        swing = re.search(r"static void melee_swing\(.*?\n\}", GAMEPLAY_C, re.S).group(0)
        self.assertNotIn("a->ping_kind == GP_PING_HARD) { melee_end(a)", swing)   # no ping test in the swing's tick: it ended any swing on any hard ping, clip or not
        self.assertNotIn("units.c:4542", GAMEPLAY_C)   # that line is the grenade-throw state list, not a melee rule

    # ---- item 3: the pops ----
    def test_burst_constants(self):
        f = self.facts["floodcarrier"]
        self.assertTrue(f["destroyed_after_dying"])
        self.assertEqual(f["spawned"], "characters\\flood_infection\\flood_infection")
        self.assertEqual(f["spawned_count"], (int(c_define("GP_BURST_FORMS_MIN")), int(c_define("GP_BURST_FORMS_MAX"))))
        self.assertEqual(c_define("GP_BURST_THROW"), "(%.1ff * 0.033333335f)" % f["spawned_velocity"])   # units.c:1639 `spawn_throw_velocity * 0.033333335f`
        self.assertIn("GP_EVENT_ACTOR_MELEE = 4096, GP_EVENT_CARRIER_BURST = 8192", (ROOT / "src/gameplay.h").read_text(encoding="utf-8"))

    def test_carrier_pop_is_the_body_destroyed_jpt(self):
        pop = self.facts["floodcarrier"]["pop"]
        self.assertEqual(pop["radius"], (1.0, 2.0))
        self.assertEqual((pop["lower"], pop["upper"]), (40.0, (70.0, 85.0)))
        self.assertEqual(pop["flags"] & (1 | 8), 0)   # does not hurt owner / friends are clear: the pop hurts everything inside the cutoff
        self.assertRegex(GAMEPLAY_C, r"area_damage\(g, slot, a->faction, NULL, at, 40\.0f, 70\.0f, 85\.0f, 1\.0f, 2\.0f, 0\.0f, GP_AD_JPT_ONLY, WPN_DAMAGE_AREA, world\)")

    def test_infection_pop_is_the_infection_form_pop_jpt(self):
        f = self.facts["flood_infection"]
        self.assertTrue(f["destroyed_after_dying"])
        self.assertIsNone(f["spawned"])
        pop = f["pop"]
        self.assertEqual(pop["radius"], (0.5, 0.75))
        self.assertEqual((pop["lower"], pop["upper"]), (1.0, (1.0, 1.0)))
        self.assertEqual(pop["flags"], 4096)   # _damage_infection_form_pop_bit (12): only other units with the inconsequential bit
        self.assertTrue(f["unit_flags"] >> 19 & 1)   # the inconsequential unit flag: what the pop looks for (gameplay.c GP_AIM_INCONSEQUENTIAL)
        self.assertIn("const float falloff = 0.5f, cutoff = 0.75f;", GAMEPLAY_C)
        self.assertIn("damage_amount(g, 1.0f, 1.0f, 1.0f, scale)", GAMEPLAY_C)
        self.assertIn("b->aim_flags & GP_AIM_INCONSEQUENTIAL", GAMEPLAY_C)

    def test_the_units_that_pop_are_the_carrier_the_infection_form_and_the_sentinel(self):
        """The units destroyed after dying (unit flag bit 1) among the c40 units: the carrier, the infection form and the sentinel. The sentinel's death effect
        (jpt characters\\sentinel\\explosion: radius 0.3 / 1.0, 30 / 60, flags 32) is gameplay.c sentinel_pop since lane A, 2026-10-20."""
        popping = {k for k, f in self.facts.items() if f["destroyed_after_dying"]}
        self.assertEqual(popping, {"flood_infection", "floodcarrier", "sentinel"})
        pop = self.facts["sentinel"]["pop"]
        self.assertEqual((pop["radius"], pop["lower"], pop["upper"], pop["flags"]), ((0.30000001192092896, 1.0), 30.0, (60.0, 60.0), 32))
        self.assertEqual(pop["flags"] & (1 | 8), 0)   # it does not spare the owner or friends (GP_AD_JPT_ONLY in area_damage: the pop hurts allies too, faithful)
        self.assertRegex(GAMEPLAY_C, r"area_damage\(g, slot, a->faction, NULL, a->pos, 30\.0f, 60\.0f, 60\.0f, 0\.3f, 1\.0f, 0\.0f, GP_AD_JPT_ONLY, WPN_DAMAGE_AREA, world\)")
        body = re.search(r"static void destroyed_after_dying\(.*?\n\}", GAMEPLAY_C, re.S).group(0)
        self.assertIn("a->kind != GP_SENTINEL_K", body)
        self.assertIn("sentinel_pop(g, a, slot, world)", body)

    @unittest.skipUnless(tags_available("c10", "c20", "c40", "d20", "d40"), "cache tags / tags.pak of the Flood maps not available")
    def test_no_biped_has_the_random_speed_increase(self):
        """#46: bipeds.c:3581-3590 scales a biped's root motion by 1 + difficulty x (index % 137) x 0.0073 only with _biped_random_speed_increase_bit (biped_definitions.h
        bit 11); no unit of the Flood maps sets it, the infection form included, so OpenCE's movement_scale is 1.0 and gameplay.c's one infection speed is exact."""
        for name in ("c10", "c20", "c40", "d20", "d40"):
            facts = self.facts if name == "c40" else self.probe.probe(name)
            for unit, f in facts.items():
                self.assertNotIn("random_speed_increase", f["biped_flags"], (name, unit))
        self.assertEqual(self.probe.BIPED_FLAGS.index("random_speed_increase"), 11)
        self.assertIn("no shipped biped of the ten maps sets it", GAMEPLAY_C)

    @unittest.skipUnless(tags_available(*MAPS), "cache tags / tags.pak of the ten maps not available")
    def test_infection_toughness_rows_are_the_same_in_every_map(self):
        import halotags as ht
        want = (-0.4, 0.0, 0.5, 1.0)
        self.assertIn("infection_toughness[4] = { -0.4f, 0.0f, 0.5f, 1.0f };", GAMEPLAY_C)
        for name in MAPS:
            got = self.probe.infection_toughness(ht.load_map(name))
            for a, b in zip(got, want):
                self.assertAlmostEqual(a, b, places=5, msg=name)

    # ---- item 4: the hover volume ----
    def test_only_the_sentinel_straddles_its_origin(self):
        """The biped origin is the pill centre for the centred, spherical bipeds (bipeds.c:675 biped_get_physics_pill adds the radius only when the flag is clear);
        a flying one is not lifted at placement (bipeds.c:953 biped_adjust_placement). Only the sentinel's collision model reaches below the origin."""
        sentinel = self.facts["sentinel"]
        self.assertEqual({"flying", "pill_centered_at_origin", "spherical"}, set(sentinel["biped_flags"]))
        low, high = sentinel["collision_z"]
        self.assertAlmostEqual(low, -0.2, places=2)
        self.assertAlmostEqual(high, 0.233, places=3)
        for key in ("monitor", "flood_infection"):
            self.assertGreaterEqual(self.facts[key]["collision_z"][0], -0.03, key)   # the monitor and the infection form stand on their origin: pos is their base, as gameplay.c has it
        # gameplay.c: height = the model top 0.233 and radius = the collision radius 0.38 (the physics pill) for the sentinel, the capsule's three spheres are
        # r + s * (height / 2 - r): with r > height / 2 they sit at 0.38, 0.1165, -0.147 above pos and cover the lower half too
        self.assertIn("{ 80.0f, 0.0f, 0.233f, 0.38f,", GAMEPLAY_C)
        r, h = 0.38, 0.233
        centres = [r + s * (h * 0.5 - r) for s in range(3)]
        self.assertLess(min(centres), 0.0)
        self.assertLess(min(centres) - r, low)   # the blob reaches below the model's bottom (-0.2), not short of it
        self.assertGreater(max(centres) + r, high)   # and above its top: over-tall, which is the real mismatch
        # lane A: shots and blows test gameplay.c body_volume instead: one sphere of the model's half width at the middle of its z extent (pos, height and radius stay
        # for the other modules: body_part's bands, aim.c, level.c)
        z = float(re.search(r"#define GP_SENTINEL_VOLUME_Z (\S+)f", GAMEPLAY_C).group(1))
        radius = float(re.search(r"#define GP_SENTINEL_VOLUME_RADIUS (\S+)f", GAMEPLAY_C).group(1))
        self.assertAlmostEqual(z, (low + high) / 2, places=3)
        self.assertLessEqual(radius, 0.26 + 1e-6)   # the model is 0.52 wide (y +-0.26): the sphere is never wider than it
        self.assertLess(abs((z - radius) - low), 0.06)   # and ends within 0.06 of the model's bottom and of its top
        self.assertLess(abs((z + radius) - high), 0.06)
        self.assertIn("if (a->kind == GP_SENTINEL_K) {", re.search(r"static volume_t body_volume\(.*?\n\}", GAMEPLAY_C, re.S).group(0))


if __name__ == "__main__":
    unittest.main()

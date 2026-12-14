"""AI melee swing clips: the 'DCMC' bake (tools/assets/convert_anims.py bake_melee: the stand seat's weapon CLASS melee attack animation per weapon
label and its permutation chain), its key in anims.pak and who gets it (MELEE_MAPS: every map but a10), the numbers gameplay.c times the swing with
(both permutations of the sword and the flood elite) against the baked clips, and the text-level wiring in src/level.c.  The C readers are
tests/anim_test.c synthetic_melee (anim_melee_find, anim_melee_next; run by tests/test_anim_fire.py HostTests); the level glue over the real b30 graphs
and the real gameplay.c swing, both permutations, is tests/test_actor_death.py (melee_tests)."""
import json
import re
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "assets_build"
sys.path.insert(0, str(ROOT / "tools/assets"))
from tests import invader_defs   # the invader schema: a named skip before the first reader (a KeyError without the definitions)
INVADER = invader_defs.present()
sys.path.insert(0, str(ROOT / "tests"))   # opence_path, whatever the working directory
if INVADER:
    import convert_anims as ca   # noqa: E402
else:
    ca = None

from opence_path import UNAVAILABLE, opence_file  # noqa: E402

UNITS_H = opence_file("units/units.h")   # None: OPENCE_SOURCE unset or missing


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
class Clip:
    """what anim_lib.load_antr gives bake_melee: name, frames, next, usable"""
    def __init__(self, name, frames=20, next_=-1, usable=True):
        self.name, self.frames, self.next = name, frames, next_
        self.data = True if usable else None


@unittest.skipUnless(XISO, xiso_config.REASON)
class Node(dict):
    pass


def graph(*seats):
    """seats: (label, [class, ...]); class: (melee animation index or None, [weapon type label, ...])"""
    out = []
    for label, classes in seats:
        weapons = []
        for melee, labels in classes:
            slots = [None] * ca.MELEE_SLOT + [melee]
            weapons.append(Node(**{"animations": [Node(animation=a) for a in slots], "weapon types": [Node(label=wl) for wl in labels]}))
        out.append(Node(label=label, weapons=weapons))
    return Node(units=out)


def bake(node, clips, weights=None, keys=None):
    fields = [(weights[i] if weights else 1.0, i) for i in range(len(clips))]
    return ca.bake_melee(node, clips, fields, keys or [10 + i for i in range(len(clips))], ca.usable_index(clips))


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless(INVADER, invader_defs.REASON)
class BakeTests(unittest.TestCase):
    def test_the_slot_is_the_opence_melee_attack_entry(self):
        """units.h: the weapon class animation list; unit_animation_set_state (units.c:10658) reads _unit_weapon_class_animation_melee_attack"""
        if UNITS_H is None:
            self.skipTest(UNAVAILABLE)
        text = UNITS_H.read_text(encoding="utf-8", errors="replace")
        text = text[text.index("_unit_weapon_class_animation_idle = 0,"):]
        classes = re.findall(r"_unit_weapon_class_animation_(\w+)", text[:text.index("}")])
        self.assertEqual(classes.index("melee_attack"), ca.MELEE_SLOT)
        units_c = Path(str(UNITS_H).replace("units.h", "units.c")).read_text(encoding="utf-8", errors="replace")
        self.assertRegex(units_c, r"case _unit_state_melee_attack:\s*weapon_class_animation_index = _unit_weapon_class_animation_melee_attack;")   # the state -> slot mapping of unit_animation_set_state

    def test_the_slot_is_the_class_not_the_weapon_type(self):
        node = graph(("stand", [(7, ["pr", "hp"]), (9, ["fb"])]))
        blob, report = bake(node, [Clip(f"c{i}") for i in range(12)])
        f = ca.read_melee(blob)
        self.assertEqual(f["labels"], {"pr": 7, "hp": 7, "fb": 9})
        self.assertEqual(report["labels"], {"pr": 7, "hp": 7, "fb": 9})
        self.assertEqual(report["with_clips"], 3)

    def test_only_the_stand_seat_and_the_last_class_with_a_label_win(self):
        node = graph(("crouch", [(1, ["pr"])]), ("Stand", [(2, ["pr", "ne"]), (3, ["pr"])]))   # units.c:8192: a later class replaces; case-insensitive seat
        blob, _ = bake(node, [Clip(f"c{i}") for i in range(5)])
        self.assertEqual(ca.read_melee(blob)["labels"], {"pr": 3, "ne": 2})

    def test_a_class_with_no_melee_animation_has_a_row_with_no_clip(self):
        node = graph(("stand", [(None, ["pr"]), (4, ["fb"])]))
        blob, report = bake(node, [Clip(f"c{i}") for i in range(6)])
        self.assertEqual(ca.read_melee(blob)["labels"], {"pr": -1, "fb": 4})
        self.assertEqual(report["with_clips"], 1)

    def test_unarmed_is_the_empty_label(self):
        node = graph(("stand", [(2, [None, "pr"])]))
        blob, _ = bake(node, [Clip(f"c{i}") for i in range(4)])
        self.assertEqual(ca.read_melee(blob)["labels"], {"": 2, "pr": 2})

    def test_indices_go_through_usable_index_and_a_lost_clip_is_none(self):
        clips = [Clip("gone", usable=False), Clip("a"), Clip("lost", usable=False), Clip("b")]
        node = graph(("stand", [(3, ["pr"]), (2, ["fb"])]))   # b (antr 3) is the second baked clip; lost (antr 2) has no data
        blob, report = bake(node, clips)
        self.assertEqual(ca.read_melee(blob)["labels"], {"pr": 1, "fb": -1})
        self.assertEqual(report["dropped"], ["lost"])

    def test_the_chain_carries_weights_next_and_the_key_frame(self):
        clips = [Clip("sword%0", 28, 1), Clip("sword%1", 35, -1), Clip("other", 10)]
        node = graph(("stand", [(0, ["fb"])]))
        blob, report = bake(node, clips, weights=[0.5, 1.0, 1.0], keys=[15, 13, 4])
        chains = ca.read_melee(blob)["chains"]
        self.assertEqual(chains, {0: (1, 0.5, 15), 1: (-1, 1.0, 13)})   # `other` is no label's clip: not listed
        self.assertEqual([(c["name"], c["frames"], c["key_frame"]) for c in report["chains"]], [("sword%0", 28, 15), ("sword%1", 35, 13)])

    def test_a_chain_cut_where_its_next_is_not_baked_and_a_loop_ends(self):
        clips = [Clip("a", 10, 1), Clip("b", 10, 2, usable=False), Clip("c")]
        blob, _ = bake(graph(("stand", [(0, ["x"])])), clips)
        self.assertEqual(ca.read_melee(blob)["chains"], {0: (-1, 1.0, 10)})
        clips = [Clip("a", 10, 1), Clip("b", 10, 0)]
        blob, _ = bake(graph(("stand", [(0, ["x"])])), clips)
        self.assertEqual(set(ca.read_melee(blob)["chains"]), {0, 1})   # visited once each

    def test_the_layout_is_the_documented_one(self):
        blob, _ = bake(graph(("stand", [(1, ["pr"])])), [Clip("a"), Clip("b")])
        self.assertEqual(blob[:4], b"DCMC")
        self.assertEqual(struct.unpack_from("<HH", blob, 4), (1, 1))
        self.assertEqual(blob[8:24].rstrip(b"\0"), b"pr")
        self.assertEqual(struct.unpack_from("<hH", blob, 24), (1, 0))
        self.assertEqual(struct.unpack_from("<hhfHH", blob, 28), (1, -1, 1.0, 11, 0))
        self.assertEqual(len(blob), 8 + 20 + 12)

    def test_a_label_of_16_characters_is_refused(self):
        with self.assertRaises(ValueError):
            bake(graph(("stand", [(0, ["0123456789abcdef"])])), [Clip("a")])


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless(INVADER, invader_defs.REASON)
class KeyAndGateTests(unittest.TestCase):
    def test_the_key_is_unique_and_survives_custom_models(self):
        keys = {"graph": ca.GRAPH_KEY, "arms": ca.ARMS_KEY, "stance": ca.STANCE_KEY, "device": ca.DEVICE_KEY, "damage": ca.DAMAGE_KEY,
                "fire": ca.FIRE_KEY, "mouth": ca.MOUTH_KEY}
        self.assertNotIn(ca.MELEE_KEY, keys.values())
        self.assertGreaterEqual(ca.MELEE_KEY, 0x20000000)   # custom_models.apply keeps every key >= 0x20000000
        antr = 0x0FFFFFFF   # an antr tag index never reaches bit 28 (a map has a few thousand tags)
        taken = {k | antr for k in keys.values()} | {k | 1 for k in keys.values()}
        self.assertNotIn(ca.MELEE_KEY | antr, taken)
        self.assertNotIn(ca.MELEE_KEY | 1, taken)
        self.assertEqual(ca.MELEE_KEY & 0xE0000000, ca.DEVICE_KEY)   # export_vehicles.py tells DCVS from DCMC by the magic
        header = (ROOT / "src/anim.h").read_text(encoding="utf-8")
        self.assertIn(f"#define ANIM_MELEE_KEY 0x{ca.MELEE_KEY:08X}u", header)

    def test_every_map_but_a10_bakes_melee(self):
        self.assertNotIn("a10", ca.MELEE_MAPS)   # a10 must keep its anims.pak byte for byte (tests/test_a10_pak_unchanged.py)
        self.assertTrue({"a30", "a50", "b30"} <= set(ca.MELEE_MAPS))   # the compiled campaigns that fight with elites and hunters
        self.assertTrue({"c10", "c20", "c40", "d20", "d40"} <= set(ca.MELEE_MAPS))   # the Flood: the floodcombat elite's 51 / 37 frame chain, the human, the carrier, the infection form
        self.assertEqual(set(ca.MELEE_MAPS), {"a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"})

    def test_the_built_a10_pak_has_no_dcmc(self):
        pak = BUILD / "a10/anims.pak"
        if not pak.exists():
            self.skipTest("a10 not built")
        self.assertEqual(self.melee_rows(pak), [])
        report = BUILD / "a10/anims.json"
        if report.exists():
            self.assertFalse([k for k in json.loads(report.read_text()) if k.startswith("melee")])

    @staticmethod
    def melee_rows(pak):
        data = pak.read_bytes()
        count = struct.unpack_from("<I", data, 4)[0]
        rows = []
        for i in range(count):
            key, offset, size = struct.unpack_from("<III", data, 8 + 12 * i)
            if data[offset:offset + 4] == b"DCMC":
                rows.append((key, data[offset:offset + size]))
        return rows


def melee_defs():
    """gameplay.c melee_def_t initialisers by name, with the field names from the struct (so a field added to it moves nothing here)"""
    text = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
    body = re.search(r"typedef struct \{([^{}]*)\} melee_def_t;", text).group(1)
    body = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
    names = []
    for decl in body.split(";"):
        parts = decl.strip().split(None, 1)
        if len(parts) == 2:
            names += [n.strip() for n in parts[1].split(",")]
    out = {}
    for name, init in re.findall(r"static const melee_def_t (melee_\w+)\s*=\s*\{([^}]*)\}", text):
        tokens = [v.strip() for v in re.sub(r"/\*.*?\*/", "", init, flags=re.S).split(",") if v.strip()]
        if tokens and all(t.startswith(".") for t in tokens):   # designated initialisers
            out[name] = {t[1:].split("=")[0].strip(): float(t.split("=")[1].strip().rstrip("f")) for t in tokens}
        else:
            out[name] = dict(zip(names, (float(t.rstrip("f")) for t in tokens)))
    return out


class MeleeBaked:
    """A built map's anims.pak / anims.json (mixin: the subclasses name the map and say who fights with melee there)"""
    name = ""
    hunter = False

    @classmethod
    def setUpClass(cls):
        cls.report = json.loads((BUILD / cls.name / "anims.json").read_text())
        cls.rows = KeyAndGateTests.melee_rows(BUILD / cls.name / "anims.pak")

    def setUp(self):
        if not any(k.startswith("melee") for k in self.report):
            self.skipTest(f"{self.name} anims.pak baked before DCMC (python tools/assets/build_map.py --map {self.name} --only anims)")

    def test_elite_and_hunter_have_rows_and_the_others_do_not(self):
        self.assertIn("melee characters\\elite\\elite", self.report)
        self.assertEqual(self.hunter, "melee characters\\hunter\\hunter" in self.report)
        for other in ("jackal\\jackal", "grunt\\grunt", "marine\\marine", "cyborg\\cyborg"):
            self.assertNotIn(f"melee characters\\{other}", self.report)
        self.assertEqual(len(self.rows), 2 if self.hunter else 1)
        antrs = {self.report["melee characters\\elite\\elite"]["antr_tag"]}
        if self.hunter:
            antrs.add(self.report["melee characters\\hunter\\hunter"]["antr_tag"])
        for key, blob in self.rows:
            self.assertEqual(key & 0xF0000000, ca.MELEE_KEY)
            f = ca.read_melee(blob)
            self.assertIn(key & 0x0FFFFFFF, antrs)
            self.assertTrue(f["labels"])

    def test_the_labels_and_clips_of_the_actors(self):
        elite = self.report["melee characters\\elite\\elite"]
        names = {c["clip"]: c for c in elite["chains"]}
        pistol, sword = elite["labels"]["pr"], elite["labels"]["fb"]
        self.assertEqual({l: elite["labels"][l] for l in ("pr", "hp", "pp", "ne")}, {l: pistol for l in ("pr", "hp", "pp", "ne")})   # the pistol class
        self.assertEqual({l: elite["labels"][l] for l in ("pb", "c needler", "fb")}, {l: sword for l in ("pb", "c needler", "fb")})   # rifle and sword classes
        self.assertEqual((names[pistol]["name"], names[pistol]["frames"], names[pistol]["key_frame"], names[pistol]["next"]), ("stand pistol melee", 40, 20, -1))
        self.assertEqual((names[sword]["name"], names[sword]["frames"], names[sword]["key_frame"], names[sword]["weight"]), ("stand sword melee%0", 28, 15, 0.5))
        second = names[names[sword]["next"]]
        # gameplay.c's melee_sword_b: the permutation the level plays for GP_EVENT_ACTOR_MELEE target[2] 1
        self.assertEqual((second["name"], second["frames"], second["key_frame"], second["weight"], second["next"]), ("stand sword melee%1", 35, 13, 1.0, -1))
        if self.hunter:
            hunter = self.report["melee characters\\hunter\\hunter"]
            self.assertEqual(hunter["labels"], {"fr": hunter["chains"][0]["clip"]})
            self.assertEqual((hunter["chains"][0]["name"], hunter["chains"][0]["frames"], hunter["chains"][0]["key_frame"], hunter["chains"][0]["next"]),
                             ("stand unarmed melee", 61, 18, -1))

    def test_gameplay_c_times_the_swing_from_the_clips_it_draws(self):
        """melee_def_t.frames / key_tick are the antr numbers of the clip the level plays: the head of the chain, and for the sword its second permutation
        (melee_sword_b, drawn by gameplay.c melee_try_strike and sent in GP_EVENT_ACTOR_MELEE target[2]): the animation and the blow cannot drift"""
        defs = melee_defs()
        elite = self.report["melee characters\\elite\\elite"]
        by_clip = {c["clip"]: c for c in elite["chains"]}
        expect = {"melee_sword": elite["labels"]["fb"], "melee_sword_b": by_clip[elite["labels"]["fb"]]["next"], "melee_elite": elite["labels"]["pr"]}
        tables = [by_clip]
        if self.hunter:
            hunter = self.report["melee characters\\hunter\\hunter"]
            tables.append({c["clip"]: c for c in hunter["chains"]})
            expect["melee_hunter"] = hunter["labels"]["fr"]
        for name, clip in expect.items():
            self.assertIn(name, defs)
            row = next(t[clip] for t in tables if clip in t)
            self.assertEqual((defs[name]["frames"], defs[name]["key_tick"]), (row["frames"], row["key_frame"]), name)

    def test_the_chain_walk_the_level_does_ends_where_the_permutations_do(self):
        """actor_melee_clip steps `perm` links with anim_melee_next: gameplay.c draws perm 0 or 1, so a chain of at most two links is what the walk needs"""
        for key, blob in self.rows:
            f = ca.read_melee(blob)
            for head in {c for c in f["labels"].values() if c >= 0}:
                seen, c = [], head
                while c >= 0 and c not in seen:
                    seen.append(c)
                    c = f["chains"][c][0]
                self.assertLessEqual(len(seen), 2, f"{self.name} {key:#x}: a chain longer than gameplay.c draws")


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless((BUILD / "b30/anims.json").exists(), "b30 anims not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class B30Baked(MeleeBaked, unittest.TestCase):
    name, hunter = "b30", True


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless((BUILD / "a30/anims.json").exists(), "a30 anims not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class A30Baked(MeleeBaked, unittest.TestCase):
    name, hunter = "a30", False   # elites and jackals: the jackal's graph has no melee attack clip


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless((BUILD / "a50/anims.json").exists(), "a50 anims not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class A50Baked(MeleeBaked, unittest.TestCase):
    name, hunter = "a50", True


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless(INVADER, invader_defs.REASON)
class FloodBake(unittest.TestCase):
    """The Flood forms' DCMC, baked in memory from c20's tags (c20 is not rebuilt for this): the floodcombat elite's 'stand pistol melee%0' 51 frames key 16
    -> '%1' 37 frames key 16, the human's 50 / 15, the carrier's and the infection form's 40 / 0 are gameplay.c's melee_def_t numbers, so a map in MELEE_MAPS that
    gets a campaign module plays them with nothing else to bake."""
    @classmethod
    def setUpClass(cls):
        try:
            import anim_lib as al
            import halotags as ht
            from convert_collision import read_pak
            cls.map = ht.load_map("c20")
            cls.pak = read_pak(BUILD / "c20")
            cls.al = al
        except Exception as exc:   # no ISO configured, c20 not built
            raise unittest.SkipTest(f"c20 tags unavailable: {exc}")

    def bake(self, leaf):
        for t in self.map.tags:
            if t.cls == "antr" and t.path == leaf and t.index in self.pak:
                anims = self.al.load_antr(self.pak[t.index][1])[1]
                blob, rep = ca.bake_melee(t.node, anims, ca.clip_fields(self.pak[t.index][1]), ca.clip_keys(self.pak[t.index][1]), ca.usable_index(anims))
                return ca.read_melee(blob), rep
        self.skipTest(f"{leaf} not in c20")

    def test_the_flood_forms_chains_are_the_numbers_gameplay_c_uses(self):
        defs = melee_defs()
        _, rep = self.bake("characters\\floodcombat elite\\floodcombat elite")
        head = rep["labels"]["unarmed"]
        self.assertEqual(set(rep["labels"].values()), {head})   # every weapon class of the graph swings the same chain, the unarmed one too
        chain = {c["clip"]: c for c in rep["chains"]}
        second = chain[chain[head]["next"]]
        self.assertEqual((chain[head]["name"], chain[head]["weight"], second["name"], second["weight"], second["next"]),
                         ("stand pistol melee%0", 0.5, "stand pistol melee%1", 1.0, -1))
        for name, row in (("melee_flood_elite", chain[head]), ("melee_flood_elite_b", second)):
            self.assertEqual((defs[name]["frames"], defs[name]["key_tick"]), (row["frames"], row["key_frame"]), name)
        for leaf, name in (("floodcombat_human\\floodcombat_human", "melee_flood_human"), ("flood_infection\\flood_infection", "melee_infection"),
                           ("floodcarrier\\floodcarrier", "melee_carrier")):
            _, rep = self.bake("characters\\" + leaf)
            row = rep["chains"][0]
            self.assertEqual(len(rep["chains"]), 1, leaf)
            self.assertEqual((defs[name]["frames"], defs[name]["key_tick"], row["next"]), (row["frames"], row["key_frame"], -1), name)


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless(INVADER, invader_defs.REASON)
class LevelWiring(unittest.TestCase):
    """What the harness (tests/test_actor_death.py) cannot call: the text-level wiring in src/level.c"""
    @classmethod
    def setUpClass(cls):
        cls.source = (ROOT / "src/level.c").read_text(encoding="utf-8")

    def function(self, name):
        return re.search(r"^static [^\n]*\b" + name + r"\([^\n]*\) \{.*?^\}", self.source, re.M | re.S).group()

    def test_combat_event_queues_the_swing_and_the_graph_loads_and_frees_the_row(self):
        body = re.search(r"^static void combat_event\(.*?^\}", self.source, re.M | re.S).group()
        self.assertIn("kind==GP_EVENT_ACTOR_MELEE", body)
        self.assertIn("actor_melee[i].pending=1", body)
        self.assertIn("ANIM_MELEE_KEY | antr_tag", self.function("load_graph_read"))   # F141: load_graph times load_graph_read
        self.assertIn("free(graphs[i].melee_blob)", self.function("unload_models"))

    def test_the_swing_is_posed_from_gameplay_and_every_reset_clears_it(self):
        animate = self.function("actor_animate")
        self.assertIn("actor_swinging(a)", animate)
        self.assertIn("a->anim.base.t = mg->dive ? actor_dive_time(a, m) : actor_melee_time(a, m)", animate)   # fc9152ea: an AI dive / evade rides the same slot, posed from its own age
        self.assertIn("actor_melee_end(slot, a, locomotion)", animate)
        self.assertIn("memset(actor_melee, 0, sizeof(actor_melee))", self.function("actor_death_reset"))
        self.assertIn("actor_melee[slot]", self.function("actor_set_thresholds"))
        self.assertIn("actor_melee[slot].active", self.function("actor_death_start"))
        unit_state = self.function("actor_unit_state")
        self.assertLess(unit_state.index("ANIM_UNIT_MELEE_ATTACK"), unit_state.index("ANIM_UNIT_HARD_PING"))
        advance = self.function("actor_advance")
        self.assertIn("actor_melee[slot].active", advance)

    def test_the_level_plays_the_permutation_gameplay_draws_and_draws_none(self):
        """gameplay.c melee_try_strike draws the permutation and times the swing from it: the level must not draw another one (a clip that outlasts or
        undercuts gameplay's timer), it takes the event's target[2] (or, for a swing it first sees without the event, the actor's) and walks the DCMC chain"""
        for name in ("actor_melee_clip", "actor_melee_start", "actor_animate"):
            self.assertNotIn("gameplay_random01", self.function(name), name)
        body = re.search(r"^static void combat_event\(.*?^\}", self.source, re.M | re.S).group()
        self.assertIn("actor_melee[i].perm=(uint8_t)target[2]", body)
        clip = self.function("actor_melee_clip")
        self.assertIn("unsigned perm", clip)
        self.assertIn("anim_melee_next(", clip)
        self.assertIn("actor_melee_clip(a, m, perm)", self.function("actor_melee_start"))
        animate = self.function("actor_animate")
        self.assertIn("mg->pending ? mg->perm : gameplay_actor_melee_perm(a)", animate)   # the event's draw, else the restored actor's
        self.assertIn("actor_melee_start(slot, a, m, perm)", animate)
        self.assertIn("uint8_t pending, active, perm, dive, throwing, throw_total;", self.source)
        self.assertNotIn("permutation is NOT drawn", self.source)


if __name__ == "__main__":
    unittest.main()

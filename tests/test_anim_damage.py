"""M4 unit damage animations: the 'DCDA' bake (tools/assets/convert_anims.py bake_damage), its key in anims.pak, the real a10 biped
graphs (table, fallbacks, permutation chains, thresholds, frame info) and the C reader (tests/anim_test.c over src/anim.c)."""
import os
import json
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets_build/a10"
# F116 (2026-11-01): a10's shipped anims.pak is trimmed (clip indices renumbered, the Chief has no DCFA); these tests pin the READERS against the real WHOLE a10 graphs, so they read
# anims_whole.pak when it exists (`convert_anims.py --map a10 --no-a10-trim --out-name anims_whole.pak`). Source-index checks and the C real-asset harness require it;
# checks that resolve clips by name can also read the shipped pak.
A10_WHOLE_ANIMS = ASSETS / "anims_whole.pak"
A10_ANIMS = A10_WHOLE_ANIMS if A10_WHOLE_ANIMS.exists() else ASSETS / "anims.pak"
sys.path.insert(0, str(ROOT / "tools/assets"))
from tests import invader_defs   # the invader schema: a named skip before the first reader (a KeyError without the definitions)
INVADER = invader_defs.present()
sys.path.insert(0, str(ROOT / "tests"))
import xiso_config  # noqa: E402   (HALO_XISO: the environment, then config/config.local, else a skip naming the key)
if INVADER:
    import convert_anims as ca   # noqa: E402
else:
    ca = None

TYPES = ("s-ping", "h-ping", "s-kill", "h-kill")
DIRECTIONS = ("front", "left", "right", "back")
PARTS = ("gut", "chest", "head", "l-arm", "l-hand", "l-leg", "l-foot", "r-arm", "r-hand", "r-leg", "r-foot")
MARINE, ELITE, GRUNT, CYBORG = 239, 2438, 2664, 1393   # the a10 antr tags


class Clip:
    """what anim_lib.load_antr gives bake_damage: name, frames, next, info_type, info, data"""
    def __init__(self, name, frames=10, next_=-1, info_type=0, info=b"", usable=True):
        self.name, self.frames, self.next, self.info_type, self.info = name, frames, next_, info_type, info
        self.data = True if usable else None


def floats(*v):
    return struct.pack("<%df" % len(v), *v)


def variant(tag, soft=0.0, hard=0.0, death=0.4, st=0, ht=9, flags=0):
    return {"tag": tag, "soft_ping": soft, "hard_ping": hard, "hard_death": death, "soft_ticks": st, "hard_ticks": ht, "flags": flags}


@unittest.skipUnless(INVADER, invader_defs.REASON)
class BakeTests(unittest.TestCase):
    def bake(self, table, seat, clips, fields, variants):
        return ca.bake_damage(table, seat, clips, fields, ca.usable_index(clips), variants)

    def test_indices_go_through_usable_index_and_chains_keep_their_weights(self):
        clips = [Clip("a%0", 10, 1), Clip("a%1", 12), Clip("lost", usable=False), Clip("k", 3, info_type=1, info=floats(1, 2, 3, 4, 5, 6)),
                 Clip("idle", 8, info_type=1, info=floats(*range(16)))]
        fields = [(0.5, 0), (1.0, 0), (1.0, 2), (1.0, 3), (1.0, 4)]
        table = [3, 0, 2] + [-1] * 173
        blob, report = self.bake(table, (3, 2), clips, fields, [variant(7)])
        d = ca.read_damage(blob)
        self.assertEqual(len(d["table"]), 176)
        self.assertEqual(d["table"][:4], [2, 0, -1, -1])                       # k -> baked 2, a%0 -> 0, the dropped clip -> none
        self.assertEqual((d["airborne_dead"], d["landing_dead"]), (2, -1))
        self.assertEqual(len(d["clips"]), 4)                                    # DCN2 order: the dropped clip is gone
        self.assertEqual([(c["next"], c["main"]) for c in d["clips"]], [(1, 0), (-1, 0), (-1, 2), (-1, 3)])
        self.assertEqual([c["weight"] for c in d["clips"]], [0.5, 1.0, 1.0, 1.0])
        self.assertEqual([c["flags"] for c in d["clips"]], [1, 1, 1, 0])        # idle is not a damage clip
        self.assertEqual(d["clips"][2]["info"], [(1.0, 2.0), (3.0, 4.0), (5.0, 6.0)])
        self.assertEqual((d["clips"][3]["info_type"], d["clips"][3]["info"]), (0, []))   # frame info only for the damage clips
        self.assertEqual(report["dropped"], ["lost"])
        self.assertEqual((report["table_populated"], report["table_none"], report["damage_clips"]), (2, 174, 3))

    def test_main_animation_survives_a_dropped_head(self):
        clips = [Clip("head", usable=False), Clip("tail", 5)]
        d = ca.read_damage(self.bake([0] + [-1] * 175, (-1, -1), clips, [(0.5, 0), (1.0, 0)], [variant(1)])[0])
        self.assertEqual((d["table"][0], d["clips"][0]["main"]), (-1, -1))   # a lost head is -1, never an index into the wrong clip

    def test_dive_clips_get_their_frame_info_baked(self):
        """F-PARITY-EVADE step 2: the dive and evade heads (and their chains) of an actor graph join the `used` set, so their root motion is in the DCDA row."""
        clips = [Clip("stand rifle dive-left%0", 6, 1, info_type=2, info=floats(*range(18))), Clip("stand rifle dive-left%1", 4, info_type=1, info=floats(*range(8))),
                 Clip("stand rifle evade-right", 5, info_type=3, info=floats(*range(20))), Clip("stand rifle idle", 8, info_type=1, info=floats(*range(16)))]
        fields = [(0.5, 0), (1.0, 0), (1.0, 2), (1.0, 3)]
        none = self.bake([-1] * 176, (-1, -1), clips, fields, [variant(7)])
        d0 = ca.read_damage(none[0])
        self.assertEqual([c["info_type"] for c in d0["clips"]], [0, 0, 0, 0])
        blob, report = ca.bake_damage([-1] * 176, (-1, -1), clips, fields, ca.usable_index(clips), [variant(7)], dive=[0, 2, -1])
        d = ca.read_damage(blob)
        self.assertEqual([c["flags"] for c in d["clips"]], [1, 1, 1, 0])                  # the idle is no dive clip
        self.assertEqual([c["info_type"] for c in d["clips"]], [2, 1, 3, 0])             # dive-left%0, its chain, evade-right: root motion baked; idle none
        self.assertEqual(d["clips"][1]["info"], [(0.0, 1.0), (2.0, 3.0), (4.0, 5.0), (6.0, 7.0)])
        self.assertEqual(len(blob) - len(none[0]), (18 + 8 + 20) * 4)                     # exactly the frame info of the three dive clips

    def test_dive_heads_are_the_stand_seat_slots_of_the_carried_classes(self):
        def seat(label, classes):
            return {"label": label, "weapons": [{"weapon types": [{"label": lbl} for lbl in labels], "animations": [{"animation": a} for a in slots]} for labels, slots in classes]}
        slots_a = [None] * 32
        slots_b = [None] * 32
        for k, v in zip(ca.DIVE_SLOTS, (40, 41, 42, 43, 44, 45)):
            slots_a[k] = v
        for k, v in zip(ca.DIVE_SLOTS, (50, 51, 52, 53, 54, 55)):
            slots_b[k] = v
        slots_b[4] = -1                                                                   # a class with no front dive
        antr = {"units": [seat("stand", [(["Rifle"], slots_a), ([""], slots_b), (["sword"], [60] * 32)]), seat("crouch", [(["rifle"], slots_a)])]}
        self.assertEqual(ca.dive_heads(antr, {"rifle"}), [40, 41, 42, 43, 44, 45, 51, 52, 53, 54, 55])   # rifle + the unarmed class; the sword class, the crouch seat and the -1 slot are out
        self.assertEqual(ca.dive_heads(antr, set()), [51, 52, 53, 54, 55])
        self.assertEqual(ca.DIVE_SLOTS, (4, 5, 6, 7, 30, 31))                             # units.h diving front, back, left, right; evade left, right

    def test_frame_info_that_does_not_fit_its_clip_is_reported_not_guessed(self):
        clips = [Clip("a", 4, info_type=2, info=floats(1, 2, 3)), Clip("b", 2, info_type=3, info=floats(*range(8))), Clip("c", 2, info_type=7, info=b"xx")]
        blob, report = self.bake([0, 1, 2] + [-1] * 173, (-1, -1), clips, [(1.0, 0), (1.0, 1), (1.0, 2)], [variant(1)])
        d = ca.read_damage(blob)
        self.assertEqual([c["info_type"] for c in d["clips"]], [0, 3, 0])
        self.assertEqual(d["clips"][1]["info"], [(0.0, 1.0, 2.0, 3.0), (4.0, 5.0, 6.0, 7.0)])
        self.assertEqual(report["bad_frame_info"], ["a", "c"])

    def test_variants_are_sorted_by_tag_and_the_identical_flag_is_honest(self):
        clips = [Clip("a")]
        same = ca.read_damage(self.bake([0] + [-1] * 175, (-1, -1), clips, [(1.0, 0)], [variant(9), variant(3)])[0])
        self.assertEqual(([v["tag"] for v in same["variants"]], same["flags"] & 1), ([3, 9], 1))
        diff = ca.read_damage(self.bake([0] + [-1] * 175, (-1, -1), clips, [(1.0, 0)], [variant(3, hard=0.5), variant(9, hard=0.0)])[0])
        self.assertEqual(diff["flags"] & 1, 0)   # jackal / jackal major style: row 0 is the default, the others are looked up by tag
        self.assertEqual([v["hard_ping"] for v in diff["variants"]], [0.5, 0.0])
        _, report = self.bake([0] + [-1] * 175, (-1, -1), clips, [(1.0, 0)], [variant(3, ht=6), variant(9, ht=9)])
        self.assertFalse(report["variants_identical"])

    def test_variant_flags_read_the_tag_bits_by_name(self):
        flags = lambda unit, biped: ca.damage_variant(5, {"unit flags": unit, "biped flags": biped, "soft ping threshold": 0.1,  # noqa: E731
                                                          "hard ping threshold": 0.2, "hard death threshold": 0.3,
                                                          "soft ping interrupt ticks": 4, "hard ping interrupt ticks": 9})["flags"]
        resists, reface = ca._flag("UnitFlags", "resists pings"), ca._flag("UnitFlags", "don't reface during pings")
        airborne = ca._flag("BipedFlags", "has no dying airborne")
        self.assertEqual((resists, reface, airborne), (0x80, 0x200, 0x400))   # units/unit_definitions.h bits 7 and 9, bipeds.h bit 10
        self.assertEqual([flags(0, 0), flags(resists, 0), flags(reface, 0), flags(0, airborne), flags(0xFFFFFFFF, 0xFFFFFFFF)], [0, 1, 2, 4, 7])

    def test_layout_is_what_the_c_reader_parses(self):
        blob, _ = self.bake([0] + [-1] * 175, (0, -1), [Clip("a", 4, info_type=1, info=floats(*range(8)))], [(1.0, 0)], [variant(1), variant(2)])
        head = ca.DAMAGE_HEAD.unpack_from(blob, 0)
        self.assertEqual((ca.DAMAGE_HEAD.size, ca.DAMAGE_CLIP.size, ca.DAMAGE_VARIANT.size), (32, 16, 24))
        magic, table, clips, air, land, variants, flags, table_off, clips_off, variants_off, info_off = head
        self.assertEqual((magic, table, clips, variants), (b"DCDA", 176, 1, 2))
        self.assertEqual((table_off, clips_off, variants_off, info_off), (32, 32 + 352, 32 + 352 + 16, 32 + 352 + 16 + 48))
        self.assertEqual(len(blob), info_off + 32)
        self.assertTrue(all(x % 4 == 0 for x in (table_off, clips_off, variants_off, info_off, len(blob))))


@unittest.skipUnless(INVADER, invader_defs.REASON)
class KeySpaceTests(unittest.TestCase):
    def test_damage_key_matches_the_c_header(self):
        header = (ROOT / "src/anim.h").read_text(encoding="utf-8")
        self.assertEqual(int(re.search(r"#define ANIM_DAMAGE_KEY (0x[0-9A-Fa-f]+)u", header).group(1), 16), ca.DAMAGE_KEY)
        self.assertEqual(int(re.search(r"#define ANIM_DAMAGE_TABLE (\d+)", header).group(1)), ca.DAMAGE_TABLE)

    def test_damage_key_collides_with_no_other_prefix_and_survives_custom_models(self):
        """custom_models.apply drops anims.pak rows k in [first custom tag, 0x20000000) (the rig records); every other prefix stays.
        Like test_held_weapons.test_custom_models_keeps_the_stance_key, for the new prefix."""
        prefixes = {"graph": ca.GRAPH_KEY, "arms": ca.ARMS_KEY, "stance": ca.STANCE_KEY, "device": ca.DEVICE_KEY, "damage": ca.DAMAGE_KEY,
                    "fire": ca.FIRE_KEY, "mouth": ca.MOUTH_KEY}
        self.assertEqual(ca.DAMAGE_KEY, 0xA0000000)
        self.assertEqual(len({v & 0xE0000000 for v in prefixes.values()}), len(prefixes))   # distinct top three bits
        self.assertTrue(all(v >= 0x20000000 for v in prefixes.values()))
        source = (ROOT / "tools/assets/custom_models.py").read_text(encoding="utf-8")
        self.assertIn("not (k < 0x20000000 and k >= first)", source)   # the filter this test mirrors
        first = 3357
        for tag in (0, first, 3500, 65535):
            self.assertFalse(ca.DAMAGE_KEY | tag < 0x20000000 and ca.DAMAGE_KEY | tag >= first)
        # tests/test_fp_rigs.py picks the hands maps with "top bits 01, bit 29 clear": a damage key is neither
        for tag in (0, 239, 2438, 65535):
            k = ca.DAMAGE_KEY | tag
            self.assertFalse(k & 0xC0000000 == ca.ARMS_KEY and not k & 0x20000000 and k >> 30 == 1)
            self.assertNotIn(k, {p | tag for n, p in prefixes.items() if n != "damage"})
        # a tag index never reaches the prefix bits
        self.assertLess(65535, 0x10000000)


def read_pak(path):
    data = path.read_bytes()
    count = struct.unpack_from("<I", data, 4)[0]
    return {struct.unpack_from("<III", data, 8 + 12 * i)[0]: data[struct.unpack_from("<III", data, 8 + 12 * i)[1]:
                                                                 struct.unpack_from("<III", data, 8 + 12 * i)[1] + struct.unpack_from("<III", data, 8 + 12 * i)[2]]
            for i in range(count)}


def clip_names(graph):
    nodes, count = struct.unpack_from("<HH", graph, 4)
    table = 64 + ((nodes * 2 + 3) & ~3)
    return [graph[table + 48 * i: table + 48 * i + 32].split(b"\0")[0].decode() for i in range(count)]


@unittest.skipUnless((A10_ANIMS).exists(), "anims.pak not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealGraphTests(unittest.TestCase):
    """the a10 biped graphs, as baked (python tools/assets/build_map.py --map a10 --only anims)"""

    @classmethod
    def setUpClass(cls):
        cls.pak = read_pak(A10_ANIMS)
        if ca.DAMAGE_KEY | MARINE not in cls.pak:
            raise unittest.SkipTest("anims.pak was baked before DCDA existed: rebuild with build_map.py --map a10 --only anims")

    def graph(self, antr):
        d = ca.read_damage(self.pak[ca.DAMAGE_KEY | antr])
        names = clip_names(self.pak[ca.GRAPH_KEY | antr])
        self.assertEqual(len(names), len(d["clips"]))   # the blob was baked against this graph
        return d, names

    def target(self, antr, type_, direction, part):
        d, names = self.graph(antr)
        head = d["table"][(type_ * 4 + direction) * 11 + part]
        return names[head] if head >= 0 else None

    def test_every_biped_graph_has_the_176_entry_table(self):
        for antr in (MARINE, ELITE, GRUNT, CYBORG):
            d, names = self.graph(antr)
            self.assertEqual(len(d["table"]), 176)
            self.assertTrue(all(-1 <= x < len(names) for x in d["table"]))
            self.assertTrue(all(-1 <= c["next"] < len(names) and -1 <= c["main"] < len(names) for c in d["clips"]))

    def test_index_44_and_132(self):
        for antr in (MARINE, ELITE):
            self.assertEqual((self.target(antr, 1, 0, 0), self.target(antr, 3, 0, 0)), ("h-ping front gut", "h-kill front gut"))
        self.assertEqual((self.target(GRUNT, 1, 0, 0), self.target(GRUNT, 3, 0, 0)), ("h-ping front gut", "h-kill front gut%0"))
        d, names = self.graph(MARINE)
        self.assertEqual((names[d["table"][44]], names[d["table"][132]]), ("h-ping front gut", "h-kill front gut"))

    def test_documented_fallbacks(self):
        self.assertEqual(self.target(MARINE, 1, 3, 2), "h-ping back chest")                       # marine h-ping back head
        self.assertEqual(self.target(MARINE, 0, 3, 0), "s-ping front gut%0")                     # every marine soft ping is front gut
        self.assertEqual(self.target(ELITE, 3, 1, 0), "s-kill left gut")                         # elite h-kill left / right = the s-kill clips
        self.assertEqual(self.target(ELITE, 3, 2, 2), "s-kill right gut")
        self.assertEqual(self.target(GRUNT, 3, 1, 0), "s-kill left gut%0")                        # grunt h-kill left = s-kill left
        self.assertEqual(self.target(GRUNT, 3, 2, 0), "s-kill front gut%0")                       # grunt h-kill right = s-kill FRONT
        self.assertEqual(self.target(GRUNT, 2, 3, 0), "s-kill front gut%0")                       # grunt s-kill back = s-kill front
        self.assertIsNone(self.target(GRUNT, 0, 0, 0))                                            # the grunt has no soft ping at all
        self.assertIsNone(self.target(CYBORG, 1, 0, 0))                                           # the cyborg has no hard ping
        self.assertEqual(self.target(CYBORG, 2, 0, 0), "s-kill front gut")

    def test_the_fallback_families_are_exactly_these(self):
        """Every entry is its own clip, another part of the same type and direction, or one of the documented cross-direction
        fallbacks (type, direction -> clip name), or none.  Pinned so a re-bake that shifts the table is noticed."""
        cross = {
            MARINE: {("s-ping", "left"): "s-ping front gut%0", ("s-ping", "right"): "s-ping front gut%0", ("s-ping", "back"): "s-ping front gut%0"},
            ELITE: {("h-kill", "left"): "s-kill left gut", ("h-kill", "right"): "s-kill right gut"},
            GRUNT: {("h-kill", "left"): "s-kill left gut%0", ("h-kill", "right"): "s-kill front gut%0", ("s-kill", "back"): "s-kill front gut%0",
                    ("s-ping", "front"): None, ("s-ping", "left"): None, ("s-ping", "right"): None, ("s-ping", "back"): None},
            CYBORG: {("s-ping", "left"): "s-ping front gut%0", ("s-ping", "right"): "s-ping front gut%0", ("s-ping", "back"): "s-ping front gut%0",
                     ("h-ping", "front"): None, ("h-ping", "left"): None, ("h-ping", "right"): None, ("h-ping", "back"): None},
        }
        for antr, allowed in cross.items():
            d, names = self.graph(antr)
            for i, head in enumerate(d["table"]):
                type_, rest = divmod(i, 44)
                direction, part = divmod(rest, 11)
                got = names[head] if head >= 0 else None
                key = (TYPES[type_], DIRECTIONS[direction])
                if key in allowed:
                    self.assertEqual(got, allowed[key], f"antr {antr} entry {i} {key}")
                else:
                    self.assertIsNotNone(got, f"antr {antr} entry {i}")
                    self.assertTrue(got.startswith(f"{key[0]} {key[1]} "), f"antr {antr} entry {i} {key}: {got}")

    @unittest.skipUnless(A10_WHOLE_ANIMS.is_file(), "needs a10 anims_whole.pak for source clip indices")
    def test_permutation_chains(self):
        for antr, first, second, at, weights in ((MARINE, "s-ping front gut%0", "s-ping front gut%1", (107, 108), (0.5, 1.0)),
                                                  (ELITE, "s-ping back gut%0", "s-ping back gut%1", (71, 72), (0.5, 1.0)),
                                                  (GRUNT, "s-kill front gut%0", "s-kill front gut%1", (49, 50), (0.5, 1.0))):
            d, names = self.graph(antr)
            a, b = names.index(first), names.index(second)
            self.assertEqual((a, b), at)
            self.assertEqual((d["clips"][a]["next"], d["clips"][b]["next"]), (b, -1))
            self.assertEqual((d["clips"][a]["weight"], d["clips"][b]["weight"]), weights)
            self.assertEqual((d["clips"][a]["main"], d["clips"][b]["main"]), (a, a))
        d, names = self.graph(CYBORG)
        a = names.index("s-ping front gut%0")
        self.assertEqual([round(d["clips"][a + k]["weight"], 4) for k in range(3)], [0.3333, 0.6667, 1.0])
        self.assertEqual([d["clips"][a + k]["next"] for k in range(3)], [a + 1, a + 2, -1])

    def test_single_clips_take_every_roll(self):
        d, names = self.graph(MARINE)
        for head in set(x for x in d["table"] if x >= 0):
            if d["clips"][head]["next"] < 0:
                self.assertEqual(d["clips"][head]["weight"], 1.0, names[head])   # r in [0, 1) is always <= 1

    def test_seat_death_clips(self):
        for antr, air, land in ((MARINE, "stand airborne-dead", "stand landing-dead%2"), (ELITE, "stand airborne-dead", "stand landing-dead"),
                                (GRUNT, "stand airborne-dead", "stand landing-dead"), (CYBORG, "stand airborne-dead", "stand landing-dead")):
            d, names = self.graph(antr)
            self.assertEqual((names[d["airborne_dead"]], names[d["landing_dead"]]), (air, land))
            self.assertTrue(d["clips"][d["airborne_dead"]]["flags"] & 1 and d["clips"][d["landing_dead"]]["flags"] & 1)

    def test_thresholds(self):
        expected = {MARINE: [(207, 0.0, 0.0, 0.4, 0, 9), (419, 0.0, 0.0, 0.4, 0, 9), (1384, 0.0, 0.0, 0.4, 0, 9)],
                    ELITE: [(2414, 0.0, 0.3, 0.3, 0, 15)], GRUNT: [(2650, 0.0, 0.25, 0.4, 0, 6)],
                    CYBORG: [(1385, 0.0, 0.0, 0.0, 9, 0), (3103, 0.0, 0.0, 0.0, 9, 0)]}
        for antr, rows in expected.items():
            d, _ = self.graph(antr)
            got = [(v["tag"], round(v["soft_ping"], 4), round(v["hard_ping"], 4), round(v["hard_death"], 4), v["soft_ticks"], v["hard_ticks"])
                   for v in d["variants"]]   # float32 on disk: 0.3 is 0.30000001
            self.assertEqual(got, rows)
            self.assertTrue(all(v["flags"] == 0 for v in d["variants"]))
            self.assertEqual(d["flags"] & 1, 1, f"antr {antr}: bipeds sharing a graph agree in a10")

    def test_cyborg_graph_is_baked_even_though_its_model_maps_to_the_cinematic_graph(self):
        self.assertIn(ca.GRAPH_KEY | CYBORG, self.pak)
        self.assertIn(ca.STANCE_KEY | CYBORG, self.pak)
        self.assertIn(ca.GRAPH_KEY | 1911, self.pak)   # the model 1386 -> antr 1911 map is untouched
        rig = self.pak[1386]
        self.assertEqual(rig[:4], b"DCAR")
        self.assertEqual(struct.unpack_from("<I", rig, 4)[0], 1911)

    def test_every_row_keeps_its_own_magic_and_the_old_ones_are_still_there(self):
        for antr in (MARINE, ELITE, GRUNT, CYBORG):
            self.assertIn(ca.GRAPH_KEY | antr, self.pak)
            self.assertEqual(self.pak[ca.DAMAGE_KEY | antr][:4], b"DCDA")
        for key, blob in self.pak.items():   # no old layout changed: every blob still starts with its own magic
            if key & 0xF0000000 == ca.AIM_KEY:   # DCAI = 0111: bit 28 set, so the 0xE0000000 mask below reads it as MOUTH_KEY (011); classify it first
                self.assertEqual(blob[:4], b"DCAI")
            elif key & 0xE0000000 == ca.DAMAGE_KEY:
                self.assertEqual(blob[:4], b"DCDA")
            elif key & 0xE0000000 == ca.GRAPH_KEY:
                self.assertEqual(blob[:4], b"DCN2")
            elif key & 0xE0000000 == ca.STANCE_KEY:
                self.assertEqual(blob[:4], b"DCWC")
            elif key & 0xE0000000 == ca.DEVICE_KEY:
                self.assertEqual(blob[:4], b"DCDV")
            elif key & 0xE0000000 == ca.FIRE_KEY:
                self.assertEqual(blob[:4], b"DCFA")
            elif key & 0xE0000000 == ca.MOUTH_KEY:
                self.assertEqual(blob[:4], b"DCMA")
            else:
                self.assertEqual(blob[:4], b"DCAR")

    def test_no_wounded_marine_or_cinematic_graph_got_a_damage_blob(self):
        antrs = {k & 0x1FFFFFFF for k in self.pak if k & 0xE0000000 == ca.DAMAGE_KEY}
        self.assertEqual(antrs, {MARINE, 413, ELITE, GRUNT, CYBORG})   # marine, captain, elite, grunt, cyborg; cortana has no table
        self.assertNotIn(ca.GRAPH_KEY | 2090, self.pak)


@unittest.skipUnless((A10_ANIMS).exists() and (ASSETS / "tags.pak").exists(), "a10 not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealTagTests(unittest.TestCase):
    """the questions the bake format hangs on, answered from the retail antr / bipd tags themselves"""

    @classmethod
    def setUpClass(cls):
        try:
            import anim_lib as al
            import halotags as ht
            from convert_collision import read_pak as read_tags
            cls.al, cls.map = al, xiso_config.load_map("a10")
            cls.tags = read_tags(ASSETS)
        except Exception as exc:   # no game image configured
            raise unittest.SkipTest(f"map unavailable: {exc}")
        cls.by_index = {t.index: t for t in cls.map.tags}
        cls.pak = read_pak(A10_ANIMS)
        if ca.DAMAGE_KEY | MARINE not in cls.pak:
            raise unittest.SkipTest("anims.pak was baked before DCDA existed")

    def damage_clips(self, antr):
        node = self.by_index[antr].node
        _, anims = self.al.load_antr(self.tags[antr][1])
        table = [x["animation"] for x in node["unit damage"]]
        seat = ca.stand_seat(node)
        used = set()
        for head in [x for x in table + list(seat) if x >= 0]:
            while head >= 0 and head not in used:
                used.add(head)
                head = anims[head].next
        return anims, sorted(used), table

    def test_no_damage_clip_is_compressed_25hz_looping_or_unusable(self):
        """compressed clips are skipped by bake_values; none of these is.  _animation_25Hz_bit is not read anywhere in OpenCE."""
        for antr in (MARINE, 413, ELITE, GRUNT, CYBORG):
            anims, used, _ = self.damage_clips(antr)
            self.assertTrue(used)
            for i in used:
                a = anims[i]
                self.assertIsNotNone(a.data, f"antr {antr} {a.name}: dropped")
                self.assertEqual(a.flags & 7, 0, f"antr {antr} {a.name}: compressed / world relative / 25 Hz")
                self.assertEqual(a.loop, 0, f"antr {antr} {a.name}: loops")
                self.assertIn(a.info_type, (0, 1, 2), f"antr {antr} {a.name}")
            report = json.loads((ASSETS / "anims.json").read_text(encoding="utf-8"))
            row = next(v for k, v in report.items() if k.startswith("damage ") and v["antr_tag"] == antr)
            self.assertEqual((row["dropped"], row["bad_frame_info"]), ([], []))

    @unittest.skipUnless(A10_WHOLE_ANIMS.is_file(), "needs a10 anims_whole.pak for source clip indices")
    def test_frame_info_is_the_authored_floats(self):
        anims, used, _ = self.damage_clips(MARINE)
        d = ca.read_damage(self.pak[ca.DAMAGE_KEY | MARINE])
        index = ca.usable_index(anims)
        checked = 0
        for old in used:
            a = anims[old]
            if not a.info_type:
                continue
            floats_per = ca.INFO_FLOATS[a.info_type]
            expect = [tuple(struct.unpack_from("<%df" % floats_per, a.info, 4 * floats_per * f)) for f in range(a.frames)]
            self.assertEqual(d["clips"][index[old]]["info"], expect, a.name)
            checked += 1
        self.assertGreater(checked, 20)
        # and the units: dx of a marine h-kill from behind sums to 1.70 world units (biped_update_moving applies one frame per tick)
        k = next(i for i, a in enumerate(anims) if a.name == "h-kill back gut")
        total = sum(f[0] for f in d["clips"][index[k]]["info"])
        self.assertAlmostEqual(total, 1.70398, places=4)

    def test_chain_fields_are_the_cache_runtime_fields(self):
        blob = self.tags[MARINE][1]
        fields = ca.clip_fields(blob)
        _, anims = self.al.load_antr(blob)
        by_name = {a.name: i for i, a in enumerate(anims)}
        a, b = by_name["s-ping front gut%0"], by_name["s-ping front gut%1"]
        self.assertEqual((fields[a], fields[b]), ((0.5, a), (1.0, a)))
        self.assertEqual(fields[by_name["h-kill back gut"]], (1.0, by_name["h-kill back gut"]))

    def test_bipeds_sharing_a_graph_in_a10(self):
        """marine (239) is crewman + marine_armored + unarmed: identical ping / death thresholds, so one table serves them all"""
        by_graph = {}
        for t in self.map.tags:
            if t.cls == "bipd" and t.node["animation graph"]:
                by_graph.setdefault(t.node["animation graph"].tag.index, []).append(ca.damage_variant(t.index, t.node))
        for antr in (MARINE, ELITE, GRUNT, CYBORG):
            rows = by_graph[antr]
            self.assertEqual(len({tuple((k, v) for k, v in r.items() if k != "tag") for r in rows}), 1, antr)
        self.assertEqual([r["tag"] for r in by_graph[MARINE]], [207, 419, 1384])


@unittest.skipUnless(INVADER, invader_defs.REASON)
class HostTests(unittest.TestCase):
    def test_anim_c(self):
        """tests/anim_test.c over src/anim.c: synthetic DCDA / hold / direction checks, plus whole a10 graphs when built"""
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "anim_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/anim_test.c"), str(ROOT / "src/anim.c"),
                            str(ROOT / "src/fp_weapon.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)],
                           check=True, cwd=ROOT)
            out = subprocess.run([str(exe), "assets_build/a10/models.pak", str(A10_WHOLE_ANIMS)], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertNotIn("FAIL", out.stdout)
        self.assertIn("ok", out.stdout.splitlines()[-1])
        built = A10_WHOLE_ANIMS.exists() and ca.DAMAGE_KEY | MARINE in read_pak(A10_WHOLE_ANIMS)
        if built:
            self.assertIn("real assets: damage checked", out.stdout)
        else:
            if os.environ.get("HALO_TESTS_REQUIRE_ASSETS"):
                self.fail("anims_whole.pak not built: synthetic checks only")
            print("LOUD SKIP test_anim_damage: synthetic checks only, anims_whole.pak not built", file=sys.stderr)
            self.assertIn("synthetic checks only", out.stdout)


if __name__ == "__main__":
    unittest.main()

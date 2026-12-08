"""M4 AI weapon overlays: the 'DCFA' bake (tools/assets/convert_anims.py bake_fire: fire-1 / fire-2 / charged / chamber clips per weapon label of the
`stand` seat), its key in anims.pak, the real biped graphs (a10, and the jackal and hunter of the other maps), the OpenCE timing rules of
src/anim.c (restart priority, clear at the last frame, the loop in turn right / move front, the refused states, the soft ping overlay) and the
C reader (tests/anim_test.c over src/anim.c)."""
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
BUILD = ROOT / "assets_build"
ASSETS = BUILD / "a10"
# F116: the shipped anims.pak has renumbered clips and no Chief DCFA. Original-index
# reader checks require this explicit whole-graph fixture, not the trimmed pack.
# Build with convert_anims.py --map a10 --no-a10-trim --out-name anims_whole.pak.
A10_ANIMS = ASSETS / "anims_whole.pak"
WHOLE_ANIMS_REQUIRED = "anims_whole.pak not built; original clip-index checks need the untrimmed fixture"
sys.path.insert(0, str(ROOT / "tools/assets"))
from tests import invader_defs   # the invader schema: a named skip before the first reader (a KeyError without the definitions)
INVADER = invader_defs.present()
sys.path.insert(0, str(ROOT / "tests"))   # opence_path and xiso_config, whatever the working directory
import xiso_config  # noqa: E402   (HALO_XISO: the environment, then config/config.local, else a skip naming the key)
if INVADER:
    import convert_anims as ca   # noqa: E402
else:
    ca = None
from opence_path import UNAVAILABLE, opence_file  # noqa: E402

MARINE, ELITE, GRUNT, CYBORG = 239, 2438, 2664, 1393   # the a10 antr tags
SLOT_NAMES = ("fire-1", "fire-2", "charged-1", "charged-2", "chamber-1", "chamber-2")   # weapon_type_animation_list slots 4 5 6 7 2 3, in overlay_action order


class Clip:
    """what anim_lib.load_antr gives bake_fire: name, frames, next, type (1 overlay), data"""
    def __init__(self, name, frames=6, next_=-1, type_=1, usable=True):
        self.name, self.frames, self.next, self.type = name, frames, next_, type_
        self.data = True if usable else None


class Node(dict):
    """halotags-like node: node["units"] etc."""


def graph(*seats):
    """seats: (label, [class, ...]); class: [(weapon type label, [slot animation, ...]), ...]"""
    return Node(units=[Node(label=label, weapons=[Node(**{"weapon types": [Node(label=wl, animations=[Node(animation=a) for a in slots])
                                                                         for wl, slots in cls]}) for cls in classes])
                       for label, classes in seats])


@unittest.skipUnless(INVADER, invader_defs.REASON)
class BakeTests(unittest.TestCase):
    def bake(self, node, clips, fields=None):
        fields = fields or [(1.0, i) for i in range(len(clips))]
        return ca.bake_fire(node, clips, fields, ca.usable_index(clips))

    def test_the_six_slots_are_the_six_overlay_actions(self):
        """units.c:3593-3600: overlay_action 1..6 -> _unit_weapon_class_animation_diving_front .. turning_right = 4 5 6 7 2 3"""
        self.assertEqual(ca.OVERLAY_SLOTS, (4, 5, 6, 7, 2, 3))
        clips = [Clip(f"c{i}") for i in range(10)]
        node = graph(("stand", [[("ar", list(range(10)))]]))   # slot k holds clip k
        blob, report = self.bake(node, clips)
        f = ca.read_fire(blob)
        self.assertEqual(f["labels"]["ar"], [4, 5, 6, 7, 2, 3])
        self.assertEqual(report["labels"]["ar"], [4, 5, 6, 7, 2, 3])

    def test_indices_go_through_usable_index(self):
        clips = [Clip("gone", usable=False), Clip("a"), Clip("b"), Clip("lost", usable=False), Clip("c")]
        node = graph(("stand", [[("pr", [-1, -1, 3, -1, 1, 2, 4])]]))   # chamber-1 lost, fire-1 = a, fire-2 = b, charged-1 = c
        blob, report = self.bake(node, clips)
        self.assertEqual(ca.read_fire(blob)["labels"]["pr"], [0, 1, 2, -1, -1, -1])   # DCN2 order skips the two clips without data
        self.assertEqual(report["dropped"], ["lost"])
        self.assertEqual(report["with_clips"], 1)

    def test_short_slot_lists_and_none_entries(self):
        clips = [Clip("a")]
        node = graph(("stand", [[("pr", [-1, -1, -1, -1, 0]), ("sr", []), ("ne", [None, 0])]]))
        rows = ca.read_fire(self.bake(node, clips)[0])["labels"]
        self.assertEqual(rows["pr"], [0, -1, -1, -1, -1, -1])   # a block shorter than the slot is none (units.c:3601 anim_slot < count)
        self.assertEqual(rows["sr"], [-1] * 6)
        self.assertEqual(rows["ne"], [-1] * 6)

    def test_only_the_stand_seat_and_labels_are_lower_cased(self):
        clips = [Clip("stand clip"), Clip("crouch clip")]
        node = graph(("crouch", [[("ar", [-1, -1, -1, -1, 1])]]), ("STAND", [[("AR", [-1, -1, -1, -1, 0]), ("", [])]]))
        rows = ca.read_fire(self.bake(node, clips)[0])["labels"]
        self.assertEqual(sorted(rows), ["", "ar"])               # units.c:8192 _stricmp on the seat label, the exporter stores lower case
        self.assertEqual(rows["ar"][0], 0)                       # not the crouch seat's clip
        self.assertEqual(rows[""], [-1] * 6)

    def test_a_later_class_replaces_an_earlier_one_and_a_class_keeps_its_first_type(self):
        """unit_set_or_test_seat_and_weapon_label: `break` leaves the weapon type loop of one class, the class loop goes on"""
        clips = [Clip(c) for c in "abcd"]
        node = graph(("stand", [[("ar", [-1, -1, -1, -1, 0]), ("ar", [-1, -1, -1, -1, 1])], [("ar", [-1, -1, -1, -1, 2]), ("pr", [-1, -1, -1, -1, 3])]]))
        rows = ca.read_fire(self.bake(node, clips)[0])["labels"]
        self.assertEqual(rows["ar"][0], 2)   # class 1 beats class 0; within class 0 it would have been the first type (0)
        self.assertEqual(rows["pr"][0], 3)
        only_first = graph(("stand", [[("ar", [-1, -1, -1, -1, 0]), ("ar", [-1, -1, -1, -1, 1])]]))
        self.assertEqual(ca.read_fire(self.bake(only_first, clips)[0])["labels"]["ar"][0], 0)

    def test_chains_keep_their_weights_and_the_walk_is_the_damage_walk(self):
        clips = [Clip("f%0", 4, 1), Clip("f%1", 4, 2), Clip("f%2", 4, -1), Clip("x", 4)]
        fields = [(1 / 3, 0), (2 / 3, 0), (1.0, 0), (1.0, 3)]
        node = graph(("stand", [[("ar", [-1, -1, -1, -1, 0, 3]), ("pr", [-1, -1, -1, -1, 1])]]))
        blob, report = self.bake(node, clips, fields)
        f = ca.read_fire(blob)
        self.assertEqual(sorted(f["chains"]), [0, 1, 2, 3])       # every clip reachable from a head, once (pr starts inside the chain)
        self.assertEqual((f["chains"][0][0], f["chains"][1][0], f["chains"][2][0], f["chains"][3][0]), (1, 2, -1, -1))
        self.assertAlmostEqual(f["chains"][1][1], 2 / 3, places=6)
        self.assertEqual(report["chains"], 4)

        def pick(head, r):   # OpenCE animation_choose_random_permutation_internal
            a = head
            while a >= 0:
                nxt, weight = f["chains"][a]
                if r <= weight:
                    return a
                a = nxt
            return -1
        self.assertEqual([pick(0, r) for r in (0.0, 1 / 3, 0.34, 0.66, 0.67, 1.0)], [0, 0, 1, 1, 2, 2])

    def test_a_chain_is_cut_where_its_next_is_not_baked_and_a_loop_ends(self):
        clips = [Clip("a", next_=1), Clip("gone", next_=2, usable=False), Clip("c"), Clip("l1", next_=4), Clip("l2", next_=3)]
        node = graph(("stand", [[("ar", [-1, -1, -1, -1, 0]), ("pr", [-1, -1, -1, -1, 3])]]))
        blob, report = self.bake(node, clips)
        f = ca.read_fire(blob)
        self.assertEqual(f["chains"][0][0], -1)      # next is a clip without data: -1, never an index into a different clip
        self.assertEqual(report["dropped"], ["gone"])
        self.assertEqual(sorted(f["chains"]), [0, 2, 3])   # baked indices of a, l1, l2; the loop was walked once each

    def test_a_non_overlay_head_is_kept_and_reported(self):
        node = graph(("stand", [[("ar", [-1, -1, -1, -1, 0])]]))
        blob, report = self.bake(node, [Clip("base clip", type_=0)])
        self.assertEqual(ca.read_fire(blob)["labels"]["ar"][0], 0)
        self.assertEqual(report["not_overlay"], ["base clip"])   # overlay_animation_apply ignores it: the bake does not hide that

    def test_labels_of_16_characters_are_refused(self):
        with self.assertRaises(ValueError):
            self.bake(graph(("stand", [[("0123456789abcdef", [])]])), [])

    def test_layout_is_what_the_c_reader_parses(self):
        clips = [Clip("a"), Clip("b")]
        node = graph(("stand", [[("ar", [-1, -1, -1, -1, 0]), ("", [])]]))
        blob, _ = self.bake(node, clips)
        self.assertEqual((ca.FIRE_HEAD.size, ca.FIRE_ROW.size, ca.FIRE_CHAIN.size), (8, 28, 8))
        magic, labels, chains = ca.FIRE_HEAD.unpack_from(blob, 0)
        self.assertEqual((magic, labels, chains, len(blob)), (b"DCFA", 2, 1, 8 + 2 * 28 + 8))
        self.assertEqual(blob[8:10], b"ar")
        self.assertEqual(struct.unpack_from("<6h", blob, 8 + 16), (0, -1, -1, -1, -1, -1))   # clips s16[6] right after the 16 byte label
        self.assertEqual(struct.unpack_from("<hhf", blob, 8 + 56), (0, -1, 1.0))             # the chain rows follow the label rows


@unittest.skipUnless(INVADER, invader_defs.REASON)
class KeySpaceTests(unittest.TestCase):
    def test_fire_key_matches_the_c_header(self):
        header = (ROOT / "src/anim.h").read_text(encoding="utf-8")
        self.assertEqual(int(re.search(r"#define ANIM_FIRE_KEY (0x[0-9A-Fa-f]+)u", header).group(1), 16), ca.FIRE_KEY)
        self.assertEqual(int(re.search(r"#define ANIM_FIRE_CLIPS (\d+)", header).group(1)), len(ca.OVERLAY_SLOTS))

    def test_fire_key_collides_with_no_other_prefix_and_survives_every_filter(self):
        """Every reader looks anim keys up exactly; custom_models.apply drops rows in [first custom tag, 0x20000000); test_fp_rigs picks the hands
        maps by 'top bits 01 and bit 29 clear'.  0xE0000000 | antr is none of those."""
        prefixes = {"graph": ca.GRAPH_KEY, "arms": ca.ARMS_KEY, "stance": ca.STANCE_KEY, "device": ca.DEVICE_KEY, "damage": ca.DAMAGE_KEY,
                    "fire": ca.FIRE_KEY, "mouth": ca.MOUTH_KEY}
        self.assertEqual(ca.FIRE_KEY, 0xE0000000)
        self.assertEqual(len({v & 0xE0000000 for v in prefixes.values()}), len(prefixes))   # distinct top three bits
        self.assertTrue(all(v >= 0x20000000 for v in prefixes.values()))
        source = (ROOT / "tools/assets/custom_models.py").read_text(encoding="utf-8")
        self.assertIn("not (k < 0x20000000 and k >= first)", source)
        for tag in (0, 239, 2438, 3357, 65535):
            k = ca.FIRE_KEY | tag
            self.assertFalse(k < 0x20000000)
            self.assertFalse(k & 0xC0000000 == ca.ARMS_KEY and not k & 0x20000000 and k >> 30 == 1)   # tests/test_fp_rigs.py's hands predicate
            self.assertNotIn(k, {p | tag for n, p in prefixes.items() if n != "fire"})
        self.assertLess(65535, 0x10000000)

    def test_built_paks_stay_under_the_row_cap_of_open_anims(self):
        """src/level.c open_anims refuses an index of more than 256 rows"""
        for pak in sorted(BUILD.glob("*/anims.pak")):
            data = pak.read_bytes()
            self.assertLessEqual(struct.unpack_from("<I", data, 4)[0], 256, pak)


def read_pak(path):
    data = path.read_bytes()
    count = struct.unpack_from("<I", data, 4)[0]
    rows = {}
    for i in range(count):
        key, off, size = struct.unpack_from("<III", data, 8 + 12 * i)
        rows[key] = data[off:off + size]
    return rows


def entries(graph_blob):
    """DCN2 clip table -> [(name, frames, loop, next, type)]"""
    nodes, count = struct.unpack_from("<HH", graph_blob, 4)
    table = 64 + ((nodes * 2 + 3) & ~3)
    out = []
    for i in range(count):
        name, frames, loop, nxt, kind = struct.unpack_from("<32sHHhH", graph_blob, table + 48 * i)
        out.append((name.split(b"\0")[0].decode(), frames, loop, nxt, kind))
    return out


@unittest.skipUnless(A10_ANIMS.exists(), WHOLE_ANIMS_REQUIRED)
@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealGraphTests(unittest.TestCase):
    """The whole a10 biped graphs; see the untrimmed-fixture command above."""

    @classmethod
    def setUpClass(cls):
        cls.pak = read_pak(A10_ANIMS)

    def fire(self, antr):
        f = ca.read_fire(self.pak[ca.FIRE_KEY | antr])
        names = entries(self.pak[ca.GRAPH_KEY | antr])
        return f, names

    def test_the_spec_clips(self):
        """marine ar fire-1 139 (4 f) fire-2 140, sg 158, hp 124; elite pistol 100; grunt pr 82, pp 80, ne 79; cyborg ar 163, hp 143"""
        f, names = self.fire(MARINE)
        self.assertEqual(f["labels"]["ar"], [139, 140, -1, -1, -1, -1])
        self.assertEqual((names[139][0], names[139][1], names[140][1]), ("stand rifle ar fire-1", 4, 15))
        self.assertEqual((f["labels"]["sg"][0], f["labels"]["hp"][0], f["labels"]["ne"][0]), (158, 124, 139))
        self.assertEqual((f["labels"][""], f["labels"]["sr"], f["labels"]["pr"]), ([-1] * 6, [-1] * 6, [-1] * 6))
        f, names = self.fire(ELITE)
        self.assertEqual([f["labels"][k][0] for k in ("pr", "pp", "ne")], [100, 100, 100])
        self.assertEqual((names[100][0], names[100][1]), ("stand pistol pp fire-1", 6))
        self.assertEqual([f["labels"][k] for k in ("hp", "pb", "c needler", "fb")], [[-1] * 6] * 4)   # rifles and the sword have none
        f, names = self.fire(GRUNT)
        self.assertEqual([f["labels"][k][0] for k in ("pr", "pp", "ne")], [82, 80, 79])
        self.assertEqual([names[i][1] for i in (82, 80, 79)], [9, 9, 8])
        f, names = self.fire(CYBORG)
        self.assertEqual((f["labels"]["ar"][:2], f["labels"]["hp"][0], f["labels"]["rl"][0]), ([163, 164], 143, 133))
        self.assertEqual((names[163][1], names[143][1], names[133][1]), (4, 9, 25))
        self.assertEqual((f["labels"]["sg"][0], f["labels"]["sg"][4]), (178, 177))   # the shotgun's chamber-1 (slot 2) is the primary chamber overlay
        self.assertEqual(names[177][0], "stand rifle sg chamber-1")

    def test_every_clip_is_named_after_its_slot_and_is_a_lone_overlay_without_a_loop(self):
        for antr in (MARINE, ELITE, GRUNT, CYBORG):
            f, names = self.fire(antr)
            self.assertTrue(any(c >= 0 for clips in f["labels"].values() for c in clips))
            for label, clips in f["labels"].items():
                for k, clip in enumerate(clips):
                    if clip < 0:
                        continue
                    name, frames, loop, nxt, kind = names[clip]
                    self.assertRegex(name, r"^stand \w+ (\w+ )?%s(%%\d+)?$" % re.escape(SLOT_NAMES[k]), f"{antr} {label!r} slot {k}")
                    self.assertEqual((kind, loop, nxt), (1, 0, -1), f"{antr} {name}: overlay, no loop frame, no permutation")
                    self.assertEqual(f["chains"][clip], (-1, 1.0), f"{antr} {name}: a lone clip is picked at any r")

    def test_dcfa_agrees_with_the_damage_blob_on_weights_and_next(self):
        """the walk is the same data: reusing anim_damage_pick on the DCDA of the graph (when it has one) gives the same clip"""
        for antr in (MARINE, ELITE, GRUNT, CYBORG):
            f, _ = self.fire(antr)
            d = ca.read_damage(self.pak[ca.DAMAGE_KEY | antr])
            for clip, (nxt, weight) in f["chains"].items():
                self.assertEqual((d["clips"][clip]["next"], d["clips"][clip]["weight"]), (nxt, weight))

    def test_graphs_without_a_fire_overlay_get_no_row(self):
        fires = {k & 0x1FFFFFFF for k in self.pak if k & 0xE0000000 == ca.FIRE_KEY}
        self.assertEqual(fires, {MARINE, ELITE, GRUNT, CYBORG})   # not captain (413), cortana, the cinematic graphs
        report = json.loads(A10_ANIMS.with_suffix(".json").read_text(encoding="utf-8"))
        rows = {k: v for k, v in report.items() if k.startswith("fire ")}
        self.assertEqual(len(rows), 4)
        for row in rows.values():
            self.assertEqual((row["dropped"], row["not_overlay"]), ([], []))


@unittest.skipUnless((ASSETS / "tags.pak").exists(), "a10 tags.pak not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealTagTests(unittest.TestCase):
    """the questions the bake format hangs on, answered from the retail antr tags themselves"""

    @classmethod
    def setUpClass(cls):
        try:
            import anim_lib as al
            import halotags as ht
            from convert_collision import read_pak as read_tags
            cls.al, cls.ht, cls.read_tags = al, ht, staticmethod(read_tags)
            cls.map = xiso_config.load_map("a10")
            cls.tags = read_tags(ASSETS)
        except Exception as exc:   # no game image configured
            raise unittest.SkipTest(f"map unavailable: {exc}")
        cls.by_index = {t.index: t for t in cls.map.tags}

    @unittest.skipUnless(A10_ANIMS.exists(), WHOLE_ANIMS_REQUIRED)
    def test_the_bake_equals_a_fresh_bake_of_the_tags(self):
        pak = read_pak(A10_ANIMS)
        for antr in (MARINE, ELITE, GRUNT, CYBORG):
            blob = self.tags[antr][1]
            _, anims = self.al.load_antr(blob)
            fresh, _ = ca.bake_fire(self.by_index[antr].node, anims, ca.clip_fields(blob), ca.usable_index(anims))
            self.assertEqual(fresh, pak[ca.FIRE_KEY | antr])

    def test_no_stand_seat_class_repeats_a_label(self):
        """DCWC keeps the last of a class's repeated labels, units.c:8192 the first: retail data has none, so the two tables agree"""
        for antr in (MARINE, ELITE, GRUNT, CYBORG):
            node = self.by_index[antr].node
            for seat in node["units"]:
                if (seat["label"] or "").lower() != "stand":
                    continue
                for cls in seat["weapons"]:
                    labels = [(w["label"] or "").lower() for w in cls["weapon types"]]
                    self.assertEqual(len(labels), len(set(labels)), f"antr {antr}")
            _, anims = self.al.load_antr(self.tags[antr][1])
            _, rows = ca.bake_stances(node, ca.usable_index(anims))
            self.assertEqual(sorted(rows), sorted(ca.fire_labels(node)), f"antr {antr}: DCWC and DCFA name the same weapon labels")

    def test_fire_and_soft_ping_overlays_lose_nothing_in_the_dcn2_bake(self):
        """bake_values keeps a node only when it changes between frames, so an overlay node that is constant AND not the identity would be lost
        (overlay_animation_apply adds it to the base pose).  None of the fire / chamber / s-ping clips has one."""
        import numpy as np
        for antr in (MARINE, ELITE, GRUNT, CYBORG):
            node = self.by_index[antr].node
            _, anims = self.al.load_antr(self.tags[antr][1])
            wanted = {c for clips in ca.fire_labels(node).values() for c in clips if c >= 0}
            soft_pings = [x["animation"] for x in node["unit damage"]][:44]   # the s-ping block (type 0); h-ping and the kills are not overlays
            wanted |= {c for c in soft_pings if c is not None and c >= 0}
            todo, seen = list(wanted), set()
            while todo:
                c = todo.pop()
                if c in seen or c is None or c < 0:
                    continue
                seen.add(c)
                todo.append(anims[c].next)
            self.assertTrue(seen)
            blob = self.tags[antr][1]
            nn = len(self.al.load_antr(blob)[0])
            base = struct.unpack_from("<III", blob, self.al.RF["animations"][0])[1]
            for c in sorted(seen):
                a = anims[c]
                self.assertEqual(a.type, 1, f"antr {antr} {a.name}: overlay")
                self.assertEqual(a.loop, 0, f"antr {antr} {a.name}: no loop frame (a clip ends when its counter reaches frame_count - 1)")
                at = base + self.al.ANIM_SIZE * c   # the AUTHORED node flags: overlay_animation_apply uses only those nodes; a node outside them is skipped
                rf = self.al.bits(*struct.unpack_from("<2I", blob, at + self.al.AF["node rotation flag data"][0]), nn)
                tf = self.al.bits(*struct.unpack_from("<2I", blob, at + self.al.AF["node transform flag data"][0]), nn)
                for n in range(nn):
                    if rf[n] and np.ptp(a.rot[:, n], axis=0).max() <= 1e-4:
                        self.assertLess(abs(abs(a.rot[0, n, 3]) - 1.0), 1e-3, f"antr {antr} {a.name} node {n}: authored constant rotation is not the identity")
                    if tf[n] and np.ptp(a.pos[:, n], axis=0).max() <= 1e-5:
                        self.assertLess(np.abs(a.pos[0, n]).max(), 1e-5, f"antr {antr} {a.name} node {n}: authored constant translation is not zero")

    def test_the_jackal_and_hunter_of_the_other_maps(self):
        """jackal fire-1 is clip 65 (6 f) with the pistol labels; the hunter's stand seat shares its crouch unarmed fr clip.  Baked in memory from the
        built tags of a30 / b30 / c10 (their anims.pak is not rebuilt here)."""
        seen = 0
        for name in ("a30", "b30", "c10"):
            if not (BUILD / name / "tags.pak").exists():
                continue
            m = xiso_config.load_map(name)
            tags = self.read_tags(BUILD / name)
            for t in m.tags:
                if t.cls != "antr" or t.index not in tags or not ("jackal" in t.path or "hunter" in t.path):
                    continue
                _, anims = self.al.load_antr(tags[t.index][1])
                blob, rep = ca.bake_fire(t.node, anims, ca.clip_fields(tags[t.index][1]), ca.usable_index(anims))
                f = ca.read_fire(blob)
                self.assertEqual((rep["dropped"], rep["not_overlay"]), ([], []), f"{name} {t.path}")
                if "jackal" in t.path:
                    self.assertEqual([f["labels"][k][0] for k in ("pp", "pr", "ne")], [65, 65, 65], f"{name} {t.path}")
                    self.assertEqual(anims[65].name, "stand pistol pr fire-1")
                    self.assertEqual((anims[65].frames, anims[65].type), (6, 1))
                else:
                    self.assertEqual(f["labels"]["fr"][0], 14)
                    self.assertEqual(anims[14].name, "crouch unarmed fr fire-1")
                seen += 1
        if not seen:
            self.skipTest("no other map built")


@unittest.skipUnless(INVADER, invader_defs.REASON)
class OverlayLawTests(unittest.TestCase):
    """the pure timing helpers of src/anim.c, mirrored here from the OpenCE source text so a change to either side is noticed.  The C side is
    exercised by tests/anim_test.c (HostTests below)."""

    def source(self):
        if opence_file("units/units.c") is None or opence_file("units/units.h") is None:
            self.skipTest(UNAVAILABLE)
        return opence_file("units/units.c").read_text(encoding="utf-8", errors="replace")

    def test_the_refused_state_list_is_the_opence_one(self):
        text = self.source()
        body = text[text.index("static void unit_animation_start_overlay_action("):text.index("void unit_handle_weapon_state_change(")]
        opence = set(re.findall(r"case _unit_state_(\w+):", body[:body.index("default:")]))
        c = (ROOT / "src/anim.c").read_text(encoding="utf-8")
        fn = c[c.index("int anim_overlay_may_start("):c.index("int anim_overlay_loops(")]
        ours = {m.lower() for m in re.findall(r"ANIM_UNIT_(\w+)", fn)}
        self.assertEqual(ours, opence)
        self.assertEqual(len(opence), 14)

    def test_the_loop_rule_and_enum_order_are_the_opence_ones(self):
        text = self.source()
        loops = text[text.index("static boolean unit_animation_overlay_action_loops(\n\tstruct unit_animation *animation)\n{"):]
        loops = loops[:loops.index("return result;")]
        self.assertIn("animation->state>=_unit_state_turn_right", loops)
        self.assertIn("animation->state<=_unit_state_move_front", loops)
        units_h = opence_file("units/units.h").read_text(encoding="utf-8", errors="replace")
        states = units_h[units_h.index("_unit_state_idle = 0,"):]
        states = states[:states.index("NUMBER_OF_UNIT_STATES")]
        opence = [m.upper() for m in re.findall(r"_unit_state_(\w+)", states)]
        header = (ROOT / "src/anim.h").read_text(encoding="utf-8")
        block = header[header.index("ANIM_UNIT_IDLE"):header.index("ANIM_UNIT_STATES")]
        ours = re.findall(r"ANIM_UNIT_(\w+)", block)
        self.assertEqual(ours, opence)

    def test_the_overlay_action_slots_are_the_opence_ones(self):
        text = self.source()
        body = text[text.index("static void unit_animation_start_overlay_action("):text.index("void unit_handle_weapon_state_change(")]
        units_h = opence_file("units/units.h").read_text(encoding="utf-8", errors="replace")
        units_h = units_h[units_h.index("_unit_weapon_class_animation_idle = 0,"):]
        classes = re.findall(r"_unit_weapon_class_animation_(\w+)", units_h[:units_h.index("}")])
        mapped = dict(re.findall(r"case (\d): anim_slot = _unit_weapon_class_animation_(\w+);", body))
        slots = tuple(classes.index(mapped[str(k)]) for k in range(1, 7))
        self.assertEqual(slots, ca.OVERLAY_SLOTS)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class HostTests(unittest.TestCase):
    def test_anim_c(self):
        """tests/anim_test.c over src/anim.c: the synthetic DCFA reader and the overlay timing rules, and the a10 graphs when built"""
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "anim_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/anim_test.c"), str(ROOT / "src/anim.c"),
                            str(ROOT / "src/fp_weapon.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)],
                           check=True, cwd=ROOT)
            out = subprocess.run([str(exe), "assets_build/a10/models.pak", str(A10_ANIMS)], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertNotIn("FAIL", out.stdout)
        self.assertIn("ok", out.stdout.splitlines()[-1])
        pak = A10_ANIMS
        if pak.exists():
            self.assertIn("real assets: fire checked", out.stdout)
        else:
            self.assertIn("synthetic checks only", out.stdout)


if __name__ == "__main__":
    unittest.main()

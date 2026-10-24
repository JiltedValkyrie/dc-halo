"""The player's body graph is baked lean (tools/assets/convert_anims.py body_keep): the same clips the port plays, byte for byte, from a smaller graph.

Every test bakes the cyborg graph twice in process (the whole graph and the lean one, from the map's own tags) and compares them, so it holds before and after anims.pak is
rebuilt; a test at the end checks a built anims.pak against the lean bake when it is already lean.  Needs the Xbox map image (HALO_XISO) and assets_build/<map>/tags.pak."""
import json
from pathlib import Path
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))

BODY = "characters\\cyborg\\cyborg"
MAPS = ("a30", "b40")   # a30: a vehicle map with the Warthog seats; b40: the Ghost / scorpion / turret palette, VEHICLES still off
ALL_MAPS = ("a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
SEAT_FIELDS = ("enter", "exit", "idle", "acc_fb", "acc_lr", "acc_ud", "look")


def available(name):
    if not (ROOT / "assets_build" / name / "tags.pak").exists():
        return False
    try:
        import halotags
        return bool(halotags.config().get("HALO_XISO")) and Path(halotags.config()["HALO_XISO"]).exists()
    except Exception:
        return False


def clip_table(blob):
    """DCN2 -> [(name, frames, loop, next name, type, left, right, data bytes)] in baked order."""
    import convert_anims as ca
    nodes, count = struct.unpack_from("<HH", blob, 4)
    table = 64 + ((nodes * 2 + 3) & ~3)
    sizes = ca.clip_bytes(blob)
    rows = []
    for i in range(count):
        name, frames, loop, nxt, kind, off, left, right = struct.unpack_from("<32sHHhHIBBxx", blob, table + 48 * i)
        rows.append([name.split(b"\0")[0].decode("latin-1"), frames, loop, nxt, kind, left, right, blob[off:off + sizes[i]]])
    for row in rows:
        row[3] = rows[row[3]][0] if row[3] >= 0 else None
    return rows


class Bake:
    """The inputs convert_anims.main gives body_keep for one map, and both bakes."""
    cache = {}

    @classmethod
    def of(cls, name):
        if name in cls.cache:
            return cls.cache[name]
        import convert_anims as ca
        import halotags as ht
        from convert_collision import read_pak
        m = ht.load_map(name)
        scn = m.find("scnr")[0].node
        by_index = {t.index: t for t in m.tags}
        pak = read_pak(ROOT / "assets_build" / name)
        node_tag = next(t for t in m.tags if t.cls == "antr" and t.path == BODY)
        at = node_tag.index
        node = node_tag.node
        _, anims = ca.al.load_antr(pak[at][1])
        index = ca.usable_index(anims)
        fields, keys = ca.clip_fields(pak[at][1]), ca.clip_keys(pak[at][1])
        labels = {(seat["label"] or "").lower() for e in scn["vehicle palette"] for seat in e["name"].tag.node["seats"] if seat["label"]} - {"stand", "crouch"}
        melee = name in ca.MELEE_MAPS
        keep = ca.body_keep(node, anims, fields, keys, index, melee, labels)
        safe = ca.body_keep(node, anims, fields, keys, index, melee, labels, locomotion=True)
        mouth = {ca.mouth_source_clip(node)}
        full, _, _ = ca.bake_graph(pak[at][1], tag_flag_clips=mouth)
        lean, _, _ = ca.bake_graph(pak[at][1], tag_flag_clips=mouth, keep=keep)
        out = cls.cache[name] = dict(ca=ca, m=m, scn=scn, by_index=by_index, pak=pak, at=at, node=node, anims=anims, index=index, fields=fields, keys=keys,
                                     labels=labels, melee=melee, keep=keep, safe=safe, full=full, lean=lean, full_rows=clip_table(full), lean_rows=clip_table(lean),
                                     lean_index=ca.usable_index(anims, keep), mouth=mouth)
        return out


@unittest.skipUnless(any(available(m) for m in MAPS), "needs HALO_XISO and assets_build/<map>/tags.pak")
class BodyGraphTrim(unittest.TestCase):
    maps = [m for m in MAPS if available(m)]

    def test_every_kept_clip_is_the_full_clips_bytes(self):
        for name in self.maps:
            b = Bake.of(name)
            full = {r[0]: r for r in b["full_rows"]}
            self.assertEqual(len(full), len(b["full_rows"]), "clip names are unique, so a clip is found by name")
            for row in b["lean_rows"]:
                ref = full[row[0]]
                self.assertEqual(row[1:3] + row[4:], ref[1:3] + ref[4:], f"{name} {row[0]}: record and frame data byte for byte")
                self.assertEqual(row[3], ref[3], f"{name} {row[0]}: the permutation chain follows (next) by name")
            self.assertLess(len(b["lean"]), len(b["full"]), name)

    def test_seat_clips_of_every_palette_seat_survive(self):
        """the Warthog and every other palette vehicle's seat clips, enter / exit / idle / acceleration / look, by name, for the antr's seat rows"""
        for name in self.maps:
            b = Bake.of(name)
            ca = b["ca"]
            full_names = [r[0] for r in b["full_rows"]]
            lean_names = {r[0] for r in b["lean_rows"]}
            wanted = 0
            for seat in b["node"]["units"]:
                label = (seat["label"] or "").lower()
                if label not in b["labels"]:
                    continue
                clips, _ = ca.seat_clips(seat, b["index"])
                for field in SEAT_FIELDS:
                    if clips[field] >= 0:
                        wanted += 1
                        self.assertIn(full_names[clips[field]], lean_names, f"{name} {label} {field}")
            self.assertGreater(wanted, 10, name)
            if name == "a30":
                self.assertIn("w-driver", b["labels"])   # the Warthog
            if name == "b40":
                self.assertIn("g-driver", b["labels"])   # the Ghost: its rows are built the day b40 turns VEHICLES on

    def test_rider_rows_resolve_to_the_same_clip_names(self):
        for name in self.maps:
            b = Bake.of(name)
            ca = b["ca"]
            full_names = [r[0] for r in b["full_rows"]]
            lean_names = [r[0] for r in b["lean_rows"]]
            blob_full, rows_full = ca.bake_riders(b["node"], b["index"], b["labels"])
            blob_lean, rows_lean = ca.bake_riders(b["node"], b["lean_index"], b["labels"])
            self.assertEqual([r["label"] for r in rows_full], [r["label"] for r in rows_lean], name)
            for full, lean in zip(rows_full, rows_lean):
                for field in SEAT_FIELDS:
                    self.assertEqual(full_names[full[field]] if full[field] >= 0 else None, lean_names[lean[field]] if lean[field] >= 0 else None, f"{name} {full['label']} {field}")

    def test_the_death_clips_of_every_damage_section_and_the_pings(self):
        """OpenCE unit damage table: every populated entry (kill and ping, every section / direction) plays the same clip name, permutations included"""
        for name in self.maps:
            b = Bake.of(name)
            ca = b["ca"]
            full_names = [r[0] for r in b["full_rows"]]
            lean_names = [r[0] for r in b["lean_rows"]]
            table = [x["animation"] for x in b["node"]["unit damage"]]
            populated = 0
            for slot, old in enumerate(table):
                f = b["index"].get(old, -1) if old is not None and old >= 0 else -1
                l = b["lean_index"].get(old, -1) if old is not None and old >= 0 else -1
                self.assertEqual(f >= 0, l >= 0, f"{name} damage slot {slot}")
                if f >= 0:
                    populated += 1
                    self.assertEqual(full_names[f], lean_names[l], f"{name} damage slot {slot}")
                    # the permutation chain from that head
                    cf, cl = old, old
                    seen = set()
                    while cf is not None and cf >= 0 and cf in b["index"] and cf not in seen:
                        seen.add(cf)
                        self.assertIn(cf, b["lean_index"], f"{name} chain of damage slot {slot}")
                        cf = b["anims"][cf].next
            self.assertGreaterEqual(populated, 100, name)   # the cyborg's table has 132 populated rows
            airborne, landing = ca.stand_seat(b["node"])
            for old in (airborne, landing):
                if old >= 0:
                    self.assertIn(old, b["lean_index"], f"{name} stand seat dead clip")

    def test_damage_blob_rows_agree_with_the_full_bake(self):
        for name in self.maps:
            b = Bake.of(name)
            ca = b["ca"]
            variants = [ca.damage_variant(t.index, t.node) for t in b["by_index"].values() if t.cls == "bipd" and t.node["animation graph"] and t.node["animation graph"].tag.index == b["at"]]
            table = [x["animation"] for x in b["node"]["unit damage"]]
            seat = ca.stand_seat(b["node"])
            full_blob, full_rep = ca.bake_damage(table, seat, b["anims"], b["fields"], b["index"], variants)
            lean_blob, lean_rep = ca.bake_damage(table, seat, b["anims"], b["fields"], b["lean_index"], variants)
            full, lean = ca.read_damage(full_blob), ca.read_damage(lean_blob)
            full_names = [r[0] for r in b["full_rows"]]
            lean_names = [r[0] for r in b["lean_rows"]]
            self.assertEqual(lean_rep["dropped"], full_rep["dropped"], name)
            self.assertEqual(lean_rep["damage_clips"], full_rep["damage_clips"], name)
            by_name = {full_names[i]: c for i, c in enumerate(full["clips"])}
            for i, c in enumerate(lean["clips"]):
                if c["flags"] & 1:   # a clip the damage table uses: its weight, root-motion type and frame info are the full bake's
                    ref = by_name[lean_names[i]]
                    self.assertEqual((c["weight"], c["info_type"], c["frames"], c["info"]), (ref["weight"], ref["info_type"], ref["frames"], ref["info"]), f"{name} {lean_names[i]}")
            self.assertEqual([lean_names[c] if c >= 0 else None for c in lean["table"]], [full_names[c] if c >= 0 else None for c in full["table"]], name)
            self.assertEqual(lean["airborne_dead"] >= 0, full["airborne_dead"] >= 0, name)
            self.assertEqual(lean["landing_dead"] >= 0, full["landing_dead"] >= 0, name)

    def test_cryo_idle_and_stance_idles_and_the_default_idle(self):
        for name in self.maps:
            b = Bake.of(name)
            ca = b["ca"]
            lean_names = {r[0] for r in b["lean_rows"]}
            full_names = [r[0] for r in b["full_rows"]]
            for wanted in ("CT-driver exit", "CT-driver unarmed idle"):
                if wanted in full_names:
                    self.assertIn(wanted, lean_names, f"{name}: the cryo tube's Chief (level.c anim_find)")
            _, rows = ca.bake_stances(b["node"], b["index"], airborne=b["melee"])
            for label, clips in rows.items():
                if clips[0] >= 0:
                    self.assertIn(full_names[clips[0]], lean_names, f"{name} stance {label!r} idle")
            for idle in ca.IDLE_NAMES:
                if idle in full_names:
                    self.assertIn(idle, lean_names, f"{name} default idle {idle}")
                    break

    def test_the_safe_set_is_a_superset_and_the_lean_set_is_closed(self):
        for name in self.maps:
            b = Bake.of(name)
            self.assertTrue(b["keep"] <= b["safe"], name)
            for old in b["keep"]:
                nxt = b["anims"][old].next
                if nxt is not None and nxt in b["index"]:
                    self.assertIn(nxt, b["keep"], f"{name}: the chain of {b['anims'][old].name} stays whole")

    def test_the_lean_graph_is_much_smaller(self):
        for name in self.maps:
            b = Bake.of(name)
            self.assertLess(len(b["lean"]), 0.6 * len(b["full"]), f"{name}: {len(b['lean'])} of {len(b['full'])} B")
            self.assertLess(len(b["safe"]), len(b["index"]))

    def test_a_built_pak_that_is_lean_is_the_lean_bake(self):
        for name in self.maps:
            b = Bake.of(name)
            built = ROOT / "assets_build" / name / "anims.pak"
            if not built.exists():
                continue
            import player_body
            anims, data = player_body.read_index(built, b"DCAP")
            key = 0x80000000 | b["at"]
            self.assertIn(key, anims)
            off, size = anims[key]
            blob = data[off:off + size]
            self.assertIn(blob, (b["full"], b["lean"]), f"{name}: anims.pak holds the whole body graph or the lean one, nothing in between (rebuild: convert_anims.py --map {name})")


class NoActorUsesTheBody(unittest.TestCase):
    """the claim the lean graph rests on: no spawn names the cyborg model on any built map (the Chief is the player's body, a scripted placement or a cutscene actor)"""

    def test_no_spawn_uses_the_cyborg_model(self):
        checked = 0
        for name in ALL_MAPS:
            root = ROOT / "assets_build" / name
            audit, index = root / "campaign/runtime_audit.json", root / "tagindex.bin"
            if not (audit.exists() and index.exists()):
                continue
            import player_body
            tag = player_body.tag_names(root).get(("mode", BODY))
            self.assertIsNotNone(tag, name)
            spawns = json.loads(audit.read_text(encoding="utf-8"))["spawns"]
            self.assertEqual([s for s in spawns if s["model"] == tag], [], f"{name}: an actor spawn uses the Chief's model, its graph cannot be baked lean")
            checked += 1
        if not checked:
            self.skipTest("no built campaign map")


class ConverterRules(unittest.TestCase):
    def setUp(self):
        self.c = (ROOT / "tools/assets/convert_anims.py").read_text(encoding="utf-8")

    def test_a10_is_not_trimmed(self):
        self.assertIn("BODY_TRIM_MAPS = MELEE_MAPS", self.c)
        self.assertNotIn('"a10"', self.c[self.c.index("MELEE_MAPS = frozenset("):self.c.index("MELEE_MAPS = frozenset(") + 120])

    def test_every_table_of_the_graph_goes_through_index_of(self):
        main = self.c[self.c.index("def main(argv):"):]
        self.assertNotIn("bake_stances(by_index[at].node, usable_index(", main)
        self.assertNotIn("bake_mouth(by_index[at].node, usable_index(", main)
        self.assertIn("bake_riders(by_index[at].node, index_of(at), seat_labels)", main)
        self.assertIn("keep=keep_for(at)", main)
        self.assertEqual(main.count("keep=keep_for(at)"), 2)   # both places the player's graph is baked

    def test_an_actor_graph_is_never_trimmed(self):
        main = self.c[self.c.index("def main(argv):"):]
        self.assertIn('at not in {t.node["animation graph"].tag.index for t in actor_units}', main)
        self.assertIn("t.path.startswith(PLAYER_BIPEDS)", main)


if __name__ == "__main__":
    unittest.main()

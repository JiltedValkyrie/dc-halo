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
MAPS = ("a30", "b40")   # a30: a vehicle map with the Warthog seats; b40: the Ghost / scorpion / turret palette (VEHICLES on since 9c P5a)
ALL_MAPS = ("a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
SEAT_FIELDS = ("enter", "exit", "idle", "acc_fb", "acc_lr", "acc_ud", "look")


def ca_diet():
    import convert_anims
    return convert_anims.DIET_MAPS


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
    sizes = ca.baked_clip_bytes(blob)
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
        BS = chr(92)
        ca.CRYO_MAP = any(t.path.lower().endswith("devices" + BS + "cryotube" + BS + "cryotube") for t in m.tags)   # as convert_anims.main: F117, only a map with a cryotube machine keeps the CT-driver clips
        keep = ca.body_keep(node, anims, fields, keys, index, melee, labels, extra_names=ca.CINE_BODY_CLIPS.get(name, ()))   # as convert_anims.main: the Chief's cutscene walk clips
        before = ca.body_keep(node, anims, fields, keys, index, melee, labels)   # the lean graph before CINE_BODY_CLIPS (2026-11-05): a pak baked then is still a lean bake
        safe = ca.body_keep(node, anims, fields, keys, index, melee, labels, locomotion=True, extra_names=ca.CINE_BODY_CLIPS.get(name, ()))   # as convert_anims.main: the cutscene clips (b40: a recorded crouch walk) are in the safe set too
        if name in ca.DIET_MAPS:   # the heap diet: the campaign pak's lean graph (tests/test_heap_diet.py resolves its readers)
            keep &= ca.reader_keep(node, anims, fields, keys, index, labels, set(), ca.READER_NAMES[name].get(BODY, ()), True)
            before &= ca.reader_keep(node, anims, fields, keys, index, labels, set(), ca.READER_NAMES[name].get(BODY, ()), True)
        mouth = {ca.mouth_source_clip(node)}
        full, _, _ = ca.bake_graph(pak[at][1], tag_flag_clips=mouth)
        lean, _, _ = ca.bake_graph(pak[at][1], tag_flag_clips=mouth, keep=keep)
        lean_before, _, _ = ca.bake_graph(pak[at][1], tag_flag_clips=mouth, keep=before)
        out = cls.cache[name] = dict(ca=ca, m=m, scn=scn, by_index=by_index, pak=pak, at=at, node=node, anims=anims, index=index, fields=fields, keys=keys,
                                     labels=labels, cryo=ca.CRYO_MAP, melee=melee, keep=keep, safe=safe, full=full, lean=lean, lean_before=lean_before, full_rows=clip_table(full), lean_rows=clip_table(lean),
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
                if name not in ca_diet() or row[0].split("%")[0].rsplit(" ", 1)[-1] != "idle":   # the heap diet: a looped idle's chain is not walked (anim_update)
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
                if wanted in full_names and b["cryo"]:   # F117: only a map with a cryotube machine (a10)
                    self.assertIn(wanted, lean_names, f"{name}: the cryo tube's Chief (level.c anim_find)")
                elif wanted in full_names:
                    self.assertNotIn(wanted, lean_names, f"{name}: no cryotube machine, the clips are dropped")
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
                looped = b["anims"][old].name.split("%")[0].rsplit(" ", 1)[-1] in ("idle", "move-front", "move-back", "move-left", "move-right")   # the heap diet: anim_update walks no `next` of a looping animator
                if nxt is not None and nxt in b["index"] and not (looped and name in ca_diet()):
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
            import convert_anims as ca
            anims, data = player_body.read_index(built, b"DCAP")
            key = 0x80000000 | b["at"]
            self.assertIn(key, anims)
            off, size = anims[key]
            blob = data[off:off + size]
            allowed = [b["full"], b["lean"], b["lean_before"]]   # lean_before: a pak baked before CINE_BODY_CLIPS (build_cinematics.py then refuses the walk paths: rebake anims)
            if name in ca.SHARE_CLIP_MAPS:   # F-HEAP-GATE: byte-equal clips stored once (convert_anims.share_equal_clips), a30 and b40
                allowed += [ca.share_equal_clips(b["full"]), ca.share_equal_clips(b["lean"]), ca.share_equal_clips(b["lean_before"])]
            self.assertIn(blob, allowed, f"{name}: anims.pak holds the whole body graph or the lean one (clip-shared on a share map), nothing in between (rebuild: convert_anims.py --map {name})")


def seat_clip_names(seat, anims):
    """every clip a unit seat names, its own and its weapon classes', as names"""
    out = {anims[x["animation"]].name for x in seat["animations"] if x["animation"] is not None and x["animation"] >= 0}
    for cls in seat["weapons"]:
        out.update(anims[x["animation"]].name for x in cls["animations"] if x["animation"] is not None and x["animation"] >= 0)
    return out


@unittest.skipUnless(any(available(m) for m in ALL_MAPS), "needs HALO_XISO and assets_build/<map>/tags.pak")
class EveryTrimmedMapKeepsWhatTheChiefRides(unittest.TestCase):
    """The Chief on the Pelican (the extraction ride, p-driver / p-riderlf / p-riderrf), the lifepod, the cryo tube, the Warthog, the Ghost, the scorpion, the turret and
    the Banshee, on every map that is baked lean: each clip of each of those seats of the cyborg graph (enter, exit, idle, acceleration, look and the weapon classes)
    is in the lean graph.  A seat the cyborg graph has no label for (the c_dropship's, the Pelican's cargo rows) has no Chief clip in the whole graph either."""
    maps = [m for m in ALL_MAPS if available(m)]

    def seats(self, b):
        return {(s["label"] or "").lower(): s for s in b["node"]["units"]}

    def test_every_clip_of_every_palette_seat_survives(self):
        for name in self.maps:
            b = Bake.of(name)
            lean = {r[0] for r in b["lean_rows"]}
            have = self.seats(b)
            ridden = 0
            for label in b["labels"]:
                if label in have:
                    ridden += 1
                    clips = seat_clip_names(have[label], b["anims"])
                    self.assertTrue(clips, f"{name} {label}: the cyborg seat names a clip")
                    if name not in ca_diet():   # the heap diet keeps what DCVS reads: test_seat_clips_of_every_palette_seat_survive, tests/test_heap_diet.py
                        self.assertEqual(sorted(c for c in clips if c not in lean), [], f"{name} {label}: a clip of the Chief's seat is gone from the lean graph")
            if b["labels"]:
                self.assertGreater(ridden, 0, f"{name}: the palette's vehicles have seats and the Chief rides none of them")

    def test_the_pelican_and_the_lifepod_are_named(self):
        for name in self.maps:
            b = Bake.of(name)
            lean = {r[0] for r in b["lean_rows"]}
            have = self.seats(b)
            paths = [e["name"].tag.path.lower() for e in b["scn"]["vehicle palette"]]
            if any("pelican" in p for p in paths):
                for label in ("p-driver", "p-riderlf", "p-riderrf"):   # the extraction Pelican loads the player into p-riderlf (convert_campaign.py vehicle_load_magic player0)
                    self.assertIn(label, have, f"{name}: the cyborg graph has the Pelican seat {label}")
                    self.assertIn(label, b["labels"], f"{name}: the palette's Pelican names {label}")
                    if name not in ca_diet():
                        self.assertLessEqual(seat_clip_names(have[label], b["anims"]) - lean, set(), f"{name} {label}")
            if any("lifepod" in p for p in paths):
                for label in ("driver lifepod",):
                    self.assertIn(label, have, f"{name}: the cyborg graph has the lifepod seat")
                    if name not in ca_diet():
                        self.assertLessEqual(seat_clip_names(have[label], b["anims"]) - lean, set(), f"{name} {label}")

    def test_the_complete_campaign_has_pelicans_and_lifepods(self):
        missing = [name for name in ALL_MAPS if name not in self.maps]
        if missing:
            self.skipTest("complete campaign corpus needs assets_build/<map>/tags.pak: " + ", ".join(missing))
        pelicans = lifepods = 0
        for name in self.maps:
            b = Bake.of(name)
            paths = [e["name"].tag.path.lower() for e in b["scn"]["vehicle palette"]]
            pelicans += any("pelican" in p for p in paths)
            lifepods += any("lifepod" in p for p in paths)
        self.assertGreaterEqual(pelicans, 4, "a30, a50, b30, b40, c10 and d40 carry a Pelican")
        self.assertGreaterEqual(lifepods, 1, "a30 and b30 carry the lifepod")

    def test_the_cryo_tube_chief_on_every_map(self):
        for name in self.maps:
            b = Bake.of(name)
            lean = {r[0] for r in b["lean_rows"]}
            have = self.seats(b)
            if "ct-driver" not in have or not b["cryo"]:   # F117: the clips are kept only where a cryotube machine exists
                continue
            clips = seat_clip_names(have["ct-driver"], b["anims"])
            self.assertLessEqual(clips - lean, set(), f"{name}: the cryo tube's Chief")
            full = {r[0] for r in b["full_rows"]}
            for wanted in ("CT-driver exit", "CT-driver unarmed idle"):
                if wanted in full:
                    self.assertIn(wanted, lean, name)

    def test_a_cutscene_chief_never_asks_the_body_graph_for_a_clip_it_lost(self):
        """campaign/cinematic_anims.json: the clips of every cinematic actor that wears the cyborg model.  They are baked from the cinematic graphs into the scene's own DCAP
        entry, but a name the whole body graph also has (c40's 'alert unarmed idle%1') must still be in the lean graph: the foot-frame lookup of src/level.c finds a cinematic
        clip in the model's graph by name."""
        import player_body
        for name in self.maps:
            b = Bake.of(name)
            root = ROOT / "assets_build" / name
            tag = player_body.tag_names(root).get(("mode", BODY))
            path = root / "campaign/cinematic_anims.json"
            if tag is None or not path.exists():
                continue
            full = {r[0].lower() for r in b["full_rows"]}
            lean = {r[0].lower() for r in b["lean_rows"]}
            for entry in json.loads(path.read_text(encoding="utf-8")):
                if entry["model"] != tag:
                    continue
                for clip in entry["clips"]:
                    if clip["name"].lower() in full:
                        self.assertIn(clip["name"].lower(), lean, f"{name} scene {entry['scene']}: cinematic clip {clip['name']} is in the whole body graph")

    def test_the_chiefs_cutscene_walk_clips_are_in_his_lean_graph(self):
        """2026-11-05, her boot ("the Chief's walk doesn't play in some cutscenes"): a baked recording_play walks the Chief by clip name on his OWN graph (level.c anim_find on cyborg /
        cyborg_unarmed), and body_keep dropped every move and turn clip (the Chief is never an AI actor), so he stood in his idle: a50 rescue / energy_lift, b30 ledge, b40 extraction,
        c10 x50, d20 captain.  convert_anims.CINE_BODY_CLIPS names them per map; they are in the whole graph and in the lean one."""
        import convert_anims as ca
        self.assertEqual(set(ca.CINE_BODY_CLIPS), {"a50", "b30", "b40", "c10", "d20"})
        self.assertNotIn("a10", ca.CINE_BODY_CLIPS, "a10 is FROZEN: its pak does not change")
        for name in self.maps:
            names = ca.CINE_BODY_CLIPS.get(name, ())
            b = Bake.of(name)
            full = {r[0] for r in b["full_rows"]}
            lean = {r[0] for r in b["lean_rows"]}
            for clip in names:
                self.assertIn(clip, full, f"{name}: {clip} is a clip of the whole Chief graph")
                self.assertIn(clip, lean, f"{name}: {clip} is in the lean Chief graph")
            if names:
                self.assertGreater(len(lean), len({r[0] for r in b["lean_rows"]} - set(names)), name)

    def test_the_cinematic_bake_checks_every_path_against_its_own_graph(self):
        src = (ROOT / "tools/assets/build_cinematics.py").read_text(encoding="utf-8")
        self.assertIn("ca.pak_graph_clips(pak_file)", src)
        self.assertIn("convert_anims.CINE_BODY_CLIPS", src)

    def test_a_placed_dead_body_is_never_the_chief_and_its_pose_survives(self):
        import player_body
        import placed_bodies
        for name in self.maps:
            b = Bake.of(name)
            root = ROOT / "assets_build" / name
            path = root / "campaign/bodies.bin"
            tag = player_body.tag_names(root).get(("mode", BODY))
            if tag is None or not path.exists():
                continue
            raw = path.read_bytes()
            self.assertEqual(raw[:4], b"DCBD")
            count = struct.unpack_from("<I", raw, 4)[0]
            lean = {r[0] for r in b["lean_rows"]}
            for i in range(count):
                _, model, _, _, _, _, _, _, graph, pose = placed_bodies.BODY_ROW.unpack_from(raw, 8 + placed_bodies.BODY_ROW.size * i)
                self.assertNotEqual(model, tag, f"{name}: a placed dead body wears the Chief's model")
                if graph == b["at"]:
                    self.assertIn(pose.split(b"\0")[0].decode("latin-1"), lean, f"{name}: a placed body's custom_animation is a clip of the body graph")


@unittest.skipUnless((ROOT / "assets_build/a10/anims.pak").exists(), "a10 anims.pak not built")
class A10BodyGraphIsLeanButKeepsTheCryoAndLifepodClips(unittest.TestCase):
    """a10 was pinned WHOLE (778,168 B) until 2026-11-01 (F116, scholar PASS): the premise was never a need. The in-level cryo step-out reads exactly two clips of the body graph,
    anim_find "CT-driver exit" and "CT-driver unarmed idle" (level.c cryo block), the tube's own "stand opening" is the cryotube device graph, the lifepod seat's clips are the always-kept
    stand clips, the x30 / bridge scenes play from cinematic_anims.pak, and no literal anim_find name of src/ that exists in the Chief graph is dropped (checked against the real a10 bake).
    So a10's body graph is baked lean like the nine other maps, and these clips must be in it."""

    def test_a10_body_graph_is_lean_with_the_cryo_clips(self):
        import player_body
        anims, data = player_body.read_index(ROOT / "assets_build/a10/anims.pak", b"DCAP")
        found = [k for k in anims if k & 0x80000000]
        sizes = []
        for key in found:
            off, size = anims[key]
            blob = data[off:off + size]
            if blob[:4] != b"DCN2" or len(blob) < 100000:   # a small graph (a prop, a vehicle) is no body
                continue
            names = {r[0] for r in clip_table(blob)}
            if "CT-driver exit" in names:
                sizes.append(size)
                self.assertIn("CT-driver unarmed idle", names)
                self.assertIn("CT-driver exit", names)
        self.assertTrue(sizes, "a10's body graph has the cryo tube clips")
        self.assertLess(max(sizes), 400000, "the lean graph (336 KB), not the whole 778,168 B one")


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


class AnimsStepArguments(unittest.TestCase):
    """build_map.py's anims step (no assets needed): only a FIREFIGHT host's campaign pak takes the safe body trim; a contract map (ANIMS_FF_MAPS)
    keeps the actor trim but its campaign pak stays lean, because firefight mode reads anims_ff.pak (level.c open_anims) for it."""

    def test_only_a_host_campaign_pak_takes_the_safe_body_trim(self):
        import build_map as bm
        for name in bm.FIREFIGHT_HOSTS:
            if name in bm.LEAN_BODY_HOSTS:   # the heap diet: as a contract map, its anims_ff.pak has the walk clips
                self.assertNotIn("--body-trim-safe", bm.steps(name)["anims"], name)
                self.assertIn("--body-trim-safe", bm.steps(name)["anims-ff"], name)
            else:
                self.assertIn("--body-trim-safe", bm.steps(name)["anims"], name)
            self.assertIn("--actor-trim-ff", bm.steps(name)["anims"], name)
        for name in bm.OUTPOST_CONTRACT_MAPS:
            if name in bm.FIREFIGHT_HOSTS:
                continue
            anims = bm.steps(name)["anims"]
            self.assertNotIn("--body-trim-safe", anims, name)
            self.assertIn("--actor-trim-ff", anims, name)
            self.assertIn("--body-trim-safe", bm.steps(name)["anims-ff"], name)   # the whole copy keeps the walk clips
        # a10 is in ANIMS_FF_MAPS, so it gets --actor-trim-ff, a no-op there (convert_anims ACTOR_TRIM_MAPS leaves a10 out); its pak stays byte for byte
        self.assertNotIn("--body-trim-safe", bm.steps("a10")["anims"])


if __name__ == "__main__":
    unittest.main()

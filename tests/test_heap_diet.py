"""The heap diet (tools/assets/convert_anims.py reader_keep, DIET_MAPS): every clip a reader in the port resolves stays, byte for byte, on the lean graph.  docs/EXECUTIVEACTIONS.md.

Resolves the readers on the whole graph here, without reader_keep's code: src/level.c load_anims_graph (idle, move and its directions, stance rows, crouch), the aim overlays of a kept idle,
DCVS (seat_clips, seat_weapons), DCDA, DCFA, DCMC with their chains.  Needs the Xbox map image (HALO_XISO) and assets_build/<map>/tags.pak."""
from pathlib import Path
import json
import re
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
MAPS = ("a30", "b30", "b40")


def available(name):
    if not (ROOT / "assets_build" / name / "tags.pak").exists():
        return False
    try:
        import halotags
        return bool(halotags.config().get("HALO_XISO")) and Path(halotags.config()["HALO_XISO"]).exists()
    except Exception:
        return False


def clip_data(blob):
    import convert_anims as ca
    nodes, count = struct.unpack_from("<HH", blob, 4)
    table = 64 + ((nodes * 2 + 3) & ~3)
    sizes = ca.baked_clip_bytes(blob)
    out = {}
    for i in range(count):
        name, frames, loop, nxt, kind, off, left, right = struct.unpack_from("<32sHHhHIBBxx", blob, table + 48 * i)
        out[name.split(b"\0")[0].decode("latin-1")] = (frames, loop, kind, left, right, blob[off:off + sizes[i]])
    return out


class Graphs:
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
        ca.CRYO_MAP = False
        seats = {(seat["label"] or "").lower() for e in scn["vehicle palette"] for seat in e["name"].tag.node["seats"] if seat["label"]} - {"stand", "crouch"}
        old_labels, used = ca.actor_graph_labels(scn), ca.actor_graph_labels(scn, ca.used_actor_rows(scn))
        rows = []
        for at in sorted(old_labels):
            if at not in pak or by_index[at].path == "characters\\cyborg\\cyborg":
                continue
            _, anims = ca.al.load_antr(pak[at][1])
            node = by_index[at].node
            index, fields, keys = ca.usable_index(anims), ca.clip_fields(pak[at][1]), ca.clip_keys(pak[at][1])
            old = ca.actor_keep(node, anims, fields, keys, index, True, seats, old_labels[at] | {""})
            labels = used.get(at, set()) | {""}
            new = old & ca.reader_keep(node, anims, fields, keys, index, seats, labels, ca.READER_NAMES[name].get(by_index[at].path, ()), False, ca.DIET_CUT.get(name, ()))
            rows.append(dict(path=by_index[at].path, at=at, node=node, anims=anims, index=index, fields=fields, keys=keys, old=old, new=new, labels=labels, body=False))
        at = next(t.index for t in m.tags if t.cls == "antr" and t.path == "characters\\cyborg\\cyborg")
        _, anims = ca.al.load_antr(pak[at][1])
        node = by_index[at].node
        index, fields, keys = ca.usable_index(anims), ca.clip_fields(pak[at][1]), ca.clip_keys(pak[at][1])
        old = ca.body_keep(node, anims, fields, keys, index, True, seats, extra_names=ca.CINE_BODY_CLIPS.get(name, ()))
        new = old & ca.reader_keep(node, anims, fields, keys, index, seats, set(), ca.READER_NAMES[name].get(by_index[at].path, ()), True)
        rows.append(dict(path=by_index[at].path, at=at, node=node, anims=anims, index=index, fields=fields, keys=keys, old=old, new=new, labels=set(), body=True))
        out = cls.cache[name] = dict(ca=ca, m=m, scn=scn, pak=pak, seats=seats, rows=rows)
        return out


def resolved(ca, row, seats):
    """Clip names the readers reach on the whole graph."""
    node, anims, index = row["node"], row["anims"], row["index"]
    names = [a.name for a in anims]
    inv = {new: old for old, new in index.items()}
    out = set()
    def pick(family):
        i = ca.runtime_pick(names, family)
        if i >= 0:
            out.add(names[i])
    def family_of(n):
        return n.split("%")[0]
    def around_idle(idle, crouch=True):
        at = idle.find(" idle")
        if at < 0 or row["body"]:   # the body neither walks nor crouches: body_keep
            return
        for action in ("move-front", "move-back", "move-left", "move-right", "aim-still", "aim-move"):
            pick(idle[:at] + " " + action)
        if crouch:
            pick("crouch" + idle[idle.find(" "):])   # src/anim.c anim_find_in_seat keeps the idle clip's permutation suffix
    _, stances = ca.bake_stances(node, index, airborne=True)
    for label, clips in stances.items():
        if clips[0] >= 0:
            out.add(names[inv[clips[0]]])   # cinematic_stance_idle: any class
        if label in row["labels"]:
            for c in clips:
                if c >= 0:
                    out.add(names[inv[c]])
            if clips[0] >= 0:
                around_idle(names[inv[clips[0]]])
    for n in ca.IDLE_NAMES:
        i = ca.runtime_pick(names, n)
        if i >= 0:
            out.add(names[i])
            around_idle(names[i])
            break
    for seat in node["units"]:
        if (seat["label"] or "").lower() not in seats:
            continue
        clips, _ = ca.seat_clips(seat, index)
        out.update(names[inv[c]] for c in clips.values() if c >= 0)
        armed = ca.seat_weapons(seat, index)
        for c in (armed["armed_idle"], armed["aim"]):
            if c >= 0:
                out.add(names[inv[c]])
        if clips["idle"] >= 0:
            around_idle(names[inv[clips["idle"]]], crouch=False)
    def chain(c):
        seen = set()
        while c is not None and c in index and c not in seen:
            seen.add(c)
            out.add(names[c])
            c = anims[c].next
    for x in node["unit damage"]:
        chain(x["animation"])
    for c in ca.stand_seat(node):
        chain(c)
    fire_blob, rep = ca.bake_fire(node, anims, row["fields"], index)
    if rep["with_clips"]:
        for label, clips in ca.read_fire(fire_blob)["labels"].items():
            if label in row["labels"]:
                for c in clips:
                    if c >= 0:
                        chain(inv[c])
    melee_blob, rep = ca.bake_melee(node, anims, row["fields"], row["keys"], index)
    if rep["with_clips"]:
        for c in ca.read_melee(melee_blob)["labels"].values():   # every label, carried or not: src/gameplay.c melee_def_of names the classes
            if c >= 0:
                chain(inv[c])
    return out


class HeapDiet(unittest.TestCase):
    def each(self, required_file=None):
        ran = 0
        for name in MAPS:
            if available(name) and (required_file is None or (ROOT / "assets_build" / name / required_file).is_file()):
                ran += 1
                yield name, Graphs.of(name)
        if not ran:
            self.skipTest("no built map" + (f" with {required_file}" if required_file else ""))

    def test_lean_is_a_subset_and_shrinks(self):
        for name, g in self.each():
            for row in g["rows"]:
                self.assertTrue(row["new"] <= row["old"], row["path"])
            self.assertLess(sum(len(r["new"]) for r in g["rows"]), sum(len(r["old"]) for r in g["rows"]), name)

    def test_every_reader_resolves_to_a_kept_clip(self):
        for name, g in self.each():
            for row in g["rows"]:
                names = [a.name for a in row["anims"]]
                kept = {names[i] for i in row["new"]}
                was = {names[i] for i in row["old"]}
                lost = sorted((resolved(g["ca"], row, g["seats"]) & was) - kept)
                self.assertEqual(lost, [], f"{name} {row['path']}")

    def test_clips_the_source_names_stay(self):
        """The clip names src/ passes anim_find, read from the source, and the melee clips gameplay.c's melee_def_t rows are timed from: what the graph had, the lean graph has.
        anim_find_idle's list stays convert_anims.IDLE_NAMES (it takes the first of them a graph has: resolved() walks that one)."""
        src = "".join(p.read_text(encoding="utf-8", errors="replace") for p in sorted((ROOT / "src").glob("*.[ch]")))
        named = set(re.findall(r'\banim_find\([^,()]*(?:\([^()]*\))?[^,()]*,\s*"([^"]+)"\)', src))
        self.assertIn("stand rifle throw-grenade", named)
        block = re.search(r"int anim_find_idle\(.*?NULL \}", (ROOT / "src/anim.c").read_text(encoding="utf-8", errors="replace"), re.S)
        melee = {"characters\\elite\\elite": ("stand pistol melee", "stand sword melee%0", "stand sword melee%1"), "characters\\hunter\\hunter": ("stand unarmed melee",)}
        for name, g in self.each():
            self.assertEqual(list(g["ca"].IDLE_NAMES), re.findall(r'"([^"]+)"', block[0]))
            for row in g["rows"]:
                names = [a.name for a in row["anims"]]
                kept = {names[i] for i in row["new"]}
                was = {names[i] for i in row["old"]}
                lost = sorted((named & was) - kept)
                self.assertEqual(lost, [], f"{name} {row['path']}")
                for clip in melee.get(row["path"], ()):
                    self.assertIn(clip, kept, f"{name} {row['path']}")

    def test_clips_are_byte_identical(self):
        for name, g in self.each():
            for row in g["rows"][:3]:
                whole, _, _ = g["ca"].bake_graph(g["pak"][row["at"]][1], tag_flag_clips={g["ca"].mouth_source_clip(row["node"])})
                lean, _, _ = g["ca"].bake_graph(g["pak"][row["at"]][1], tag_flag_clips={g["ca"].mouth_source_clip(row["node"])}, keep=row["new"])
                a, b = clip_data(whole), clip_data(lean)
                for clip, data in b.items():
                    self.assertEqual(data, a[clip], f"{name} {row['path']} {clip}")

    def test_held_ai_actions_stay(self):
        """F-PARITY-EVADE: Lead holds them in the pak: dive, evade, surprise and the like of the old set are all still there."""
        for name, g in self.each():
            for row in g["rows"]:
                names = [a.name for a in row["anims"]]
                for i in row["old"] - row["new"]:
                    if not any(c in names[i] for c in g["ca"].DIET_CUT.get(name, ())):
                        self.assertFalse(any(a in names[i] for a in g["ca"].HELD_ACTIONS), f"{name} {row['path']} {names[i]}")

    def test_every_row_the_package_places_is_a_used_row(self):
        import convert_campaign as cc
        for name, g in self.each("campaign/inventory.json"):
            scn = g["m"].find("scnr")[0].node
            used = g["ca"].used_actor_rows(scn)
            self.assertNotIn(-1, used, name)
            inv = json.loads((ROOT / "assets_build" / name / "campaign/inventory.json").read_text())
            for enc in inv["encounters"]:
                for squad in enc["squads"]:
                    if not squad["starting locations"]:
                        continue
                    for k in range(max(cc.squad_difficulty_counts(squad))):
                        location = cc.squad_location_row(squad, k)
                        row = location["actor type"] if location["actor type"] >= 0 else squad["actor type"]
                        if row >= 0:
                            self.assertIn(row, used, f"{name} {enc['name']}/{squad['name']} {k}")

    def test_reader_names_cover_the_recorded_paths_and_poses(self):
        for name, g in self.each():
            named = {n for row in g["ca"].READER_NAMES[name].values() for n in row}
            camp = ROOT / "assets_build" / name / "campaign"
            paths = camp / "cinematic_paths.bin"
            if paths.exists():
                found = re.findall(rb"[A-Za-z_-][A-Za-z0-9_ -]+ (?:idle|move-front|move-back|move-left|move-right|turn-left|turn-right)(?:%\d+)?", paths.read_bytes())
                self.assertEqual({x.decode() for x in found} - named, set(), name)
            custom = camp / "customanim.bin"
            if custom.exists():   # DCCN: the names level.c custom_anim_load finds in an actor's own graph; a name no graph had is a sound class or a permutation
                d = custom.read_bytes()
                for i in range(struct.unpack_from("<I", d, 4)[0]):
                    clip = d[8 + 32 * i:8 + 32 * i + 32].split(b"\0")[0].decode("latin-1")
                    for row in g["rows"]:
                        names = [a.name for a in row["anims"]]
                        if clip in {names[j] for j in row["old"]}:
                            self.assertIn(clip, {names[j] for j in row["new"]}, f"{name} {row['path']}")
            bodies = camp / "bodies.bin"
            if bodies.exists():
                d = bodies.read_bytes()
                for i in range(struct.unpack_from("<I", d, 4)[0]):
                    pose = d[8 + 60 * i + 36:8 + 60 * i + 60].split(b"\0")[0].decode("latin-1")
                    if pose:
                        graph = struct.unpack_from("<I", d, 8 + 60 * i + 32)[0]
                        for row in g["rows"]:
                            if row["at"] == graph:
                                names = [a.name for a in row["anims"]]
                                if pose in {names[j] for j in row["old"]}:
                                    self.assertIn(pose, {names[j] for j in row["new"]}, f"{name} {row['path']}")


if __name__ == "__main__":
    unittest.main()

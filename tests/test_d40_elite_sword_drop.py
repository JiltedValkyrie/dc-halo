"""F-D40-ELITE-SWORD-DROP (#35 d40b heap, Lead ruling 2026-11-07): tools/assets/convert_anims.py MAP_CLASS_CUT / class_cut drop the elite graph's `sword` weapon class from the d40 campaign pak.

d40's elite_special carries the plasma rifle (label pr) and the needler (label ne): class `pistol`.  Nothing carries the energy sword (label fb, class `sword`), so its 30 clips (185.6 KB of
the 562 KB graph) are dead weight on every d40 BSP that loads the elite (bsp 1, 2, 3).  OpenCE: an actor's weapon is made once from its variant (ai/actors.c:2440-2457, major upgrade picks a
variant before the unit exists: :2695-2705), the player alone picks weapons up (game/players.c:3820), so an actor never changes class.  anims_ff.pak (FIREFIGHT, any bot any weapon) keeps the whole
graph (build_map.py anims-ff: --no-actor-trim).  Source pins always; the graph checks need the Xbox map image (HALO_XISO) and assets_build/d40/tags.pak."""
from pathlib import Path
import re
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
ELITE = "characters\\elite\\elite"
CONVERT = (ROOT / "tools/assets/convert_anims.py").read_text(encoding="utf-8")
BUILD_MAP = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")


from tests import invader_defs   # the invader schema: a named skip before the first reader (a KeyError without the definitions)
INVADER = invader_defs.present()
def available(name):
    if not (ROOT / "assets_build" / name / "tags.pak").exists():
        return False
    try:
        import halotags
        return bool(halotags.config().get("HALO_XISO")) and Path(halotags.config()["HALO_XISO"]).exists()
    except Exception:
        return False


@unittest.skipUnless(INVADER, invader_defs.REASON)
class SourcePins(unittest.TestCase):
    def test_only_d40_elite_sword_classes_are_cut(self):
        import convert_anims as ca
        self.assertEqual(ca.MAP_CLASS_CUT, {"d40": {ELITE: ("stand sword ", "crouch sword ", "alert sword ")}})

    def test_the_cut_runs_on_the_actor_trim_only(self):
        guard = next(l for l in CONVERT.splitlines() if "in MAP_CLASS_CUT.get(name" in l)
        self.assertIn('"--no-actor-trim" not in argv', guard)
        self.assertIn("keep_of[at] = class_cut(", CONVERT[CONVERT.index(guard):CONVERT.index(guard) + 700])

    def test_firefight_keeps_the_whole_graph(self):
        line = next(l for l in BUILD_MAP.splitlines() if '"anims-ff"]' in l and "convert_anims.py" in l)
        self.assertIn('"--no-actor-trim"', line)
        self.assertIn('"--out-name", "anims_ff.pak"', line)


@unittest.skipUnless(available("d40"), "the Xbox map image or assets_build/d40/tags.pak is missing")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class D40Graph(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import convert_anims as ca
        import halotags as ht
        from convert_collision import read_pak
        cls.ca = ca
        m = ht.load_map("d40")
        cls.scn = m.find("scnr")[0].node
        by_index = {t.index: t for t in m.tags}
        pak = read_pak(ROOT / "assets_build" / "d40")
        cls.at = next(i for i, t in by_index.items() if t.path == ELITE and t.cls == "antr")
        cls.node = by_index[cls.at].node
        cls.anims = ca.al.load_antr(pak[cls.at][1])[1]
        cls.names = [a.name for a in cls.anims]
        cls.index = ca.usable_index(cls.anims)
        cls.fields, cls.keys = ca.clip_fields(pak[cls.at][1]), ca.clip_keys(pak[cls.at][1])
        cls.seats = {(seat["label"] or "").lower() for e in cls.scn["vehicle palette"] for seat in e["name"].tag.node["seats"] if seat["label"]} - {"stand", "crouch"}
        cls.labels = ca.actor_graph_labels(cls.scn)[cls.at] | {""}
        ca.CRYO_MAP = False
        cls.before = ca.actor_keep(cls.node, cls.anims, cls.fields, cls.keys, cls.index, True, cls.seats, cls.labels)
        cls.after = ca.class_cut(cls.node, cls.anims, cls.index, cls.before, cls.seats, ca.MAP_CLASS_CUT["d40"][ELITE])

    def swords(self, keep):
        return {c for c in keep if self.names[c].lower().startswith(self.ca.MAP_CLASS_CUT["d40"][ELITE])}

    def test_the_elite_of_d40_carries_pistol_class_weapons_only(self):
        self.assertEqual(self.labels - {""}, {"pr", "ne"})   # every actv of the d40 palette on this graph: plasma rifle, needler
        _, rows = self.ca.bake_stances(self.node, self.index, airborne=True)
        inv = {new: old for old, new in self.index.items()}
        for label in self.labels - {""}:
            clips = [inv[c] for c in rows[label] if c >= 0]
            self.assertTrue(clips, label)
            for c in clips:
                self.assertTrue(self.names[c].startswith("stand pistol "), (label, self.names[c]))   # the class of every carried label is `pistol`

    def test_the_cut_removes_the_sword_class_and_nothing_else(self):
        self.assertEqual(len(self.swords(self.before)), 30)
        self.assertEqual(self.swords(self.after), set())
        self.assertEqual(self.before - self.after, self.swords(self.before))

    def test_every_reader_of_a_specops_still_resolves(self):
        ca, inv = self.ca, {new: old for old, new in self.index.items()}
        keep = self.after
        _, rows = ca.bake_stances(self.node, self.index, airborne=True)
        for label in self.labels - {""}:   # stance row: idle, move, airborne
            for c in rows[label]:
                if c >= 0:
                    self.assertIn(inv[c], keep, (label, self.names[inv[c]]))
        fire = ca.read_fire(ca.bake_fire(self.node, self.anims, self.fields, self.index)[0])["labels"]
        for label, clips in fire.items():   # DCFA overlays
            if label in self.labels:
                for c in clips:
                    if c >= 0:
                        self.assertIn(inv[c], keep, (label, self.names[inv[c]]))
        melee = ca.read_melee(ca.bake_melee(self.node, self.anims, self.fields, self.keys, self.index)[0])["labels"]
        for label in self.labels - {""}:   # DCMC melee attack
            self.assertIn(label, melee)
            self.assertIn(inv[melee[label]], keep)
        for name in ("stand pistol idle%0", "stand pistol move-front", "stand pistol move-back", "stand pistol move-left", "stand pistol move-right",
                     "crouch pistol idle", "crouch pistol move-front", "alert pistol idle", "alert pistol move-front", "stand pistol melee"):
            self.assertIn(self.names.index(name), keep, name)

    def test_the_damage_table_and_the_riders_are_untouched(self):
        ca, inv = self.ca, {new: old for old, new in self.index.items()}
        heads = {x["animation"] for x in self.node["unit damage"] if x["animation"] is not None} | set(ca.stand_seat(self.node))
        for h in heads:
            if h is not None and h in self.index:
                self.assertIn(h, self.after, self.names[h])
        for seat in self.node["units"]:
            if (seat["label"] or "").lower() not in self.seats:
                continue
            clips, _ = ca.seat_clips(seat, self.index)
            weapons = ca.seat_weapons(seat, self.index)
            for c in list(clips.values()) + [weapons["armed_idle"], weapons["aim"]]:
                if c >= 0:
                    self.assertIn(inv[c], self.after, (seat["label"], self.names[inv[c]]))

    def test_no_kept_clip_chains_into_a_cut_one(self):
        for c in self.after:
            nxt = self.anims[c].next
            if nxt is not None and nxt in self.index:
                self.assertIn(nxt, self.after, (self.names[c], self.names[nxt]))

    def test_no_d40_cinematic_data_names_a_sword_clip(self):
        for f in ("cinematic_paths.bin", "cinematic_vpaths.bin", "bodies.bin", "customanim.bin"):
            p = ROOT / "assets_build" / "d40" / "campaign" / f
            if p.exists():
                self.assertNotIn(b"sword", p.read_bytes().lower(), f)


if __name__ == "__main__":
    unittest.main()

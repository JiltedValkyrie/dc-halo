"""Story walk (Junior, QA): tools/story_walk.py finds a dormant beat nobody wakes and a dangling wake, and every baked campaign map is clean."""
import copy
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import story_walk as sw

NIL = 0xFFFFFFFF


def call(datum, nxt, name_datum, name):
    """A list node (child = the function symbol) and its symbol node."""
    return [{"datum": datum, "type_id": 4, "child": name_datum, "next": nxt}, {"datum": name_datum, "type_id": 2, "text": name, "next": NIL}]


def tiny():
    """startup `boot` wakes dormant `beat_a`; dormant `orphan` is woken by nobody; static `help` is called by nobody."""
    nodes, exprs = [], []
    # boot: (wake beat_a)   datum 100 list -> 101 symbol wake -> 102 arg(script #1)
    nodes += [{"datum": 100, "type_id": 4, "child": 101, "next": NIL}, {"datum": 101, "type_id": 2, "text": "wake", "next": 102},
              {"datum": 102, "type_id": 10, "data": 0xFFFF0001, "next": NIL}]
    exprs.append({"category": "script", "index": 0, "root": 100, "name": "boot", "calls": [], "script_references": []})
    for i, (name, root) in enumerate((("beat_a", 200), ("orphan", 300), ("help", 400)), 1):
        nodes.append({"datum": root, "type_id": 4, "child": root + 1, "next": NIL})
        nodes.append({"datum": root + 1, "type_id": 2, "text": "sleep", "next": NIL})
        exprs.append({"category": "script", "index": i, "root": root, "name": name, "calls": [], "script_references": []})
    scripts = {"nodes": nodes, "expressions": exprs, "automatic_entrypoints": []}
    slice_ = {"scripts": [{"name": "boot", "type": "startup"}, {"name": "beat_a", "type": "dormant"}, {"name": "orphan", "type": "dormant"}, {"name": "help", "type": "static"}]}
    return scripts, slice_


class Synthetic(unittest.TestCase):
    def test_finds_the_orphan_and_the_uncalled_helper(self):
        res = sw.analyse(*tiny())
        self.assertEqual(["orphan"], res["unwoken"])
        self.assertEqual(["help"], res["uncalled"])
        self.assertEqual([], res["missing"])
        self.assertEqual({"boot": ["beat_a"]}, res["wakes"])

    def test_a_call_through_script_references_wakes_nothing_but_reaches(self):
        scripts, slice_ = tiny()
        scripts["expressions"][0]["script_references"] = [2]    # boot calls orphan
        self.assertEqual([], sw.analyse(scripts, slice_)["unwoken"])

    def test_a_dangling_wake_is_reported(self):
        scripts, slice_ = tiny()
        scripts["nodes"][2]["data"] = 0xFFFF0063                # script #99 does not exist
        res = sw.analyse(scripts, slice_)
        self.assertEqual(["boot -> script #99"], res["missing"])
        self.assertIn("beat_a", res["unwoken"])

    def test_wake_chain_is_followed(self):
        scripts, slice_ = tiny()
        # beat_a (datum 200) wakes orphan: (wake orphan)
        scripts["nodes"] += [{"datum": 210, "type_id": 2, "text": "wake", "next": 211}, {"datum": 211, "type_id": 10, "data": 0xFFFF0002, "next": NIL}]
        scripts["nodes"][3]["child"] = 210                      # replace beat_a's sleep with the wake list
        self.assertEqual([], sw.analyse(scripts, slice_)["unwoken"])


class RealMaps(unittest.TestCase):
    def test_every_baked_map_has_no_unwoken_beat_and_no_dangling_wake(self):
        base = ROOT / "assets_build"
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import mp_maps
        mp = set(mp_maps.MP_MAPS)   # a multiplayer map has campaign/scripts.json too (an empty slice) but no story: not a campaign map
        maps = [p.name for p in base.iterdir() if p.name not in mp and (p / "campaign" / "scripts.json").exists()] if base.exists() else []
        if not maps:
            self.skipTest("no baked campaign (assets_build/*/campaign/scripts.json)")
        for name in maps:
            res = sw.analyse(*sw.load(name))
            self.assertGreater(sum(len(v) for v in res["wakes"].values()), 0, f"{name}: no wake edge decoded, the reader is broken")
            self.assertEqual([], res["unwoken"], f"{name}: dormant script nobody wakes")
            self.assertEqual([], res["missing"], f"{name}: wake of a script the map lacks")


if __name__ == "__main__":
    unittest.main()

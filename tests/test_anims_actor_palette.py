"""Animation graphs of the units the scenario ACTOR palette spawns (convert_anims.py actor_palette_bipeds).
OpenCE: actv `unit` -> bipd (actors/actor_definitions.c; units/units.c unit_new takes the bipd's model + animation graph).
b30 spawns jackals and hunters that exist only through the actor palette, so their graphs must be baked (DCAR model map, DCN2, DCDA)."""
import json
import struct
import sys
import unittest
from types import SimpleNamespace as NS
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
from tests import invader_defs   # the invader schema: a named skip before the first reader (a KeyError without the definitions)
INVADER = invader_defs.present()
if INVADER:
    import convert_anims as ca   # noqa: E402
else:
    ca = None


class N(dict):
    """halotags-like node and tag in one: .tag is itself, .node is itself"""
    def __getattr__(self, k):
        try:
            return self[k]
        except KeyError:
            raise AttributeError(k)

    @property
    def tag(self):
        return self

    @property
    def node(self):
        return self


CINEMATIC_GRAPH = "cinematics\\animations\\chief\\x30\\x30"


def bipd(index, path, model=True, graph_nodes=3, graph=True, cinematic=False):
    g = N(index=index + 1000, cls="antr", node=None, path=CINEMATIC_GRAPH if cinematic else path) if graph else None
    if g is not None:
        g["nodes"] = [0] * graph_nodes
    return N(index=index, path=path, cls="bipd", **{"model": N(index=index + 500) if model else None, "animation graph": g})


def scn(*units):
    return {"actor palette": [{"reference": NS(tag=NS(node={"unit": u})) if u is not None else None} for u in units]}


@unittest.skipUnless(INVADER, invader_defs.REASON)
class ActorPalette(unittest.TestCase):
    def test_wounded_shared_mesh_keeps_armored_marine_graph(self):
        marine, wounded = bipd(1, "marine_armored"), bipd(2, "sitting_1")
        wounded["model"] = marine["model"]
        s = {"biped palette": [{"name": t} for t in (marine, wounded)]}
        self.assertEqual(ca.placed_biped_graphs(s), {501: 1001})

    def test_cinematic_graph_replaces_a_real_default_on_the_same_mesh(self):
        # a10: cyborg_unarmed (graph 1393) first, the cinematic cyborg (graph 1911) after: the DCAR of the model names 1911
        cyborg, cine = bipd(1, "cyborg_unarmed"), bipd(2, "cyborg_cinematic", cinematic=True)
        cine["model"] = cyborg["model"]
        s = {"biped palette": [{"name": t} for t in (cyborg, cine)]}
        self.assertEqual(ca.placed_biped_graphs(s), {501: 1002})

    def test_real_graph_replaces_a_cinematic_default_on_the_same_mesh(self):
        # c10: the cinematic marine_suicidal graph first, the marine (real graph) after: last-wins, the marine graph stays the default
        suicidal, marine = bipd(1, "marine_suicidal", cinematic=True), bipd(2, "marine")
        marine["model"] = suicidal["model"]
        s = {"biped palette": [{"name": t} for t in (suicidal, marine)]}
        self.assertEqual(ca.placed_biped_graphs(s), {501: 1002})

    def test_collects_in_order_without_duplicates(self):
        j, h = bipd(1, "characters\\jackal\\jackal"), bipd(2, "characters\\hunter\\hunter")
        self.assertEqual([t.path for t in ca.actor_palette_bipeds(scn(j, h, j, None))], [j.path, h.path])

    def test_skips_no_model_no_graph_empty_graph_and_non_bipd(self):
        veh = bipd(5, "vehicles\\warthog")
        veh["cls"] = "vehi"
        units = [bipd(1, "a", model=False), bipd(2, "b", graph=False), bipd(3, "engineer", graph_nodes=0), veh]
        self.assertEqual(ca.actor_palette_bipeds(scn(*units)), [])

    def test_empty_reference_unit(self):
        self.assertEqual(ca.actor_palette_bipeds({"actor palette": [{"reference": NS(tag=NS(node={"unit": None}))}]}), [])


def rows(pak):
    data = pak.read_bytes()
    assert data[:4] == b"DCAP"
    return {struct.unpack_from("<I", data, 8 + 12 * i)[0] for i in range(struct.unpack_from("<I", data, 4)[0])}


@unittest.skipUnless((ROOT / "assets_build/a30/anims.json").exists(), "a30 anims not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class A30Baked(unittest.TestCase):
    def test_armored_marines_keep_normal_graph_and_walk(self):
        rep = json.loads((ROOT / "assets_build/a30/anims.json").read_text())
        normal = rep["graph characters\\marine\\marine"]["antr_tag"]
        self.assertEqual(rep["characters\\marine_armored\\marine_armored"]["antr_tag"], normal)
        stances = rep["stances characters\\marine\\marine"]
        self.assertGreaterEqual(stances["ar"][1], 0)
        self.assertGreaterEqual(stances["unarmed"][1], 0)


@unittest.skipUnless((ROOT / "assets_build/b30/anims.json").exists(), "b30 anims not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class B30Baked(unittest.TestCase):
    def test_jackal_and_hunter_have_graph_map_and_damage(self):
        rep = json.loads((ROOT / "assets_build/b30/anims.json").read_text())
        keys = rows(ROOT / "assets_build/b30/anims.pak")
        for unit in ("jackal", "hunter"):
            path = f"characters\\{unit}\\{unit}"
            self.assertIn(f"graph {path}", rep)
            self.assertIn(f"damage {path}", rep)
            self.assertEqual(rep[path]["unmapped_nodes"], 0)
            at, mt = rep[path]["antr_tag"], rep[path]["model_tag"]
            for key in (ca.GRAPH_KEY | at, mt, ca.DAMAGE_KEY | at, ca.STANCE_KEY | at):
                self.assertIn(key, keys)
        self.assertNotIn("graph characters\\engineer\\engineer", rep)   # empty graph: nothing to map


if __name__ == "__main__":
    unittest.main()

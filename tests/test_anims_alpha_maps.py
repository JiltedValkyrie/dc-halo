"""a30 and a50 animation graphs of the units the ACTOR palette spawns (convert_anims.py actor_palette_bipeds) and what they cost per BSP.

OpenCE: actors/actor_definitions.c actv `unit` -> bipd; units/units.c unit_new takes the bipd's model + animation graph. An encounter squad names an
actor palette entry, so a jackal (a30, a50), the a30 crewman and the a50 elite special reach the map only through the palette; before the actor
palette pass their models had no DCAR row and drew in the bind pose.

Residency (src/level.c): level_view loads one BSP and unload_assets() frees every model and graph at its end, so the cost is per BSP
(tools/assets/campaign_floor.py).  The floor ceiling below is a tripwire chosen from the built maps (a50_hangar 9.82 MiB), not a measured runtime
limit: HYPOTHESIS until a VERBOSE PEAK reading on the console."""
import json
import re
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import campaign_floor as cf  # noqa: E402
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import convert_anims as ca   # noqa: E402
else:
    ca = None

FLOOR_CEILING = int(11.0 * 1048576)   # tripwire (10 -> 10.5 MiB 2026-10-20: hero-tier cyborg +0.19 MiB per BSP; 10.5 -> 11 MiB 2026-10-21: the Chief and every vehicle as Halo's own LODs, all tiers resident: b40_a 10.82, a50_hangar 10.55 MiB), see the module docstring
MAX_GRAPHS = int(re.search(r"#define MAX_GRAPHS (\d+)", (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")).group(1))


def keys(path):
    data = path.read_bytes()
    assert data[:4] == b"DCAP"
    return {struct.unpack_from("<I", data, 8 + 12 * i)[0] for i in range(struct.unpack_from("<I", data, 4)[0])}


def built(name):
    root = ROOT / "assets_build" / name
    return all((root / f).exists() for f in ("anims.pak", "anims.json", "models.pak", "campaign/runtime_audit.json", "bsp/bsp_index.json"))


class AlphaMapAnims:
    name = ""
    units = ()   # (unit leaf, model tag expected to be animated) the actor palette adds on this map

    @classmethod
    def setUpClass(cls):
        cls.root = ROOT / "assets_build" / cls.name
        cls.keys = keys(cls.root / "anims.pak")
        cls.report = json.loads((cls.root / "anims.json").read_text())
        cls.audit = json.loads((cls.root / "campaign/runtime_audit.json").read_text())

    def test_every_spawned_model_has_a_rig_map_and_its_graph(self):
        rows = {}
        for s in self.audit["spawns"]:
            rows.setdefault(s["model"], s["unit"])
        missing = sorted(unit for model, unit in rows.items() if model not in self.keys)
        self.assertEqual([], missing, "spawned models with no DCAR row (drawn in the bind pose)")
        data = (self.root / "anims.pak").read_bytes()
        table = {struct.unpack_from("<III", data, 8 + 12 * i)[0]: struct.unpack_from("<III", data, 8 + 12 * i)[1:] for i in range(len(self.keys))}
        for model in rows:
            offset, size = table[model]
            self.assertEqual(b"DCAR", data[offset:offset + 4])
            graph, = struct.unpack_from("<I", data, offset + 4)
            self.assertIn(ca.GRAPH_KEY | graph, self.keys, f"model {model}")

    def test_actor_palette_units_are_baked_with_no_unmapped_node(self):
        for unit in self.units:
            path = f"characters\\{unit}"
            row = self.report[path]
            self.assertEqual(0, row["unmapped_nodes"], path)
            self.assertIn(row["model_tag"], self.keys, path)

    def test_jackal_graph_rows(self):
        rep = self.report["graph characters\\jackal\\jackal"]
        at = rep["antr_tag"]
        for key in (ca.GRAPH_KEY | at, ca.DAMAGE_KEY | at, ca.STANCE_KEY | at, ca.FIRE_KEY | at):
            self.assertIn(key, self.keys, hex(key))

    def test_graphs_per_bsp_fit_the_loader(self):
        for bsp, a in cf.floors(self.name).items():
            self.assertLessEqual(a["graphs"], MAX_GRAPHS - 8, f"{bsp}: level.c MAX_GRAPHS {MAX_GRAPHS}, keep room for the vehicle / machine graphs a script adds")

    def test_asset_floor_tripwire(self):
        for bsp, a in cf.floors(self.name).items():
            self.assertLessEqual(a["floor"], FLOOR_CEILING, f"{bsp}: {a['floor'] / 1048576:.2f} MiB")
            self.assertGreater(a["anim_bytes"], 0)


@unittest.skipUnless(built("a30"), "a30 not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class A30(AlphaMapAnims, unittest.TestCase):
    name = "a30"
    units = ("jackal\\jackal", "crewman\\crewman")


@unittest.skipUnless(built("a50"), "a50 not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class A50(AlphaMapAnims, unittest.TestCase):
    name = "a50"
    units = ("jackal\\jackal", "hunter\\hunter", "elite\\elite_special\\elite_special")


@unittest.skipUnless(built("b40"), "b40 not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class B40(AlphaMapAnims, unittest.TestCase):
    name = "b40"   # work item L1: worst BSP b40_a 10.15 MiB (floor tool), under the shared tripwire
    units = ("jackal\jackal", "hunter\hunter", "elite\elite_special\elite_special")


@unittest.skipUnless(built("c40"), "c40 not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class C40(AlphaMapAnims, unittest.TestCase):
    name = "c40"   # disc 2 bring-up: the Flood forms, sentinels and the covenant; the floor tool's worst BSP is checked against the shared tripwire
    units = ("jackal\\jackal", "hunter\\hunter", "flood_infection\\flood_infection", "floodcarrier\\floodcarrier", "floodcombat elite\\floodcombat elite",
             "floodcombat_human\\floodcombat_human")


@unittest.skipUnless(built("d20"), "d20 not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class D20(AlphaMapAnims, unittest.TestCase):
    name = "d20"   # disc 2 bring-up: worst BSP d20_hangar 10.87 MiB (floor tool), 0.13 MiB under the shared tripwire
    units = ("jackal\\jackal", "hunter\\hunter", "flood_infection\\flood_infection", "floodcarrier\\floodcarrier", "floodcombat elite\\floodcombat elite",
             "floodcombat_human\\floodcombat_human", "elite\\elite_special\\elite_special")


@unittest.skipUnless(built("c10"), "c10 not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class C10(AlphaMapAnims, unittest.TestCase):
    name = "c10"   # disc 2 bring-up (spawn tables sized at load): worst BSP c10_interiord 9.53 MiB (floor tool)
    units = ("jackal\\jackal", "flood_infection\\flood_infection", "floodcombat elite\\floodcombat elite", "floodcombat_human\\floodcombat_human", "monitor\\monitor",
             "sentinel\\sentinel", "marine\\marine")


class NoJackal:
    def test_jackal_graph_rows(self):   # no jackal on this map: no graph of one to check
        self.assertNotIn("graph characters\\jackal\\jackal", self.report)


@unittest.skipUnless(built("c20"), "c20 not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class C20(NoJackal, AlphaMapAnims, unittest.TestCase):
    name = "c20"   # disc 2 bring-up: worst BSP c20_3 9.12 MiB (floor tool)
    units = ("flood_infection\\flood_infection", "floodcarrier\\floodcarrier", "floodcombat elite\\floodcombat elite", "floodcombat_human\\floodcombat_human", "monitor\\monitor",
             "sentinel\\sentinel")


@unittest.skipUnless(built("d40"), "d40 not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class D40(NoJackal, AlphaMapAnims, unittest.TestCase):
    name = "d40"   # disc 2 bring-up: worst BSP d40b 10.37 MiB (floor tool)
    units = ("hunter\\hunter", "flood_infection\\flood_infection", "floodcarrier\\floodcarrier", "floodcombat elite\\floodcombat elite", "floodcombat_human\\floodcombat_human",
             "elite\\elite_special\\elite_special", "sentinel\\sentinel")


@unittest.skipUnless(INVADER, invader_defs.REASON)
class FloorHelper(unittest.TestCase):
    def test_graph_keys_of_follows_the_rig_map(self):
        import io
        rig = b"DCAR" + struct.pack("<I", 7) + b"\0" * 4
        anims = {5: (0, 12), ca.GRAPH_KEY | 7: (12, 4)}
        stream = io.BytesIO(rig + b"abcd")
        self.assertEqual({ca.GRAPH_KEY | 7: [5]}, cf.graph_keys_of({5, 99}, anims, stream))
        with self.assertRaises(ValueError):
            cf.graph_keys_of({5}, {5: (0, 12)}, io.BytesIO(rig))


if __name__ == "__main__":
    unittest.main()

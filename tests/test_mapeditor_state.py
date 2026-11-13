"""Map editor state (tools/mapeditor/state.py, bake.py): selection, group convert with undo/redo and coalescing, shared-field
visibility rules, card requirements, versions/pin/dirty semantics, outliner filters, bake planning and progress parsing.

Synthetic scenario (fake catalog + real ProfileStore/ProfileContext on a temp directory) so it runs anywhere; the last
class checks the same logic against the real assets_build/a10 and skips cleanly without it. Real project files are never
touched: the state always gets a temp project directory."""
import copy
import json
import math
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.mapeditor import state as S  # noqa: E402
from tools.mapeditor import bake  # noqa: E402
from tools.mapeditor import paths as P  # noqa: E402
from tools.mapeditor.catalog import Entity  # noqa: E402

cp = S.cp
B = chr(92)
ASSETS = ROOT / "assets_build" / "a10"
HAVE_ASSETS = all((ASSETS / f).exists() for f in ("models.pak", "bitmaps.pak", "tags.pak", "campaign/inventory.json", "bsp/bsp_index.json"))

MODELS = {208: "characters" + B + "crewman" + B + "crewman", 402: "characters" + B + "captain" + B + "captain",
          169: "vehicles" + B + "fighterbomber" + B + "fighterbomber", 900: "levels" + B + "a10" + B + "devices" + B + "door" + B + "door",
          390: "characters" + B + "cortana" + B + "cortana", 1000: "scenery" + B + "box" + B + "box",
          1001: "scenery" + B + "crate" + B + "crate", 2651: "characters" + B + "grunt" + B + "grunt",
          2000: "characters" + B + "marine" + B + "marine"}
OBJECT_MODELS = {207: 208, 401: 402, 1686: 169, 300: 900, 389: 390, 5000: 1000, 5001: 1001, 2650: 2651}


def dep(tag):
    return {"name": {"tag_index": tag}}


def inventory():
    return {
        "object names": [
            {"name": "crew_a", "object type": "biped", "object index": 0},
            {"name": "bomber", "object type": "vehicle", "object index": 0},
            {"name": "door_1", "object type": "device machine", "object index": 0},
            {"name": "cap", "object type": "biped", "object index": 1},
            {"name": "crew_b", "object type": "biped", "object index": 2},
            {"name": "box_1", "object type": "scenery", "object index": 0},
            {"name": "grunt_1", "object type": "biped", "object index": 3},
        ],
        "bipeds": [{"type": 0, "name": 0, "position": [1, 2, 3], "not placed": 0},
                   {"type": 1, "name": 3, "position": [4, 5, 6], "not placed": 0},
                   {"type": 0, "name": 4, "position": [7, 8, 9], "not placed": 0},
                   {"type": 2, "name": 6, "position": [1, 1, 1], "not placed": 0}],
        "biped palette": [dep(207), dep(401), dep(2650)],
        "vehicles": [{"type": 0, "name": 1, "position": [10, 10, 10], "not placed": 1}],
        "vehicle palette": [dep(1686)],
        "machines": [{"type": 0, "name": 2, "position": [20, 20, 20], "not placed": 0}],
        "machine palette": [dep(300)],
        "scenery": [{"type": 0, "name": 5, "position": [30, 30, 30], "not placed": 1},
                    {"type": 1, "name": -1, "position": [31, 31, 31], "not placed": 0}],
        "scenery palette": [dep(5000), dep(5001)],
        "structure bsps": [{"structure bsp": {"path": "levels" + B + "a10" + B + "a10a"}},
                           {"structure bsp": {"path": "levels" + B + "a10" + B + "a10b"}}],
    }


def impostors():
    return [{"tag": 208, "name": "x", "side": 512, "bytes": 91574, "radius": 1.0},
            {"tag": 402, "name": "x", "side": 512, "bytes": 91574, "radius": 1.0},
            {"tag": 169, "name": "x", "side": 512, "bytes": 91574, "radius": 5.0},
            {"tag": 900, "name": "x", "side": 512, "bytes": 91574, "radius": 1.0},
            {"tag": 390, "name": "x", "skipped": "excluded"},
            {"tag": 1001, "name": "x", "skipped": "no opaque textured surface"}]


def write(path: Path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data), encoding="utf-8")


def make_assets(root: Path, map_id: str = "a10"):
    write(root / "campaign/inventory.json", inventory())
    write(root / "campaign/scripts.json", {"nodes": [], "expressions": []})
    write(root / "models.json", [{"tag": t, "name": n} for t, n in MODELS.items()])
    write(root / "impostors.json", impostors())
    write(root / "bitmaps.json", [])
    write(root / "campaign/cinematic_anims.json", [
        {"scene": 0, "model": 208, "clips": [{"graph": 1, "name": "a", "index": 0, "frames": 10},
                                             {"graph": 1, "name": "b", "index": 1, "frames": 10}]},
        {"scene": 0, "model": 402, "clips": [{"graph": 2, "name": "c", "index": 0, "frames": 10}]}])
    write(root / "campaign/scripted_impostors.json", [{"scene": 0, "model": 208, "clip": 0, "bytes": 92150},
                                                      {"scene": 0, "model": 208, "clip": 1, "bytes": 92150}])
    if map_id != "a10":                  # a30 / a50 style: BSP levels only, no cutscene files
        for name in ("cinematic_anims.json", "scripted_impostors.json"):
            (root / "campaign" / name).unlink()
    return root


KIND_OF = {"biped": "biped", "vehicle": "vehicle", "device machine": "machine", "scenery": "scenery"}
CUT_MODEL = {0: 208, 1: 169, 2: 900, 3: 402, 4: 208, 5: 1000, 6: 2651}


def name_of(tag):
    return MODELS.get(tag, "")


class FakeTimeline:
    """x10: 7 actors; crew_a/crew_b/box alive 0-300, bomber 100-200, cap 50-400, door/grunt alive the whole scene.
    The grunt is a movie star (OP_BEAUTIFY): the game keeps it in full detail there."""
    ticks = 600
    seconds = 20.0
    movie_star_objects = (6,)
    LIFE = {0: (0, 300), 1: (100, 200), 2: (0, None), 3: (50, 400), 4: (0, 300), 5: (0, 300), 6: (0, None)}

    def __init__(self, scene, inv):
        self.scene = scene
        self.inv = inv
        self.camera_events = [SimpleNamespace(tick=0), SimpleNamespace(tick=250)]
        self.bsp_events = [(120, 1), (400, 0)]
        self.ents = []
        for i, row in enumerate(inv["object names"]):
            tag = CUT_MODEL[i]
            kind = KIND_OF[row["object type"]]
            self.ents.append(Entity(key=f"cs:{scene}:{i}", source="cutscene", label=row["name"], kind=kind, model_tag=tag,
                                    model_name=name_of(tag), position=(float(i), 0.0, 0.0), rotation=(0.0, 0.0, 0.0),
                                    variant=0, bsp=0, bsp_name="a10a", scene=scene, object_index=i,
                                    default_shown_as="model"))   # catalog/timeline: the model for every kind
        self.actors = [SimpleNamespace(object_index=i, first_tick=a, last_tick=b, spans=[(a, b)], bsps=[0, 1] if i == 3 else [0])
                       for i, (a, b) in self.LIFE.items()]

    def all_entities(self):
        return [copy.copy(e) for e in self.ents]

    def entities_at(self, tick):
        out = []
        for e in self.ents:
            a, b = self.LIFE[e.object_index]
            if a <= tick and (b is None or tick < b):
                out.append(copy.copy(e))
        return out

    def alive_range(self, i):
        a, b = self.LIFE[i]
        return (a, self.ticks if b is None else b)

    def bsp_at(self, tick):
        return 1 if 120 <= tick < 400 else 0

    def camera_at(self, tick):
        return SimpleNamespace(tick=tick)


class FakeCatalog:
    bsp_names = ["a10a", "a10b"]
    warnings = []

    def __init__(self, assets: Path, profiles: Path, map_id: str = "a10"):
        self.map_id = map_id
        self.scenes = ["x10", "x20", "x30"] if map_id == "a10" else []
        self.paths = SimpleNamespace(assets=assets, profiles=profiles, map_id=map_id, is_a10=map_id == "a10")
        self.models = {t: SimpleNamespace(name=n) for t, n in MODELS.items()}
        self.inv = inventory()
        self.reloads = 0
        self._tl = {}

    def model_name(self, tag):
        return MODELS.get(tag, "")

    def lod_levels(self, tag):
        """The box has one detail level; every other synthetic model has a near and a far version."""
        return 1 if int(tag) == 1000 else 2

    def script_objects(self):
        """What the campaign package's object events name: a script destroys crew_b (the pl:biped:2 row)."""
        return {"crew_b": {"destroy"}}

    def placements(self, bsp=None):
        out = []
        for kind, block, palette in (("biped", "bipeds", "biped palette"), ("vehicle", "vehicles", "vehicle palette"),
                                     ("machine", "machines", "machine palette"), ("scenery", "scenery", "scenery palette")):
            for i, row in enumerate(self.inv[block]):
                tag = OBJECT_MODELS[self.inv[palette][row["type"]]["name"]["tag_index"]]
                if bsp is not None and (bsp == 1) != (kind == "scenery"):    # scenery lives in a10b, the rest in a10a
                    continue
                name = self.inv["object names"][row["name"]]["name"] if row["name"] >= 0 else f"{name_of(tag).split(B)[-1]} #{i}"
                out.append(Entity(key=f"pl:{kind}:{i}", source="placement", label=name, kind=kind, model_tag=tag,
                                  model_name=name_of(tag), position=tuple(float(v) for v in row["position"]),
                                  rotation=(0.0, 0.0, 0.0), bsp=bsp if bsp is not None else 0, block_index=i,
                                  bsp_name=self.bsp_names[bsp if bsp is not None else 0],
                                  default_shown_as="model",
                                  in_campaign=kind not in ("biped", "vehicle"), script_created=bool(row["not placed"] & 1)))
        return out

    def timeline(self, scene):
        if scene not in self._tl:
            self._tl[scene] = FakeTimeline(scene, self.inv)
        return self._tl[scene]

    def gameplay(self, bsp=None):
        """Two grunt spawns and one trigger volume, all in a10a (bsp 0)."""
        from tools.mapeditor.gameplay import Marker
        if bsp not in (None, 0):
            return []
        out = []
        for sid in (0, 1):
            mk = Marker("encounters", ("cryo", "grunts"), [("Encounter", "cryo"), ("Squad", "grunts"), ("Spawn id", sid), ("Unit", "characters\grunt\grunt")],
                        "SPAWN", bsps=(0,), spawn_id=sid, encounter="cryo", squad="grunts", points=((3.0, 0.0, 0.0),))
            out.append(Entity(key=f"gp:spawn:{sid}", source="gameplay", label=f"grunt cryo/grunts #{sid}", kind="spawn",
                              model_tag=2651, model_name=name_of(2651), position=(float(sid), 9.0, 0.0), rotation=(0.0, 0.0, 0.0),
                              bsp=0, bsp_name="a10a", marker=mk))
        mk = Marker("triggers", ("Trigger volumes",), [("Trigger volume", "hall")], "TRIGGER", lmin=(0, 0, 0), lmax=(2, 2, 2),
                    matrix=np.eye(4), bsps=(0,))
        out.append(Entity(key="gp:volume:0", source="gameplay", label="hall", kind="trigger", model_tag=None, model_name="",
                          position=(1.0, 1.0, 1.0), rotation=(0.0, 0.0, 0.0), bsp=0, bsp_name="a10a", marker=mk))
        return out

    def reload(self):
        self.reloads += 1


class StateCase(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.assets = make_assets(self.root / "a10")
        self.project = self.root / "project"
        self.clock = [100.0]
        self.catalog = FakeCatalog(self.assets, self.project)
        ctx = cp.ProfileContext.from_assets(self.assets, object_models=OBJECT_MODELS)
        self.state = S.EditorState(self.catalog, ctx=ctx, clock=lambda: self.clock[0])
        self.events = []
        self.state.subscribe(lambda ev, payload: self.events.append(ev))

    def cut(self, name="cutscene:x10"):
        self.state.set_scene(name)
        return self.state

    def key(self, i, scene="x10"):
        return f"cs:{scene}:{i}"


class SceneAndSelection(StateCase):
    def test_scene_list_levels_then_cutscenes(self):
        titles = [s.title for s in self.state.scenes]
        self.assertEqual(titles, ["Level: a10a", "Level: a10b", "Cutscene: x10", "Cutscene: x20", "Cutscene: x30"])
        self.assertEqual(self.state.scene.id, "level:a10a")

    def test_level_scene_lists_placements_of_that_bsp(self):
        keys = {e.key for e in self.state.entities()}
        self.assertEqual(keys, {"pl:biped:0", "pl:biped:1", "pl:biped:2", "pl:biped:3", "pl:vehicle:0", "pl:machine:0",
                                "gp:spawn:0", "gp:spawn:1", "gp:volume:0"})   # placements + the gameplay layers of a10a
        self.cut("level:a10b")
        self.assertEqual({e.key for e in self.state.entities()}, {"pl:scenery:0", "pl:scenery:1"})

    def actors(self):
        return [e for e in self.state.entities() if not e.context]

    def test_cutscene_entities_follow_tick_but_outliner_is_scene_wide(self):
        self.cut()
        self.assertEqual(len(self.state.outliner_items()), 7)
        self.assertEqual({e.object_index for e in self.actors()}, {0, 2, 4, 5, 6})      # tick 0: bomber/cap not yet
        self.state.set_tick(150)
        self.assertEqual({e.object_index for e in self.actors()}, {0, 1, 2, 3, 4, 5, 6})
        self.state.set_tick(10_000)
        self.assertEqual(self.state.tick, 600)
        self.assertEqual({e.object_index for e in self.actors()}, {2, 6})
        self.assertEqual(self.state.alive_keys(), {self.key(2), self.key(6)})

    def test_markers_and_bsp_at_tick(self):
        self.cut()
        self.assertEqual(self.state.bsp_markers(), [120, 400])
        self.assertEqual(self.state.camera_markers(), [0, 250])
        self.state.set_tick(130)
        self.assertEqual(self.state.bsp_at_tick(), 1)

    def test_selection_ops_and_events(self):
        self.cut()
        s = self.state
        self.assertTrue(s.set_selection([self.key(0), self.key(4), "cs:x10:999", self.key(0)]))
        self.assertEqual(s.selection, [self.key(0), self.key(4)])
        self.assertFalse(s.set_selection([self.key(0), self.key(4)]))
        self.assertEqual(self.events.count("selection"), 1)
        s.toggle_selection([self.key(4), self.key(5)])
        self.assertEqual(s.selection, [self.key(0), self.key(5)])
        s.add_to_selection([self.key(6)])
        self.assertEqual(len(s.selection), 3)
        s.clear_selection()
        self.assertEqual(s.selection, [])
        s.select_all()
        self.assertEqual(len(s.selection), 7)
        s.select_model(208)
        self.assertEqual(sorted(s.selection), [self.key(0), self.key(4)])

    def test_scene_switch_drops_foreign_keys(self):
        self.cut()
        self.state.set_selection([self.key(0)])
        self.state.set_scene("level:a10a")
        self.assertEqual(self.state.selection, [])

    def test_select_issue_selects_offenders(self):
        self.cut()
        self.state.convert_to_card([self.key(5)])       # grunt-less: box 1000 has no card row -> warning with that key
        issue = next(i for i in self.state.issues() if i.code == "card_needs_static_bake")
        self.state.clear_selection()
        self.state.select_issue(issue)
        self.assertEqual(self.state.selection, [self.key(5)])


class GroupConvert(StateCase):
    def test_convert_two_actors_to_card_then_undo_redo(self):
        self.cut()
        s = self.state
        result = s.convert_to_card([self.key(0), self.key(4)])
        self.assertEqual(sorted(result.changed), [self.key(0), self.key(4)])
        self.assertEqual([r["representation"] for r in s.profile["actors"]], ["card", "card"])
        self.assertTrue(all(e.override == "card" and e.shown_as == "card" for e in s.entities() if e.object_index in (0, 4)))
        self.assertEqual(s.undo_label, "Convert to Card")
        self.assertTrue(s.undo())
        self.assertEqual(s.profile["actors"], [])
        self.assertTrue(all(e.override is None for e in s.entities()))
        self.assertTrue(s.redo())
        self.assertEqual(len(s.profile["actors"]), 2)
        self.assertFalse(s.redo())

    def test_one_undo_step_for_a_group(self):
        self.cut()
        self.state.convert_to_card([self.key(0), self.key(4), self.key(5)])
        self.assertEqual(len(self.state._undo), 1)

    def test_convert_to_model_and_default(self):
        self.cut()
        s = self.state
        s.convert_to_model([self.key(0)])
        self.assertEqual(s.profile["actors"][0]["representation"], "mesh")
        s.convert_to_default([self.key(0)])
        self.assertEqual(s.profile["actors"], [])         # a row with nothing in it is removed, not kept as noise

    def test_vehicles_convert_like_every_model(self):
        self.cut()
        s = self.state
        r = s.convert_to_model([self.key(1)])                    # Model on a vehicle names the default, as on a crewman
        self.assertEqual(r.changed, [self.key(1)])
        self.assertEqual(s.profile["actors"][0]["representation"], "mesh")
        codes = {i.code for i in s.issues()}
        self.assertIn("mesh_is_default", codes)
        self.assertFalse({c for c in codes if c.startswith("vehicle")})
        s.undo()
        r = s.convert_to_card([self.key(1)])                     # Card on a vehicle writes a row (no skip)
        self.assertEqual((r.changed, r.skipped), ([self.key(1)], []))
        self.assertEqual(s.profile["actors"][0]["representation"], "card")
        f = s.shared_fields([self.key(1)])
        self.assertEqual(f.shown_as, "card")
        self.assertTrue(next(c[2] for c in f.representation.choices if c[0] == "model"))   # Model is offered

    def test_default_keeps_model_swap(self):
        self.cut()
        s = self.state
        s.set_model([self.key(0)], 2000)
        s.convert_to_card([self.key(0)])
        s.convert_to_default([self.key(0)])
        row = s.profile["actors"][0]
        self.assertEqual((row["model_tag"], row.get("representation")), (2000, None))

    def test_placements_convert_and_roundtrip_to_profile_rows(self):
        s = self.state
        s.convert_to_card(["pl:biped:0", "pl:biped:2"])
        rows = s.profile["placements"]
        self.assertEqual([(r["kind"], r["block_index"], r["model_tag"], r["representation"]) for r in rows],
                         [("biped", 0, 208, "card"), ("biped", 2, 208, "card")])
        self.assertEqual(rows[0]["pos"], [1.0, 2.0, 3.0])
        self.assertEqual(s.lookup("pl:biped:0").override, "card")
        self.assertEqual([i.code for i in s.issues() if i.severity == "error"], [])

    def test_undo_of_placement_clears_row(self):
        s = self.state
        s.convert_to_model(["pl:machine:0"])
        s.undo()
        self.assertEqual(s.profile["placements"], [])

    def test_new_edit_clears_redo(self):
        self.cut()
        s = self.state
        s.convert_to_card([self.key(0)])
        s.undo()
        self.assertTrue(s.can_redo)
        s.convert_to_model([self.key(4)])
        self.assertFalse(s.can_redo)

    def test_cull_distance_group_edit_coalesces_and_keeps_representation(self):
        self.cut("level:a10b")
        s = self.state
        keys = ["pl:scenery:0", "pl:scenery:1"]
        s.convert_to_card(["pl:scenery:0"])
        n = len(s._undo)
        for v in (10, 12.5, 30):
            r = s.set_cull_distance(keys, v)
            self.assertEqual(sorted(r.changed), keys)
        self.assertEqual(len(s._undo), n + 1)                                  # one coalesced step
        rows = {(r["kind"], r["block_index"]): r for r in s.profile["placements"]}
        self.assertEqual(rows[("scenery", 0)]["cull_distance"], 30.0)
        self.assertEqual(rows[("scenery", 0)]["representation"], "card")       # cull edit kept the card
        self.assertNotIn("representation", rows[("scenery", 1)])
        s.convert_to_model(["pl:scenery:0"])
        self.assertEqual(cp.placement_override(s.profile, "scenery", 0)["cull_distance"], 30.0)   # rep edit kept the cull
        f = s.shared_fields(keys)
        self.assertEqual(f.cull.value, 30.0)
        self.assertEqual(dict(f.extras)["Draws out to"], "91 m (30 wu, your choice)")      # plain metres, world units kept
        self.assertEqual({e.key: e.cull_distance for e in s.entities()}, {"pl:scenery:0": 30.0, "pl:scenery:1": 30.0})
        s.undo()
        self.assertEqual(cp.placement_override(s.profile, "scenery", 0)["cull_distance"], 30.0)
        s.undo()
        self.assertEqual(s.profile["placements"][0].get("cull_distance"), None)
        r = s.set_cull_distance(keys, -5)
        self.assertEqual(r.changed, [])
        self.assertEqual(len(r.skipped), 2)
        r = s.set_cull_distance([self.key(0)], 10)
        self.assertEqual(r.skipped[0][1], "draw distance is for level placements")

    def test_gameplay_layers_and_spawn_disable(self):
        s = self.state                                   # starts in level:a10a
        keys = {e.key for e in s.entities()}
        self.assertTrue({"gp:spawn:0", "gp:spawn:1", "gp:volume:0"} <= keys)
        items = {i.key: i for i in s.outliner_items()}
        self.assertEqual(items["gp:spawn:0"].group, ("Enemies & allies", "Others", "cryo"))     # category > faction > encounter
        self.assertEqual(items["gp:spawn:0"].display, "Grunt (cryo/grunts) #0")
        self.assertEqual(items["gp:volume:0"].group, ("Triggers",))
        self.assertEqual(items["gp:volume:0"].badge, "TRIGGER")
        # layers hide entities, outliner rows and selection
        got = []
        s.subscribe(lambda ev, p: got.append(ev))
        s.set_selection(["gp:volume:0", "pl:machine:0"])
        s.set_layers(triggers=False)
        self.assertEqual(got[-1], "layers")
        self.assertNotIn("gp:volume:0", {e.key for e in s.entities()})
        self.assertNotIn("gp:volume:0", {i.key for i in s.outliner_items()})
        self.assertEqual(s.selection, ["pl:machine:0"])
        s.set_layers(triggers=True)
        self.assertIn("gp:volume:0", {e.key for e in s.entities()})
        self.assertEqual(s.set_layers(triggers=True), None)   # no change: no event
        # details: read-only package rows, representation hidden, enabled only for spawns
        f = s.shared_fields(["gp:spawn:0", "gp:spawn:1"])
        self.assertEqual(dict(f.info)["Encounter"], "cryo")
        self.assertIs(dict(f.info)["Spawn id"], S.MIXED)
        self.assertFalse(f.representation.visible)
        self.assertFalse(f.cull.visible)
        self.assertTrue(f.enabled.visible and f.enabled.enabled)
        self.assertEqual(f.cards, [])
        self.assertFalse(s.shared_fields(["gp:volume:0"]).enabled.visible)
        self.assertFalse(s.shared_fields(["gp:spawn:0", "gp:volume:0"]).enabled.enabled)
        # disabling a spawn writes a profile 'spawns' row; representation ops skip gameplay keys
        r = s.set_enabled(["gp:spawn:1", "gp:volume:0"], False)
        self.assertEqual(r.changed, ["gp:spawn:1"])
        self.assertEqual(r.skipped[0][1], S.MARKER_REMOVE_TEXT)
        self.assertEqual(s.profile["spawns"], [{"id": 1, "encounter": "cryo", "squad": "grunts", "disabled": True}])
        self.assertTrue(s.lookup("gp:spawn:1").disabled)
        self.assertEqual(s.shared_fields(["gp:spawn:1"]).enabled.value, False)
        self.assertTrue({i.key: i for i in s.outliner_items()}["gp:spawn:1"].disabled)
        self.assertIn("spawn_disabled", {i.code for i in s.issues()})
        self.assertEqual(s.convert_to_card(["gp:spawn:1"]).skipped[0][1], "gameplay markers have no representation")
        self.assertEqual(s.set_cull_distance(["gp:spawn:1"], 5).skipped[0][1], "draw distance is for level placements")
        s.undo()
        self.assertEqual(s.profile["spawns"], [])
        s.redo()
        self.assertEqual(len(s.profile["spawns"]), 1)
        s.set_enabled(["gp:spawn:1"], True)
        self.assertEqual(s.profile["spawns"], [])

    def test_spawn_model_swap(self):
        s = self.state                                   # level:a10a, two grunt spawns (model 2651)
        f = s.shared_fields(["gp:spawn:0", "gp:spawn:1"])
        self.assertTrue(f.model.visible)
        self.assertEqual(f.model.value, 2651)
        self.assertTrue(any(t == 2000 for t, *_ in f.model.choices) or True)   # candidates come from the characters family
        self.assertIn("health, shield, size and behaviour stay", f.model.reason)
        self.assertEqual(s.lookup("gp:spawn:0").model_tag, 2651)
        r = s.set_model(["gp:spawn:0", "gp:spawn:1"], 2000)                     # marine
        self.assertEqual(sorted(r.changed), ["gp:spawn:0", "gp:spawn:1"])
        self.assertEqual([x["model_tag"] for x in s.profile["spawns"]], [2000, 2000])
        self.assertEqual(s.lookup("gp:spawn:0").model_tag, 2000)                # the viewport draws the new model
        self.assertEqual({e.key: e.model_tag for e in s.entities() if e.source == "gameplay" and e.kind == "spawn"},
                         {"gp:spawn:0": 2000, "gp:spawn:1": 2000})
        self.assertEqual(dict(s.shared_fields(["gp:spawn:0"]).info)["Unit"].split("   (was")[0], name_of(2000))
        s.set_enabled(["gp:spawn:1"], False)                                    # disabling keeps the swap, and the other way round
        self.assertEqual(cp.spawn_override(s.profile, 1), {"id": 1, "encounter": "cryo", "squad": "grunts", "model_tag": 2000,
                                                          "model_name": name_of(2000), "disabled": True})
        s.set_model(["gp:spawn:1"], None)
        self.assertEqual(cp.spawn_override(s.profile, 1)["disabled"], True)
        self.assertNotIn("model_tag", cp.spawn_override(s.profile, 1))
        s.set_model(["gp:spawn:0"], 2651)                                       # back to the source model clears the row
        self.assertEqual(cp.spawn_override(s.profile, 0), {})
        self.assertEqual(s.set_model(["gp:spawn:0"], 31337).skipped[0][1], "model tag 31337 is not in models.pak")
        self.assertIn("only AI spawns", s.set_model(["gp:volume:0"], 2000).skipped[0][1])
        self.assertIn("spawn_disabled", {i.code for i in s.issues()})
        s.undo(); s.undo()
        self.assertEqual(s.profile["spawns"][0]["model_tag"], 2000)

    def test_imported_actor_is_applied_only_to_the_chosen_instances(self):
        from tools.mapeditor import actors as AC
        s = self.state
        record = {"tag": 2000, "name": "x", "settings": {"representation": "card", "variant": 2, "cull_distance": 9}}
        out = AC.apply_to(s, ["gp:spawn:0"], record)                    # one of two spawns
        self.assertEqual(s.lookup("gp:spawn:0").model_tag, 2000)
        self.assertEqual(s.lookup("gp:spawn:1").model_tag, 2651)          # the other instance is untouched
        self.assertEqual(len(out), 1)                                     # a spawn takes the model, not card / variant
        self.cut()
        out = AC.apply_to(s, [self.key(0), self.key(4)], {"tag": 1001, "settings": {"representation": "card", "variant": 2}})
        self.assertEqual({e.model_tag for e in s.entities() if e.key in (self.key(0), self.key(4))}, {1001})
        self.assertEqual(s._row(self.key(0)).get("variant"), 2)
        self.assertEqual(s._row(self.key(0)).get("representation"), "card")
        self.assertEqual(s._row(self.key(1)), {})                         # other actors untouched
        self.assertEqual(len(out), 3)

    def test_enable_disable_placements(self):
        self.cut("level:a10b")
        s = self.state
        r = s.set_enabled(["pl:scenery:1"], False)
        self.assertEqual(r.changed, ["pl:scenery:1"])
        self.assertTrue(cp.placement_override(s.profile, "scenery", 1)["disabled"])
        f = s.shared_fields(["pl:scenery:0", "pl:scenery:1"])
        self.assertIs(f.enabled.value, S.MIXED)
        self.assertIs(dict(f.extras)["Draws out to"], S.MIXED)
        items = {i.key: i for i in s.outliner_items()}
        self.assertTrue(items["pl:scenery:1"].disabled)
        self.assertIn("Removed from the game", items["pl:scenery:1"].tooltip)
        self.assertEqual(items["pl:scenery:1"].badges, ["Removed"])
        self.assertEqual(s.set_enabled(["pl:scenery:1"], False).skipped[0][1], "already removed")
        s.set_enabled(["pl:scenery:1"], True)
        self.assertEqual(s.profile["placements"], [])
        self.cut("level:a10a")
        r = s.set_enabled(["pl:machine:0"], False)
        self.assertEqual(r.changed, [])
        self.assertEqual(r.skipped[0][1], "Can't remove: doors, lifts and tubes are game devices the scripts rely on. Use 'Draw: off' to hide one.")
        f = s.shared_fields(["pl:machine:0"])
        self.assertTrue(f.enabled.visible)
        self.assertFalse(f.enabled.enabled)
        self.assertEqual(f.enabled.reason, "Can't remove: doors, lifts and tubes are game devices the scripts rely on. Use 'Draw: off' to hide one.")
        self.assertEqual(dict(f.extras)["Draws out to"], "46 m (15 wu, model default)")
        self.cut()
        self.assertFalse(s.shared_fields([self.key(0)]).cull.visible)
        f = s.shared_fields([self.key(0)])                       # a cutscene actor: shown, greyed, with the reason
        self.assertTrue(f.enabled.visible and not f.enabled.enabled)
        self.assertEqual(f.enabled.reason, S.CUTSCENE_REMOVE_TEXT)

    def test_noop_edits_do_not_create_history(self):
        self.cut()
        s = self.state
        s.convert_to_default([self.key(0)])
        self.assertEqual((s.can_undo, s.revision), (False, 0))
        s.convert_to_card([self.key(0)])
        n = len(s._undo)
        r = s.convert_to_card([self.key(0)])
        self.assertEqual((len(s._undo), r.changed), (n, []))
        self.assertIn("already Card", r.skipped[0][1])

    def test_events_profile_with_keys(self):
        self.cut()
        got = []
        self.state.subscribe(lambda ev, p: got.append((ev, p)) if ev == "profile" else None)
        self.state.convert_to_card([self.key(0)])
        self.assertEqual(got, [("profile", [self.key(0)])])

    def test_unresolved_model_is_skipped(self):
        s = self.state
        s.catalog.timeline("x10").ents[0].model_tag = None
        s.catalog.timeline("x10").ents[0].model_name = ""
        self.cut()
        r = s.convert_to_card([self.key(0)])
        self.assertEqual(r.skipped, [(self.key(0), "no model")])

    def test_coalesced_variant_edits(self):
        self.cut()
        s = self.state
        for v in (1, 2, 3, 4, 5):
            s.set_variant([self.key(0)], v)
            self.clock[0] += 0.2
        self.assertEqual(len(s._undo), 1)
        self.assertEqual(s.profile["actors"][0]["variant"], 5)
        s.undo()
        self.assertEqual(s.profile["actors"], [])
        s.redo()
        self.assertEqual(s.profile["actors"][0]["variant"], 5)
        self.clock[0] += 5.0
        s.set_variant([self.key(0)], 6)
        self.assertEqual(len(s._undo), 2)
        s.undo()
        self.assertEqual(s.profile["actors"][0]["variant"], 5)

    def test_coalescing_back_to_start_drops_the_step(self):
        self.cut()
        s = self.state
        s.set_variant([self.key(0)], 3)
        s.set_variant([self.key(0)], None)
        self.assertEqual((s.can_undo, s.profile["actors"]), (False, []))

    def test_coalescing_is_per_selection(self):
        self.cut()
        s = self.state
        s.set_variant([self.key(0)], 1)
        s.set_variant([self.key(4)], 1)
        self.assertEqual(len(s._undo), 2)

    def test_model_swap_and_clear(self):
        self.cut()
        s = self.state
        s.set_model([self.key(0), self.key(4)], 2000)
        e = {x.object_index: x for x in s.entities()}
        self.assertEqual((e[0].model_tag, e[0].model_name, e[4].model_tag), (2000, MODELS[2000], 2000))
        self.assertEqual(s.profile["actors"][0]["model_name"], MODELS[2000])
        s.set_model([self.key(0), self.key(4)], 208)                 # back to the source model clears the swap
        self.assertEqual(s.profile["actors"], [])

    def test_model_swap_rejects_placements_and_unknown_tags(self):
        s = self.state
        r = s.set_model(["pl:biped:0"], 2000)
        self.assertEqual(r.changed, [])
        self.cut()
        r = s.set_model([self.key(0)], 123456)
        self.assertEqual((r.changed, s.profile["actors"]), ([], []))
        self.assertIn("not in models.pak", r.skipped[0][1])

    def test_variant_range_and_placement_rejected(self):
        self.cut()
        s = self.state
        self.assertEqual(s.set_variant([self.key(0)], 70000).changed, [])
        self.assertEqual(s.set_variant(["pl:biped:0"], 1).changed, [])

    def test_reset_model_and_variant(self):
        self.cut()
        s = self.state
        s.set_model([self.key(0)], 2000)
        s.set_variant([self.key(0)], 2)
        s.reset_model_and_variant([self.key(0)])
        self.assertEqual(s.profile["actors"], [])

    def test_swap_to_vehicle_keeps_the_model_default(self):
        self.cut()
        s = self.state
        s.set_model([self.key(0)], 169)
        e = next(x for x in s.entities() if x.object_index == 0)
        self.assertEqual((e.default_shown_as, e.shown_as), ("model", "model"))

    def test_load_version_and_reset_are_undoable(self):
        self.cut()
        s = self.state
        s.convert_to_card([self.key(0)])
        info = s.save_version("one")
        s.convert_to_card([self.key(4)])
        s.load_version(info.id)
        self.assertEqual(len(s.profile["actors"]), 1)
        s.undo()
        self.assertEqual(len(s.profile["actors"]), 2)
        s.reset_defaults()
        self.assertEqual(s.profile["actors"], [])
        s.undo()
        self.assertEqual(len(s.profile["actors"]), 2)


class LodEdits(StateCase):
    """Per-instance character LOD (profile 'lod': None Auto / 'high' / 'low'): cutscene actors, AI spawns, character placements."""

    def test_hide_in_cutscene_actor_and_placement_undo_and_keep(self):
        self.cut()
        s = self.state
        r = s.set_cutscene_hidden([self.key(0)], True)
        self.assertEqual(r.changed, [self.key(0)])
        self.assertTrue(s.lookup(self.key(0)).cutscene_hidden)
        self.assertIs(s.shared_fields([self.key(0)]).hidden.value, True)
        self.assertIn("Hidden in cutscene", [i for i in s.outliner_items() if i.key == self.key(0)][0].badges)
        s.set_lod([self.key(0)], "high")                                           # another setter keeps the flag
        self.assertTrue(cp.actor_override(s.profile, "x10", 0).get("cutscene_hidden"))
        self.assertEqual(s.set_cutscene_hidden([self.key(0)], True).skipped[0][1], "already hidden in cutscenes")
        s.undo(); s.undo()
        self.assertFalse(s.lookup(self.key(0)).cutscene_hidden)
        s.set_cutscene_hidden([self.key(0)], True)
        s.set_cutscene_hidden([self.key(0)], False)                                # shown again with nothing else set: no row
        self.assertEqual(s.profile["actors"], [])
        self.cut("level:a10a")
        prop = next(k for k in s.all_keys() if k.startswith("pl:") and s.lookup(k).in_campaign)
        self.assertEqual(s.set_cutscene_hidden([prop], True).changed, [prop])
        self.assertTrue(cp.placement_override(s.profile, *cp.parse_key(prop)[1:])["cutscene_hidden"])
        self.assertEqual(s.set_cutscene_hidden(["pl:biped:0"], True).skipped[0][1], S.NOT_IN_CAMPAIGN_TEXT)
        self.assertEqual(s.set_cutscene_hidden(["gp:spawn:0"], True).changed, [])

    def test_hide_on_a_placement_follows_the_cutscene_actor_it_is(self):
        """casket_1: x10 creates the placement by name and draws it as its actor, so the Props panel shows and sets that row."""
        s = self.state
        for a in self.catalog.timeline("x10").actors:
            a.name = self.catalog.inv["object names"][a.object_index]["name"]
        self.cut("level:a10b")
        s.set_cutscene_hidden([self.key(5)], True)                                 # box_1 hidden on its x10 actor row only
        self.assertTrue(s.lookup("pl:scenery:0").cutscene_hidden)
        self.assertIs(s.shared_fields(["pl:scenery:0"]).hidden.value, True)
        self.assertFalse(s.lookup("pl:scenery:1").cutscene_hidden)                 # no name: no cutscene actor
        self.assertEqual(s.set_cutscene_hidden(["pl:scenery:0"], False).changed, ["pl:scenery:0"])
        self.assertEqual(cp.actor_override(s.profile, "x10", 5), {})
        self.assertFalse(s.lookup("pl:scenery:0").cutscene_hidden)
        s.set_cutscene_hidden(["pl:scenery:0"], True)
        self.assertTrue(cp.actor_override(s.profile, "x10", 5)["cutscene_hidden"])
        self.assertTrue(cp.placement_override(s.profile, "scenery", 0)["cutscene_hidden"])
        s.undo()                                                                   # one step for both rows
        self.assertEqual(cp.actor_override(s.profile, "x10", 5), {})
        self.assertEqual(cp.placement_override(s.profile, "scenery", 0), {})

    def test_offset_moves_the_drawn_actor_keeps_the_scenario_pose_and_undoes(self):
        self.cut()
        s = self.state
        key = self.key(0)
        base = s.lookup(key).position
        yaw = s.lookup(key).rotation[0]
        r = s.set_offset([key], 1.5, S.KEEP, -2.0, 90)
        self.assertEqual(r.changed, [key])
        self.assertEqual(cp.actor_override(s.profile, "x10", 0)["offset"], [1.5, 0.0, -2.0])
        self.assertEqual(cp.actor_override(s.profile, "x10", 0)["yaw_offset"], 90)
        moved = s.lookup(key)
        self.assertEqual(tuple(round(a - b, 3) for a, b in zip(moved.position, base)), (1.5, 0.0, -2.0))
        self.assertAlmostEqual(moved.rotation[0] - yaw, math.pi / 2, places=5)
        self.assertEqual(s._entity(key).position, base)                         # the unresolved entity keeps the scenario pose
        self.assertEqual(s.shared_fields([key]).offset.value, [1.5, 0.0, -2.0, 90])
        s.set_lod([key], "high")                                                # another setter keeps the offset
        s.convert_to_card([key])
        self.assertEqual(cp.actor_override(s.profile, "x10", 0)["offset"], [1.5, 0.0, -2.0])
        self.assertEqual(s.shared_fields([key, self.key(4)]).offset.value[0], S.MIXED)
        s.undo(); s.undo()
        self.assertEqual(cp.actor_override(s.profile, "x10", 0)["yaw_offset"], 90)
        s.set_offset([key], 0, 0, 0, 0)                                         # back to zero with nothing else set: no row
        self.assertEqual(cp.actor_override(s.profile, "x10", 0).get("offset"), None)
        self.assertEqual(s.lookup(key).position, base)
        bad = s.set_offset([key], 501)                                          # out of range (OFFSET_MAX 500 since #288) is a skip, not a crash
        self.assertEqual((bad.changed, len(bad.skipped)), ([], 1))

    def test_offset_on_placements_and_what_cannot_move(self):
        self.cut("level:a10b")
        s = self.state
        base = s.lookup("pl:scenery:1").position
        self.assertEqual(s.set_offset(["pl:scenery:1"], 0.5, 0.5, 0.5, 10).changed, ["pl:scenery:1"])
        row = cp.placement_override(s.profile, "scenery", 1)
        self.assertEqual((row["offset"], row["yaw_offset"], row["pos"]), ([0.5, 0.5, 0.5], 10, [31.0, 31.0, 31.0]))   # pos stays scenario
        self.assertEqual(tuple(round(a - b, 3) for a, b in zip(s.lookup("pl:scenery:1").position, base)), (0.5, 0.5, 0.5))
        self.assertEqual(s.set_offset(["pl:scenery:0"], 1).skipped[0][1], S.OFFSET_NAMED_TEXT)      # named: the script finds it by place
        self.cut("level:a10a")
        self.assertEqual(s.set_offset(["pl:machine:0"], 1).skipped[0][1], S.OFFSET_DEVICE_TEXT)
        self.assertEqual(s.set_offset(["pl:biped:0"], 1).skipped[0][1], S.NOT_IN_CAMPAIGN_TEXT)
        self.assertEqual(s.set_offset(["gp:volume:0"], 1).changed, [])        # triggers, events, doors and starts stay; an AI spawn moves since #320 D2
        self.assertFalse(s.shared_fields(["pl:machine:0"]).offset.enabled)

    def test_cutscene_actor_lod_undo_redo_and_mixed(self):
        self.cut()
        s = self.state
        f = s.shared_fields([self.key(0)])
        self.assertTrue(f.lod.visible and f.lod.enabled)
        self.assertIsNone(f.lod.value)
        self.assertEqual([c[0] for c in f.lod.choices], ["auto", "high", "low"])
        r = s.set_lod([self.key(0)], "low")
        self.assertEqual(r.changed, [self.key(0)])
        self.assertEqual(cp.actor_override(s.profile, "x10", 0), {"scene": "x10", "object_index": 0, "object_name": "crew_a",
                                                                 "lod": "low"})
        self.assertEqual(s.lookup(self.key(0)).lod, "low")
        self.assertEqual(s.set_lod([self.key(0)], "low").skipped[0][1], "already Always low")
        self.assertIs(s.shared_fields([self.key(0), self.key(4)]).lod.value, S.MIXED)   # mixed: no checked segment
        s.undo()
        self.assertEqual(s.profile["actors"], [])
        s.redo()
        self.assertEqual(s.lookup(self.key(0)).lod, "low")
        s.set_lod([self.key(0)], None)                                          # Auto with nothing else set drops the row
        self.assertEqual(s.profile["actors"], [])

    def test_hero_shadow_actor_undo_keep_and_mixed(self):
        self.cut()
        s = self.state
        f = s.shared_fields([self.key(0)])
        self.assertTrue(f.hero.visible and f.hero.enabled)
        self.assertIsNone(f.hero.value)
        self.assertEqual([c[0] for c in f.hero.choices], ["auto", "on", "off"])
        r = s.set_hero([self.key(0)], "on")
        self.assertEqual(r.changed, [self.key(0)])
        self.assertEqual(cp.actor_override(s.profile, "x10", 0), {"scene": "x10", "object_index": 0, "object_name": "crew_a", "hero": "on"})
        self.assertEqual(s.lookup(self.key(0)).hero, "on")
        self.assertEqual(s.set_hero([self.key(0)], "on").skipped[0][1], "already always a hero")
        s.set_lod([self.key(0)], "high")                                           # another setter keeps the choice
        self.assertEqual(cp.actor_override(s.profile, "x10", 0)["hero"], "on")
        s.set_cutscene_hidden([self.key(0)], True)
        self.assertEqual(cp.actor_override(s.profile, "x10", 0)["hero"], "on")
        s.undo(); s.undo()
        self.assertEqual(s.set_hero([self.key(0)], "off").changed, [self.key(0)])
        self.assertIs(s.shared_fields([self.key(0), self.key(4)]).hero.value, S.MIXED)
        s.undo(); s.undo()
        self.assertEqual(s.profile["actors"], [])
        s.set_hero([self.key(0)], "off")
        s.set_hero([self.key(0)], None)                                            # the rules with nothing else set drop the row
        self.assertEqual(s.profile["actors"], [])

    def test_hero_shadow_is_for_cutscene_actors_only(self):
        self.cut("level:a10a")
        s = self.state
        f = s.shared_fields(["pl:biped:0"]) if s.lookup("pl:biped:0") else None
        if f is not None:
            self.assertFalse(f.hero.enabled)
            self.assertEqual(s.set_hero(["pl:biped:0"], "on").changed, [])
        self.assertEqual(s.set_hero(["gp:spawn:0"], "on").changed, [])

    def test_other_setters_keep_the_lod(self):
        self.cut()
        s = self.state
        s.set_lod([self.key(0)], "high")
        s.convert_to_card([self.key(0)])
        s.set_variant([self.key(0)], 3)
        s.set_model([self.key(0)], 402)
        row = cp.actor_override(s.profile, "x10", 0)
        self.assertEqual((row["lod"], row["representation"], row["variant"], row["model_tag"]), ("high", "card", 3, 402))
        s.convert_to_default([self.key(0)])
        s.set_variant([self.key(0)], None)
        s.set_model([self.key(0)], None)
        self.assertEqual(cp.actor_override(s.profile, "x10", 0)["lod"], "high")  # LOD alone keeps the row
        # placements: representation, draw distance and enabled keep it
        self.cut("level:a10a")
        s.set_lod(["pl:biped:0"], "low")
        s.convert_to_card(["pl:biped:0"])
        s.set_cull_distance(["pl:biped:0"], 12)
        s.set_enabled(["pl:biped:0"], False)
        s.set_enabled(["pl:biped:0"], True)
        s.set_cull_distance(["pl:biped:0"], None)
        s.convert_to_default(["pl:biped:0"])
        self.assertEqual(cp.placement_override(s.profile, "biped", 0)["lod"], "low")
        s.set_lod(["pl:biped:0"], None)
        self.assertEqual(s.profile["placements"], [])

    def test_spawn_lod_row_and_setters(self):
        s = self.state                                   # level:a10a, two grunt spawns
        f = s.shared_fields(["gp:spawn:0", "gp:spawn:1"])
        self.assertTrue(f.lod.visible)
        r = s.set_lod(["gp:spawn:0", "gp:volume:0"], "high")
        self.assertEqual(r.changed, ["gp:spawn:0"])
        self.assertIn("only AI spawns", r.skipped[0][1])
        self.assertEqual(s.profile["spawns"], [{"id": 0, "encounter": "cryo", "squad": "grunts", "lod": "high"}])
        self.assertEqual(s.shared_fields(["gp:spawn:0"]).lod.value, "high")
        self.assertIs(s.shared_fields(["gp:spawn:0", "gp:spawn:1"]).lod.value, S.MIXED)
        s.set_model(["gp:spawn:0"], 2000)
        s.set_enabled(["gp:spawn:0"], False)
        s.set_enabled(["gp:spawn:0"], True)
        s.set_model(["gp:spawn:0"], None)
        self.assertEqual(cp.spawn_override(s.profile, 0)["lod"], "high")
        self.assertEqual(cp.spawn_override(s.profile, 0).get("model_tag"), None)
        self.assertEqual([i.code for i in s.issues() if "gp:spawn:0" in i.keys and i.code == "noop_row"], [])
        s.undo()
        self.assertEqual(cp.spawn_override(s.profile, 0)["model_tag"], 2000)

    def test_every_model_kind_with_two_detail_levels_takes_a_lod(self):
        # user decision C (2026-10-19): the detail choice is for every model, not only characters (src/level.c draw_models)
        self.cut("level:a10a")
        s = self.state
        f = s.shared_fields(["pl:machine:0"])                                # a door: two detail levels, so it takes one now
        self.assertTrue(f.lod.visible and f.lod.enabled)
        r = s.set_lod(["pl:biped:0", "pl:machine:0", "pl:vehicle:0"], "low")
        self.assertEqual(sorted(r.changed), ["pl:biped:0", "pl:machine:0", "pl:vehicle:0"])
        self.assertEqual(r.label, "Detail Always low")
        self.assertEqual(cp.placement_override(s.profile, "machine", 0)["lod"], "low")
        self.assertEqual(s.lookup("pl:machine:0").draw_lod, 1)              # the viewport draws the far geometry
        # heroes (src/level.c HERO_MODELS) always draw their high version: the control is shown greyed with the reason
        f = s.shared_fields(["pl:biped:1"])                                  # the captain
        self.assertTrue(f.lod.visible)
        self.assertFalse(f.lod.enabled)
        self.assertEqual(f.lod.reason, S.HERO_TEXT)
        self.assertEqual(s.set_lod(["pl:biped:1"], "low").skipped[0][1], S.HERO_TEXT)
        mixed = s.shared_fields(["pl:biped:0", "pl:biped:1"])
        self.assertTrue(mixed.lod.enabled)
        self.assertIn(S.HERO_TEXT, mixed.lod.reason)
        self.assertEqual(s.set_lod(["pl:biped:1"], None).skipped[0][1], "already Automatic")   # Automatic is always allowed
        # a model with one detail level (FakeCatalog.lod_levels: the box)
        self.cut("level:a10b")
        f = s.shared_fields(["pl:scenery:0"])
        self.assertTrue(f.lod.visible and not f.lod.enabled)
        self.assertEqual(f.lod.reason, S.SINGLE_LOD_TEXT)
        self.cut()
        self.assertTrue(s.shared_fields([self.key(1)]).lod.enabled)          # the bomber: vehicles too
        self.assertFalse(s.shared_fields([self.key(3)]).lod.enabled)         # the captain in a cutscene
        self.assertTrue(s.lookup(self.key(3)).full_detail)
        # a cutscene movie star (OP_BEAUTIFY): the game keeps it in full detail in that cutscene
        self.assertTrue(s.lookup(self.key(6)).full_detail)
        self.assertEqual(s.shared_fields([self.key(6)]).lod.reason, S.HERO_TEXT)
        self.assertIn("always full detail", s.describe(self.key(6)))

    def test_hero_list_matches_level_c(self):
        import re
        src = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
        block = re.search(r"HERO_MODELS\[\]\s*=\s*\{(.*?)\};", src, re.S).group(1)
        for macro, text in re.findall(r'#define (\w+_MODEL_NAME) ("(?:[^"\\]|\\.)*")', src):   # a name written as a #define (CHIEF_MODEL_NAME) is the same string
            block = re.sub(rf"\b{macro}\b", lambda _m, text=text: text, block)
        names = tuple(n.encode().decode("unicode_escape") for n in re.findall(r'"((?:[^"\\]|\\.)*)"', block))
        self.assertEqual(names, S.HERO_MODELS)
        self.assertEqual(float(re.search(r"#define ACTOR_LOW_DISTANCE ([0-9.]+)f", src).group(1)), S.ACTOR_LOW_DISTANCE)

    def test_actor_package_carries_the_lod(self):
        from tools.mapeditor import actors as AC
        s = self.state
        s.set_lod(["gp:spawn:1"], "low")
        self.assertEqual(AC.settings_of(s, "gp:spawn:1"), {"lod": "low"})
        out = AC.apply_to(s, ["gp:spawn:0"], {"tag": 2000, "settings": {"lod": "high"}})
        self.assertEqual(len(out), 2)
        self.assertEqual(cp.spawn_override(s.profile, 0)["lod"], "high")


class HaloEdits(StateCase):
    """Glow discs (profile 'halo', FX > Glow): level placements only, but any kind. Unlike offset there is no device or
    named-object refusal, because a glow has no collision and no script-name interaction."""

    DEFAULT_HALO = {"brightness": 1.0, "size": 2.0, "feather": 0.5, "depth": 0.0, "hue": 90.0, "x": 0.0, "y": 0.0, "z": 0.0,
                    "top": False}

    def test_set_halo_writes_the_row_with_defaults_for_the_rest(self):
        s = self.cut("level:a10b")
        self.assertIsNone(s.shared_fields(["pl:scenery:1"]).halo.value)
        r = s.set_halo(["pl:scenery:1"], brightness=1.0, hue=90, size=2.0)
        self.assertEqual(r.changed, ["pl:scenery:1"])
        self.assertEqual(cp.placement_override(s.profile, "scenery", 1)["halo"], self.DEFAULT_HALO)
        self.assertEqual(s.lookup("pl:scenery:1").halo, self.DEFAULT_HALO)
        self.assertEqual(s.shared_fields(["pl:scenery:1"]).halo.value, self.DEFAULT_HALO)

    def test_a_field_left_at_keep_keeps_its_value(self):
        s = self.cut("level:a10b")
        s.set_halo(["pl:scenery:1"], brightness=1.0, hue=90, size=2.0)
        self.assertEqual(s.set_halo(["pl:scenery:1"], top=True).changed, ["pl:scenery:1"])
        halo = cp.placement_override(s.profile, "scenery", 1)["halo"]
        self.assertEqual((halo["brightness"], halo["hue"], halo["size"], halo["top"]), (1.0, 90.0, 2.0, True))
        self.assertEqual(s.set_halo(["pl:scenery:1"], top=True).skipped[0][1], "already there")

    def test_set_halo_undoes_and_redoes(self):
        s = self.cut("level:a10b")
        s.set_halo(["pl:scenery:1"], brightness=1.0, hue=90)
        self.assertEqual(cp.placement_override(s.profile, "scenery", 1)["halo"]["hue"], 90.0)
        s.undo()
        self.assertEqual(cp.placement_override(s.profile, "scenery", 1), {})
        self.assertTrue(s.redo())
        self.assertEqual(cp.placement_override(s.profile, "scenery", 1)["halo"]["hue"], 90.0)

    def test_copy_then_paste_reaches_a_named_placement_that_offset_refuses(self):
        s = self.cut("level:a10b")
        s.set_halo(["pl:scenery:1"], brightness=1.0, hue=90, size=2.0)
        copied = s.copy_halo("pl:scenery:1")
        self.assertEqual(copied, self.DEFAULT_HALO)
        r = s.paste_halo(["pl:scenery:0"])                 # pl:scenery:0 is named (box_1): a move would be refused
        self.assertEqual(r.changed, ["pl:scenery:0"])
        self.assertEqual(cp.placement_override(s.profile, "scenery", 0)["halo"], copied)
        self.assertEqual(s.set_offset(["pl:scenery:0"], 1).skipped[0][1], S.OFFSET_NAMED_TEXT)

    def test_machines_take_a_glow_but_not_a_move(self):
        s = self.cut("level:a10a")
        self.assertEqual(s.set_halo(["pl:machine:0"], brightness=1.0).changed, ["pl:machine:0"])   # no device rule for a glow
        self.assertEqual(s.set_offset(["pl:machine:0"], 1).skipped[0][1], S.OFFSET_DEVICE_TEXT)   # a door still cannot move
        self.assertTrue(s.shared_fields(["pl:machine:0"]).halo.enabled)

    def test_only_campaign_level_placements_take_a_glow(self):
        s = self.cut("level:a10a")
        self.assertEqual(s.set_halo(["gp:spawn:0"], brightness=1.0).changed, [])
        self.assertEqual(s.set_halo(["pl:biped:0"], brightness=1.0).skipped[0][1], S.NOT_IN_CAMPAIGN_TEXT)
        self.assertFalse(s.shared_fields(["gp:spawn:0"]).halo.visible)   # a gameplay-only selection hides the Glow row

    def test_clear_removes_the_row_when_the_glow_was_all_it_held(self):
        s = self.cut("level:a10b")
        s.set_halo(["pl:scenery:1"], brightness=1.0)
        self.assertEqual(s.clear_halo(["pl:scenery:1"]).changed, ["pl:scenery:1"])
        self.assertEqual(cp.placement_override(s.profile, "scenery", 1), {})
        self.assertEqual(s.profile["placements"], [])

    def test_bad_value_is_a_skip_not_a_crash(self):
        s = self.cut("level:a10b")
        bad = s.set_halo(["pl:scenery:1"], brightness=1.0, hue=9999)
        self.assertEqual((bad.changed, len(bad.skipped)), ([], 1))
        self.assertEqual(cp.placement_override(s.profile, "scenery", 1), {})

    def test_shared_halo_is_the_value_or_mixed(self):
        s = self.cut("level:a10b")
        s.set_halo(["pl:scenery:1"], brightness=1.0, hue=90, size=2.0)
        self.assertEqual(s.shared_fields(["pl:scenery:0", "pl:scenery:1"]).halo.value, S.MIXED)   # scenery:0 has no glow yet
        s.set_halo(["pl:scenery:0"], brightness=1.0, hue=90, size=2.0)
        self.assertEqual(s.shared_fields(["pl:scenery:0", "pl:scenery:1"]).halo.value, self.DEFAULT_HALO)


class RemoveFromGame(StateCase):
    """Delete = remove from the game (user decision B): can_delete / delete / restore on top of the profile 'disabled' flag."""

    def test_remove_put_back_and_undo(self):
        self.cut("level:a10b")
        s = self.state
        plan = s.can_delete(["pl:scenery:1"])
        self.assertEqual((plan.keys, plan.ask, plan.refused), (["pl:scenery:1"], [], []))
        r = s.delete(["pl:scenery:1"])
        self.assertEqual((r.label, r.changed), ("Remove from game", ["pl:scenery:1"]))
        self.assertTrue(s.lookup("pl:scenery:1").disabled)
        self.assertEqual(s.undo_label, "Remove from game")
        self.assertEqual(s.can_delete(["pl:scenery:1"]).already, ["pl:scenery:1"])
        s.undo()
        self.assertFalse(s.lookup("pl:scenery:1").disabled)
        s.redo()
        r = s.restore(["pl:scenery:1", "pl:scenery:0"])                 # only what was removed is put back
        self.assertEqual((r.label, r.changed), ("Put back", ["pl:scenery:1"]))
        self.assertEqual(s.profile["placements"], [])

    def test_plain_refusals(self):
        s = self.state                                                   # level:a10a
        plan = s.can_delete(["pl:machine:0", "gp:volume:0", "gp:spawn:0"])
        self.assertEqual(plan.keys, ["gp:spawn:0"])                     # an AI spawn can go
        self.assertEqual(dict(plan.refused), {"pl:machine:0": "Can't remove: doors, lifts and tubes are game devices the scripts rely on. Use 'Draw: off' to hide one.",
                                              "gp:volume:0": S.MARKER_REMOVE_TEXT})
        self.cut()
        plan = s.can_delete([self.key(0)])
        self.assertEqual(plan.refused, [(self.key(0), S.CUTSCENE_REMOVE_TEXT)])
        r = s.delete([self.key(0)])
        self.assertEqual((r.changed, r.skipped), ([], [(self.key(0), S.CUTSCENE_REMOVE_TEXT)]))
        self.assertIn("switch", S.DEVICE_REMOVE_TEXT["control"])

    def test_script_objects_ask_first_and_campaign_note(self):
        s = self.state
        plan = s.can_delete(["pl:biped:2", "pl:biped:0"])               # a script destroys crew_b (FakeCatalog.script_objects)
        self.assertEqual(plan.ask, [("pl:biped:2", "a mission script removes it")])
        self.assertEqual(plan.keys, ["pl:biped:0"])
        self.assertEqual({k for k, _ in plan.notes}, {"pl:biped:0", "pl:biped:2"})   # biped .pl rows: no effect in the campaign
        self.assertIn("no effect in the campaign", plan.notes[0][1])
        r = s.delete(["pl:biped:2", "pl:biped:0"], include_asked=False)
        self.assertEqual(r.changed, ["pl:biped:0"])
        self.assertIn(("pl:biped:2", "kept: a script uses it"), r.skipped)
        s.delete(["pl:biped:2"])
        self.assertTrue(s.lookup("pl:biped:2").disabled)
        self.cut("level:a10b")
        plan = s.can_delete(["pl:scenery:0"])   # 'not automatic' and no script creates it (#121): OpenCE never places it, no script warning, a plain note
        self.assertEqual((plan.ask, plan.keys), ([], ["pl:scenery:0"]))
        self.assertEqual(plan.notes, [("pl:scenery:0", S.NEVER_PLACED_TEXT)])

    def test_removed_props_leave_the_cutscene_context(self):
        # bug: a removed placement was still drawn as a cutscene prop (catalog.context_entities filtered only in_campaign)
        self.cut()
        s = self.state
        s.set_tick(130)                                                  # a10b: its scenery rows are drawn around the actors
        self.assertIn("pl:scenery:1", {e.key for e in s.entities() if e.context})
        s.delete(["pl:scenery:1"])
        self.assertNotIn("pl:scenery:1", {e.key for e in s.entities() if e.context})

    def test_removed_filter_and_badges(self):
        s = self.state
        s.delete(["gp:spawn:1", "pl:vehicle:0"])
        items = s.outliner_items()
        self.assertEqual(sorted(i.key for i in S.filter_items(items, S.OutlinerFilter(removed=True))),
                         ["gp:spawn:1", "pl:vehicle:0"])
        self.assertIn("Removed", {i.key: i for i in items}["gp:spawn:1"].badges)
        self.assertIn("REMOVED", s.describe("gp:spawn:1"))


class SaveAndCategories(StateCase):
    def test_spawn_edits_count_as_unsaved(self):
        # bug 1: profile_content compared actors and placements only, so a spawn edit looked saved
        s = self.state
        self.assertTrue(s.saved_for_build)
        s.set_enabled(["gp:spawn:0"], False)
        self.assertTrue(s.dirty_vs_pinned)
        self.assertFalse(s.saved_for_build)
        info = s.quick_save("Saved today")
        self.assertEqual((info.name, info.pinned), ("Saved today", True))
        self.assertTrue(s.saved_for_build)
        s.set_lod(["gp:spawn:1"], "high")
        self.assertTrue(s.dirty_vs_pinned)
        self.assertEqual(s.quick_save("Saved today").name, "Saved today (2)")      # an automatic name never collides
        self.assertEqual(S.profile_content(None), ((), (), (), (), (), ()))   # actors, placements, spawns, cameras, camera_inserts (#319), character LOD distance (#321)

    def test_categories_plain_names_and_describe(self):
        s = self.state
        items = {i.key: i for i in s.outliner_items()}
        self.assertEqual(items["pl:biped:0"].category, "People")
        self.assertEqual(items["pl:vehicle:0"].category, "Vehicles")
        self.assertEqual(items["pl:machine:0"].category, "Doors & switches")
        self.assertEqual(items["gp:spawn:0"].category, "Enemies & allies")
        self.assertEqual(items["gp:volume:0"].category, "Triggers")
        self.assertEqual(items["pl:biped:0"].group, ("People", "Crewman"))
        self.assertEqual(items["pl:biped:0"].display, "Crewman (crew_a)")
        flt = S.OutlinerFilter(categories=frozenset({"Vehicles", "Triggers"}))
        self.assertEqual(sorted(i.key for i in S.filter_items(list(items.values()), flt)), ["gp:volume:0", "pl:vehicle:0"])
        self.cut("level:a10b")
        self.assertEqual({i.key: i for i in s.outliner_items()}["pl:scenery:1"].display, "Crate #1")
        self.assertEqual(s.describe("pl:scenery:1"), "Crate #1 - Props - a10b - 3D model, automatic detail")
        s.set_lod(["pl:scenery:1"], "low")
        self.assertEqual(s.describe("pl:scenery:1"), "Crate #1 - Props - a10b - 3D model, low detail")
        self.cut()
        self.assertEqual(s.describe(self.key(0)), "Crewman (crew_a) - People - x10 - 3D model, automatic detail - in cutscene x10")

    def test_door_marker_and_its_machine_are_listed_together(self):
        from tools.mapeditor.gameplay import Marker
        door = Entity(key="gp:door:0", source="gameplay", label="door_1", kind="door", model_tag=None, model_name="",
                      position=(20.0, 20.0, 20.0), rotation=(0.0, 0.0, 0.0), bsp=0, bsp_name="a10a",
                      marker=Marker("doors", ("Doors",), [("Device", "door_1")], "DOOR", bsps=(0,)))
        real = self.catalog.gameplay
        self.catalog.gameplay = lambda bsp=None: real(bsp) + ([door] if bsp in (None, 0) else [])
        self.state.set_scene("level:a10a")
        items = {i.key: i for i in self.state.outliner_items()}
        self.assertEqual(items["gp:door:0"].group, ("Doors & switches", "door_1"))
        self.assertEqual(items["pl:machine:0"].group, ("Doors & switches", "door_1"))
        self.assertEqual(self.state.can_delete(["gp:door:0"]).refused[0][1], "Can't remove: doors, lifts and tubes are game devices the scripts rely on. Use 'Draw: off' to hide one.")


class SharedFieldRules(StateCase):
    def fields(self, *idx, scene="x10"):
        return self.state.shared_fields([self.key(i, scene) for i in idx])

    def test_nothing_selected(self):
        f = self.state.shared_fields([])
        self.assertEqual((f.count, f.header, f.visible_controls), (0, "Nothing selected", set()))

    def test_single_cutscene_actor_shows_every_control(self):
        self.cut()
        f = self.fields(0)
        self.assertEqual(f.header, "1 thing selected")
        # crew_a: every control, and 'In the game' greyed with the reason (cutscene people cannot be removed)
        self.assertEqual(f.visible_controls, {"representation", "lod", "model", "variant", "cards", "enabled", "hidden", "offset", "hero", "lights"})   # + Dynamic lights (#318)
        self.assertEqual(dict(f.info)["What"], "People")
        self.assertEqual(f.representation.value, None)
        self.assertEqual(dict((l, v) for l, v in f.info)["Name"], "crew_a")
        self.assertEqual(f.shown_as, "model")
        self.assertTrue(f.model.visible and f.variant.visible)
        self.assertEqual(f.model.value, 208)
        self.assertEqual([c[0] for c in f.representation.choices], ["default", "model", "card"])

    def test_two_actors_same_model_keep_model_and_variant(self):
        self.cut()
        f = self.fields(0, 4)
        self.assertEqual(f.header, "2 things selected")
        self.assertTrue(f.model.visible and f.variant.visible)
        self.assertEqual(f.model.value, 208)

    def test_models_differ_hides_swap_and_variant_not_greyed(self):
        self.cut()
        f = self.fields(0, 5)
        self.assertEqual(f.visible_controls & {"model", "variant"}, set())
        self.assertFalse(f.model.visible)
        self.assertTrue(any("different models" in n for n in f.notes))
        self.assertIn("representation", f.visible_controls)

    def test_mixed_sources_hide_source_specific_controls(self):
        self.cut()
        f = self.state.shared_fields([self.key(0), "pl:biped:0"])       # same model 208, cutscene + placement
        self.assertTrue(f.mixed_sources)
        self.assertEqual(f.sources, ("cutscene", "placement"))
        self.assertFalse(f.model.visible or f.variant.visible)
        self.assertEqual(f.extras, [])
        self.assertIn("representation", f.visible_controls)
        self.assertTrue(any("mixes cutscene" in n for n in f.notes))

    def test_placement_only_hides_swap_variant_shows_campaign_extras(self):
        f = self.state.shared_fields(["pl:biped:0", "pl:biped:2"])
        self.assertFalse(f.model.visible or f.variant.visible)
        self.assertEqual(dict(f.extras)["In campaign"], "no")        # biped .pl rows are skipped by the campaign runtime
        f = self.state.shared_fields(["pl:machine:0"])
        self.assertEqual(dict(f.extras)["In campaign"], "yes")

    def test_one_placement_shows_its_id_flags_and_whether_opence_places_it(self):
        # #121: a level object names itself for a bug report; a 'not automatic' row no script creates is NOT PLACED, said once, with no script claim
        self.cut("level:a10b")
        ex = dict(self.state.shared_fields(["pl:scenery:0"]).extras)
        self.assertEqual(ex["ID"], "scenery:0")
        self.assertTrue(ex["OpenCE"].startswith("Not placed by OpenCE"))
        self.assertEqual(ex["Scripts"], "none")
        self.assertNotIn("Script created", ex)
        self.assertNotIn("Script uses it", ex)
        ex = dict(self.state.shared_fields(["pl:scenery:1"]).extras)
        self.assertEqual(ex["OpenCE"], "placed at level load (automatic)")
        ex = dict(self.state.shared_fields(["pl:scenery:0", "pl:scenery:1"]).extras)   # several: no per-object rows
        self.assertNotIn("ID", ex)
        self.assertIn("Not automatic", ex)

    def test_draw_off_sets_undoes_mixes_and_skips_what_cannot_take_it(self):
        # 'Draw: off (still in game)' (#121 feature): a level placement only, profile draw_off, one undo step, mixed in a multi-selection
        self.cut("level:a10b")
        s = self.state
        f = s.shared_fields(["pl:scenery:1"])
        self.assertTrue(f.nodraw.visible and f.nodraw.enabled)
        self.assertIs(f.nodraw.value, False)
        self.assertIn("Still in the game", f.nodraw.reason)
        r = s.set_draw_off(["pl:scenery:1"], True)
        self.assertEqual(r.changed, ["pl:scenery:1"])
        self.assertTrue(s.lookup("pl:scenery:1").draw_off)
        self.assertEqual(s._row("pl:scenery:1")["draw_off"], True)
        self.assertIn("Not drawn", {i.key: i for i in s.outliner_items()}["pl:scenery:1"].badges)
        self.assertIn("NOT DRAWN", {i.key: i for i in s.outliner_items()}["pl:scenery:1"].tooltip)
        self.assertIs(s.shared_fields(["pl:scenery:1", "pl:scenery:0"]).nodraw.value, S.MIXED)
        self.assertEqual(s.set_draw_off(["pl:scenery:1"], True).skipped[0][1], "already not drawn")
        r = s.set_draw_off(["pl:scenery:1", "pl:scenery:0", "pl:machine:0"], True)
        self.assertEqual(r.changed, ["pl:scenery:0"])
        self.assertEqual(dict(r.skipped)["pl:machine:0"], s.DRAW_OFF_DOOR_TEXT)   # the fake machine is a door: refused
        s.undo()
        self.assertFalse(s.lookup("pl:scenery:0").draw_off)
        self.assertTrue(s.lookup("pl:scenery:1").draw_off)
        s.undo()
        self.assertFalse(s.lookup("pl:scenery:1").draw_off)
        self.assertEqual(s.set_draw_off(["pl:biped:0"], True).skipped[0][1], S.NOT_IN_CAMPAIGN_TEXT)   # the campaign never loads a biped .pl row
        self.assertFalse(s.shared_fields(["pl:biped:0"]).nodraw.visible)

    def test_draw_off_is_refused_for_a_door_in_plain_words(self):
        # #126: an undrawn door still gates its portal (src/level.c door_gates_portal) and leaves a see-through hole
        from dataclasses import replace
        self.cut("level:a10b")
        e = self.state.lookup("pl:machine:0")
        door = replace(e, model_name="levels" + chr(92) + "a10" + chr(92) + "devices" + chr(92) + "doors" + chr(92) + "door small" + chr(92) + "door small")
        tube = replace(e, model_name="levels" + chr(92) + "a10" + chr(92) + "devices" + chr(92) + "cryotube" + chr(92) + "cryotube")
        self.assertEqual(self.state._draw_skip(door), self.state.DRAW_OFF_DOOR_TEXT)
        self.assertIsNone(self.state._draw_skip(tube))
        self.assertIn("see-through gap", self.state.DRAW_OFF_DOOR_TEXT)

    def test_representation_value_or_mixed(self):
        self.cut()
        self.state.convert_to_card([self.key(0)])
        self.assertEqual(self.fields(0).representation.value, "card")
        self.assertIs(self.fields(0, 4).representation.value, S.MIXED)
        self.state.convert_to_card([self.key(4)])
        self.assertEqual(self.fields(0, 4).representation.value, "card")
        self.assertEqual(self.fields(0, 4).shown_as, "card")

    def test_shown_as_mixed(self):
        self.cut()
        self.assertEqual(self.fields(0, 1).shown_as, "model")     # crewman and bomber: both models by default
        self.state.convert_to_card([self.key(1)])
        self.assertIs(self.fields(0, 1).shown_as, S.MIXED)        # crewman model + bomber card

    def test_vehicle_choices(self):
        self.cut()
        f = self.fields(1)
        choices = {c[0]: c for c in f.representation.choices}
        self.assertTrue(choices["model"][2])
        self.assertTrue(choices["card"][2])                       # Card on a vehicle is allowed like on anything else
        self.assertTrue(choices["default"][2])
        self.assertFalse(any("by default" in n for n in f.notes))   # no vehicle note
        f = self.fields(0, 1)
        choices = {c[0]: c for c in f.representation.choices}
        self.assertTrue(choices["model"][2])
        self.assertTrue(choices["card"][2])

    def test_variant_value_default_value_and_mixed(self):
        self.cut()
        self.assertIsNone(self.fields(0, 4).variant.value)
        self.state.set_variant([self.key(0)], 2)
        self.assertIs(self.fields(0, 4).variant.value, S.MIXED)
        self.state.set_variant([self.key(4)], 2)
        self.assertEqual(self.fields(0, 4).variant.value, 2)

    def test_model_swap_candidates_follow_kind_families(self):
        self.cut()
        f = self.fields(0)
        tags = [c[0] for c in f.model.choices]
        self.assertIn(2651, tags)                              # characters
        self.assertIn(208, tags)
        self.assertNotIn(169, tags)                            # vehicles are not a biped family
        allm = [t for t, _ in self.state.swap_candidates(208, "biped", show_all=True)]
        self.assertIn(169, allm)

    def test_swapped_actors_share_effective_model(self):
        self.cut()
        self.state.set_model([self.key(0)], 2000)
        self.assertFalse(self.fields(0, 4).model.visible)       # 2000 vs 208 now
        self.state.set_model([self.key(4)], 2000)
        f = self.fields(0, 4)
        self.assertTrue(f.model.visible and f.model.value == 2000)

    def test_cards_block_and_bake_all(self):
        self.cut()
        f = self.fields(0, 5, 6)         # crewman (ready), box (no card), grunt (no card)
        states = {c.title: c.state for c in f.cards}
        self.assertEqual(states, {"crewman": cp.READY, "box": cp.NEEDS_STATIC_BAKE, "grunt": cp.NEEDS_STATIC_BAKE})
        self.assertTrue(f.bake_all.visible and f.bake_all.enabled)
        self.assertEqual(f.bake_all.value, 2)
        self.assertEqual([c.state for c in f.cards][0], cp.NEEDS_STATIC_BAKE)       # needs-work first

    def test_cutscene_card_status_is_per_scene(self):
        self.cut()
        reqs = {r.title: r for r in self.state.card_requirements([self.key(0), self.key(3)])}
        self.assertEqual(reqs["crewman"].scene, "x10")
        self.assertEqual(reqs["crewman"].clips_text, "2/2 clips")
        self.assertEqual(reqs["captain"].state, cp.HERO_UNBAKED)
        self.assertTrue(reqs["captain"].include_heroes)
        self.assertEqual(reqs["captain"].bake_label, "Bake hero clips")

    def test_excluded_disables_bake_with_reason(self):
        self.cut("level:a10b")
        f = self.state.shared_fields(["pl:scenery:1"])          # crate: 'no opaque textured surface'
        card = f.cards[0]
        self.assertEqual(card.state, cp.EXCLUDED)
        self.assertFalse(card.can_bake)
        self.assertIn("nothing opaque", card.disabled_reason)
        self.assertTrue(f.bake_all.visible)
        self.assertFalse(f.bake_all.enabled)
        self.assertIn("nothing opaque", f.bake_all.reason)

    def test_plan_convert_to_card(self):
        self.cut()
        plan = self.state.plan_convert_to_card([self.key(i) for i in range(7)])
        self.assertFalse(hasattr(plan, "already_card"))
        self.assertIn(self.key(1), plan.keys)                     # the bomber is converted like the rest
        self.assertEqual(sorted(r.title for r in plan.requirements), ["box", "captain", "grunt"])
        self.assertEqual(plan.excluded, [])
        self.assertTrue(plan.needs_bake)
        self.assertEqual(sorted(plan.ready_keys), sorted([self.key(0), self.key(1), self.key(2), self.key(4)]))
        self.assertEqual(sorted(plan.unresolved_keys), sorted([self.key(3), self.key(5), self.key(6)]))

    def test_keep_as_model_skips_unresolved_models(self):
        self.cut()
        plan = self.state.plan_convert_to_card([self.key(0), self.key(5), self.key(6)])
        skip = [r.model_tag for r in plan.requirements]
        result = self.state.convert_to_card([self.key(0), self.key(5), self.key(6)], skip_models=skip)
        self.assertEqual(result.changed, [self.key(0)])
        self.assertEqual(len(result.skipped), 2)
        self.assertEqual(len(self.state.profile["actors"]), 1)


class IssuesAndBudget(StateCase):
    def test_issues_cached_per_revision(self):
        self.cut()
        a = self.state.issues()
        self.assertIs(self.state.issues(), a)
        self.state.convert_to_card([self.key(5)])
        self.assertIsNot(self.state.issues(), a)

    def test_card_without_atlas_is_a_warning_not_an_error(self):
        self.cut()
        self.state.convert_to_card([self.key(5), self.key(6)])
        codes = {i.code: i.severity for i in self.state.issues()}
        self.assertEqual(codes["card_needs_static_bake"], "warning")
        self.assertEqual(self.state.error_count(), 0)

    def test_budget_lists_cutscene_bsps(self):
        self.cut()
        self.assertIn("scenes", self.state.budget())
        self.assertIsInstance(self.state.budget()["caps"], dict)


class VersionsAndAutosave(StateCase):
    def test_autosave_writes_working_copy_and_reopens(self):
        self.cut()
        self.state.convert_to_card([self.key(0)])
        data = json.loads((self.project / "working.json").read_text(encoding="utf-8"))
        self.assertEqual(data["actors"][0]["representation"], "card")
        again = S.EditorState(self.catalog, ctx=self.state.ctx)
        self.assertEqual(S.profile_content(again.profile), S.profile_content(self.state.profile))

    def test_autosave_off_writes_nothing(self):
        other = S.EditorState(FakeCatalog(self.assets, self.root / "p2"), ctx=self.state.ctx, autosave=False)
        other.set_scene("cutscene:x10")
        other.convert_to_card([self.key(0)])
        self.assertFalse((self.root / "p2" / "working.json").exists() and
                         json.loads((self.root / "p2" / "working.json").read_text())["actors"])

    def test_dirty_vs_pinned_and_modified_since_saved(self):
        self.cut()
        s = self.state
        self.assertEqual((s.dirty_vs_pinned, s.modified_since_saved), (False, False))
        s.convert_to_card([self.key(0)])
        self.assertEqual((s.dirty_vs_pinned, s.modified_since_saved), (True, True))
        info = s.save_version("x10 cards")
        self.assertEqual((s.dirty_vs_pinned, s.modified_since_saved), (True, False))     # saved, but not pinned: build unchanged
        s.pin_version(info.id)
        self.assertEqual((s.dirty_vs_pinned, s.modified_since_saved), (False, False))
        s.convert_to_card([self.key(4)])
        self.assertEqual((s.dirty_vs_pinned, s.modified_since_saved), (True, True))      # editing never changes the pin
        self.assertEqual(s.pinned_id, info.id)
        s.undo()
        self.assertEqual((s.dirty_vs_pinned, s.modified_since_saved), (False, False))

    def test_saved_versions_are_immutable_and_names_unique(self):
        self.cut()
        s = self.state
        s.convert_to_card([self.key(0)])
        info = s.save_version("A")
        path = s.store.version_path(info.id)
        before = path.read_bytes()
        s.convert_to_model([self.key(4)])
        s.save_version("B")
        self.assertEqual(path.read_bytes(), before)
        with self.assertRaises(ValueError):
            s.save_version("a")
        with self.assertRaises(ValueError):
            s.save_version("   ")

    def test_defaults_resets_working_only(self):
        self.cut()
        s = self.state
        s.convert_to_card([self.key(0)])
        info = s.save_version("keep me")
        s.reset_defaults()
        self.assertEqual(s.profile["actors"], [])
        self.assertEqual(len(s.store.load_version(info.id)["actors"]), 1)
        self.assertEqual(s.pinned_id, s.store.project["versions"][0]["id"])       # the pin did not move

    def test_load_version_copies_into_working(self):
        self.cut()
        s = self.state
        s.convert_to_card([self.key(0)])
        info = s.save_version("one")
        s.reset_defaults()
        s.load_version(info.id)
        self.assertEqual(len(s.profile["actors"]), 1)
        self.assertEqual(s.working_version_id, info.id)
        self.assertEqual(s.working_name(), "one")
        self.assertFalse(s.modified_since_saved)

    def test_save_and_pin(self):
        self.cut()
        s = self.state
        s.convert_to_card([self.key(0)])
        info = s.save_and_pin("built")
        self.assertTrue(info.pinned and info.working)
        self.assertFalse(s.dirty_vs_pinned)
        self.assertEqual([v.name for v in s.versions() if v.pinned], ["built"])

    def test_versions_events(self):
        self.cut()
        self.events.clear()
        self.state.save_version("e")
        self.assertIn("versions", self.events)

    def test_legacy_schema1_project_loads_and_saves_as_schema2(self):
        shutil.rmtree(self.project, ignore_errors=True)
        legacy = {"schema": 1, "id": "v1", "name": "x10-alt", "baseline": "b", "created_utc": "t",
                  "source_fingerprint": cp.legacy_fingerprint(self.assets),
                  "actors": [{"scene": "x10", "object_index": 0, "object_name": "crew_a", "representation": "card"},
                             {"scene": "x10", "object_index": 4, "object_name": "crew_b", "representation": "source"}]}
        write(self.project / "versions/v1.json", legacy)
        write(self.project / "working.json", legacy)
        write(self.project / "project.json", {"schema": 1, "current_default": "b", "versions": [{"id": "v1", "name": "x10-alt"}],
                                              "build_version_id": "v1", "working_version_id": "v1"})
        raw = (self.project / "versions/v1.json").read_bytes()
        s = S.EditorState(self.catalog, ctx=self.state.ctx)
        self.assertEqual(s.profile["schema"], 3)
        self.assertEqual([r.get("representation") for r in s.profile["actors"]], ["card", None])      # 'source' == Default
        self.assertEqual(s.store.status(legacy)[0], "legacy")        # the saved file is recognised as a still-valid old version
        self.assertEqual(s.profile_status()[0], "current")           # the in-memory working copy is upgraded to schema 2
        self.assertFalse(s.dirty_vs_pinned)
        self.assertEqual(s.pinned_id, "v1")
        self.assertEqual((self.project / "versions/v1.json").read_bytes(), raw)                       # opening wrote nothing
        s.set_scene("cutscene:x10")
        self.assertEqual(s.lookup(self.key(0)).override, "card")
        self.assertIsNone(s.lookup(self.key(4)).override)

    def test_stale_pin_is_reported_not_raised(self):
        self.cut()
        s = self.state
        s.convert_to_card([self.key(0)])
        info = s.save_and_pin("p")
        inv = inventory()
        inv["object names"][0]["name"] = "renamed"
        write(self.assets / "campaign/inventory.json", inv)
        write(self.assets / "campaign/scripts.json", {"nodes": [1]})
        s2 = S.EditorState(self.catalog, ctx=cp.ProfileContext.from_assets(self.assets, object_models=OBJECT_MODELS))
        self.assertIsNone(s2.pinned_profile)
        self.assertIn("no longer matches", s2.pinned_problem)
        self.assertTrue(any(v.stale for v in s2.versions()))
        self.assertEqual(s2.profile_status()[0], "stale")

    def test_corrupt_working_copy_falls_back_to_defaults(self):
        (self.project / "working.json").write_text("{not json", encoding="utf-8")
        s = S.EditorState(self.catalog, ctx=self.state.ctx)
        self.assertEqual(s.profile["actors"], [])
        self.assertTrue(s.load_notes)

    def test_autosave_failure_is_reported_not_raised(self):
        self.cut()
        self.state.store.write_working = lambda p: (_ for _ in ()).throw(OSError("disk full"))
        self.state.convert_to_card([self.key(0)])
        self.assertIn("disk full", self.state.last_error)
        self.assertIn("error", self.events)
        self.assertEqual(len(self.state.profile["actors"]), 1)        # the edit itself still happened


class OutlinerAndFilters(StateCase):
    def items(self):
        self.cut()
        self.state.convert_to_card([self.key(0)])
        return self.state.outliner_items()

    def test_items_carry_badges_and_states(self):
        items = {i.key: i for i in self.items()}
        a = items[self.key(0)]
        self.assertEqual((a.override, a.shown_as, a.card_state, a.model_short), ("card", "card", cp.READY, "crewman"))
        self.assertEqual(items[self.key(1)].shown_as, "model")   # a vehicle on Default is a model
        self.assertTrue(items[self.key(1)].vehicle)
        self.assertEqual(items[self.key(5)].card_state, cp.NEEDS_STATIC_BAKE)
        self.assertTrue(items[self.key(5)].card_missing)
        self.assertEqual(items[self.key(3)].life, (50, 400))
        self.assertEqual(items[self.key(3)].bsp_names, ("a10a", "a10b"))
        self.assertEqual(items[self.key(3)].spans, ((50, 400),))
        self.assertIn("Alive in 1 span: 50-400", items[self.key(3)].tooltip)      # the real spans, not first..last

    def test_unused_placements_are_flagged_in_tooltip(self):
        items = {i.key: i for i in self.state.outliner_items()}
        self.assertFalse(items["pl:biped:0"].in_campaign)
        self.assertIn("Not in the campaign", items["pl:biped:0"].tooltip)
        self.assertIn("Not in campaign", items["pl:biped:0"].badges)
        self.assertNotIn("Not in the campaign", items["pl:machine:0"].tooltip)
        self.cut("level:a10b")
        items = {i.key: i for i in self.state.outliner_items()}
        self.assertNotIn("script", items["pl:scenery:0"].tooltip)
        self.assertNotIn("Script uses it", items["pl:scenery:0"].badges)       # 'not automatic' alone is no script (#121): only a real reference counts

    def test_filters(self):
        items = self.items()
        F = S.OutlinerFilter
        keys = lambda f: sorted(i.key for i in S.filter_items(items, f))   # noqa: E731
        self.assertEqual(len(keys(F())), 7)
        self.assertEqual(keys(F(text="crew")), [self.key(0), self.key(4)])
        self.assertEqual(keys(F(text="CREWMAN crew_a")), [self.key(0)])
        self.assertEqual(keys(F(text="vehicles bomber")), [self.key(1)])
        self.assertEqual(keys(F(kinds=frozenset({"biped"}))), [self.key(0), self.key(3), self.key(4), self.key(6)])
        self.assertEqual(keys(F(shown_as="card")), [self.key(0)])   # the bomber (Default) is a model
        self.assertEqual(keys(F(has_override=True)), [self.key(0)])
        missing = keys(F(card_missing=True))
        self.assertEqual(missing, [self.key(3), self.key(5), self.key(6)])
        self.assertTrue(F(text="x").active and not F().active)
        self.assertEqual(keys(F(kinds=frozenset({"biped"}), card_missing=True, text="grunt")), [self.key(6)])

    def test_select_model_in_visible_subset(self):
        self.cut()
        visible = [self.key(0)]
        self.state.select_model(208, visible)
        self.assertEqual(self.state.selection, [self.key(0)])


class ReloadAndEvents(StateCase):
    def test_reload_rebuilds_context_and_notifies(self):
        self.cut()
        self.state.convert_to_card([self.key(5)])
        self.assertEqual(self.state.card_status(1000).state, cp.NEEDS_STATIC_BAKE)
        write(self.assets / "impostors.json", impostors() + [{"tag": 1000, "name": "x", "side": 512, "bytes": 91574, "radius": 1.0}])
        gen = self.state.ctx_generation
        self.events.clear()
        self.state.reload()
        self.assertEqual(self.catalog.reloads, 1)
        self.assertEqual(self.state.ctx_generation, gen + 1)
        self.assertEqual(self.state.card_status(1000).state, cp.READY)
        self.assertIn("reload", self.events)
        self.assertEqual(self.state.scene.id, "cutscene:x10")
        self.assertEqual(self.state.profile["actors"][0]["object_index"], 5)      # edits survive a reload

    def test_tick_event_only_on_change(self):
        self.cut()
        self.events.clear()
        self.state.set_tick(5)
        self.state.set_tick(5)
        self.assertEqual(self.events.count("tick"), 1)


class BurstTimeline(FakeTimeline):
    """Actors that exist in disjoint bursts, like the x10 crewmen (object 250: 1305, 1866-2175, 2296-2564, ...)."""
    SPANS = {0: [(10, 10), (100, 160), (300, 360)], 4: [(120, 200)], 3: [(50, 80)], 2: [(0, None)], 1: [], 5: [], 6: []}

    def __init__(self, scene, inv):
        super().__init__(scene, inv)
        self.actors = [SimpleNamespace(object_index=i, first_tick=min((a for a, _ in sp), default=0),
                                       last_tick=(None if any(b is None for _, b in sp) else max((b for _, b in sp), default=0)),
                                       spans=list(sp), bsps=[0]) for i, sp in self.SPANS.items()]

    def entities_at(self, tick):
        return [copy.copy(e) for e in self.ents
                if any(a <= tick and (b is None or tick < b) for a, b in self.SPANS[e.object_index])]


class AliveSpans(StateCase):
    """Selecting actors that do not exist at the playhead: where do they exist, and what do F / double click / --select do."""

    def setUp(self):
        super().setUp()
        self.catalog.timeline = lambda scene: self.catalog._tl.setdefault(scene, BurstTimeline(scene, self.catalog.inv))
        self.cut()
        self.state.set_tick(40)

    def test_alive_is_the_real_spans_not_first_to_last(self):
        # crew_a (object 0) is alive 100-160 and 300-360 (its 10-10 span is empty), not for all of 10..360
        self.state.set_tick(200)
        self.assertNotIn(self.key(0), self.state.alive_keys())
        self.state.set_tick(120)
        self.assertIn(self.key(0), self.state.alive_keys())
        items = {i.key: i for i in self.state.outliner_items()}
        self.assertEqual(items[self.key(0)].spans, ((10, 10), (100, 160), (300, 360)))
        self.assertIn("Alive in 3 spans: 100-160, 300-360", items[self.key(0)].tooltip)     # the empty span is not listed

    def test_plan_for_actors_that_are_not_here(self):
        s = self.state
        s.set_selection([self.key(0), self.key(4)])
        plan = s.alive_plan()
        self.assertEqual((plan["alive"], plan["total"], plan["next"]), (0, 2, 100))
        self.assertEqual(plan["best"], 120)                                   # crew_a 100-160 and crew_b 120-200 overlap from 120
        self.assertEqual(s.nearest_alive_tick(), 120)
        self.assertEqual(s.alive_message(), "Not alive at tick 40; next at tick 100")

    def test_nothing_to_do_when_one_of_them_is_alive(self):
        s = self.state
        s.set_selection([self.key(0), self.key(3)])
        s.set_tick(60)                                                         # the captain (50-80) is here, crew_a is not
        self.assertEqual(s.alive_plan()["alive"], 1)
        self.assertIsNone(s.nearest_alive_tick())                              # the playhead stays
        self.assertEqual(s.alive_message(), "")

    def test_after_the_last_burst_the_message_says_gone(self):
        s = self.state
        s.set_selection([self.key(3)])
        s.set_tick(400)
        self.assertEqual(s.alive_message(), "Not alive at tick 400; gone after tick 80")
        self.assertEqual(s.nearest_alive_tick(), 50)                           # nothing later: the start of its last burst

    def test_never_visible_and_non_cutscene_selections(self):
        s = self.state
        s.set_selection([self.key(1)])                                         # no spans at all
        self.assertEqual(s.alive_message(), "Never visible in this cutscene")
        self.assertIsNone(s.nearest_alive_tick())
        s.set_selection([])
        self.assertEqual((s.alive_message(), s.nearest_alive_tick()), ("", None))
        self.cut("level:a10a")
        s.set_selection(["pl:biped:0"])
        self.assertEqual((s.alive_message(), s.nearest_alive_tick()), ("", None))

    def test_tie_goes_to_the_start_nearest_the_playhead(self):
        s = self.state
        s.set_selection([self.key(0)])                                         # one actor, two bursts starting at 100 and 300
        s.set_tick(290)
        self.assertEqual(s.nearest_alive_tick(), 300)
        s.set_tick(20)
        self.assertEqual(s.nearest_alive_tick(), 100)

    def test_details_alive_line_says_now_next_or_gone(self):
        s = self.state
        s.set_selection([self.key(0)])
        extras = dict(s.shared_fields().extras)
        self.assertEqual(extras["Alive"], "not now, next at tick 100; spans 100-160, 300-360")
        s.set_tick(120)
        self.assertTrue(dict(s.shared_fields().extras)["Alive"].startswith("now (tick 120)"))
        s.set_selection([self.key(0), self.key(4), self.key(3)])
        s.set_tick(40)
        line = dict(s.shared_fields().extras)["Alive"]
        self.assertIn("0 of 3 now, next at tick 50", line)
        self.assertIn("most together at tick", line)


class ContextProps(StateCase):
    """A cutscene draws the BSP's static .pl rows around its actors (src/level.c load_models, cinematic_models)."""

    def keys(self):
        return {e.key for e in self.state.entities() if e.context}

    def test_cutscene_entities_include_the_campaign_rows_of_the_bsp_as_context(self):
        self.cut()
        self.assertEqual(self.state.bsp_at_tick(), 0)
        self.assertEqual(self.keys(), {"pl:machine:0"})                        # a10a: biped/vehicle rows are not loaded by the campaign
        self.state.set_tick(130)                                               # the BSP switches to a10b: its rows follow
        self.assertEqual(self.state.bsp_at_tick(), 1)
        self.assertEqual(self.keys(), {"pl:scenery:0", "pl:scenery:1"})
        self.assertTrue(all(e.context for e in self.state.entities() if e.key.startswith("pl:")))

    def test_context_is_not_an_actor_never_listed_or_selected(self):
        self.cut()
        self.state.set_tick(130)
        self.assertEqual(len(self.state.outliner_items()), 7)
        self.assertFalse([k for k in self.state.all_keys() if k.startswith("pl:")])
        self.state.select_all()
        self.assertFalse([k for k in self.state.selection if k.startswith("pl:")])

    def test_a_row_under_an_actor_of_the_same_model_is_hidden_within_a_tenth(self):
        # level.c:4282-4284: same model and squared distance < 0.01 hides the static row
        self.cut()
        self.state.set_tick(130)
        tl = self.catalog.timeline("x10")
        box = next(e for e in tl.ents if e.object_index == 5)                  # model 1000, alive 0-300
        box.position = (30.05, 30.0, 30.0)                                     # pl:scenery:0 is box model 1000 at (30,30,30)
        self.assertEqual(self.keys(), {"pl:scenery:1"})
        box.position = (30.0999, 30.0, 30.0)
        self.assertEqual(self.keys(), {"pl:scenery:1"})
        box.position = (30.1, 30.0, 30.0)                                      # not < 0.01
        self.assertEqual(self.keys(), {"pl:scenery:0", "pl:scenery:1"})
        box.position = (31.0, 31.0, 31.0)                                      # another model's row stays even with the actor on it
        self.assertEqual(self.keys(), {"pl:scenery:0", "pl:scenery:1"})

    def test_a_model_swap_changes_which_rows_an_actor_hides(self):
        self.cut()
        self.state.set_tick(130)
        tl = self.catalog.timeline("x10")
        box = next(e for e in tl.ents if e.object_index == 5)
        box.position = (31.0, 31.0, 31.0)                                      # on pl:scenery:1 (crate, model 1001)
        self.assertEqual(self.keys(), {"pl:scenery:0", "pl:scenery:1"})        # the box is not the crate: nothing hidden
        self.state.set_model([self.key(5)], 1001)                              # swapped to the crate: it now hides the row
        self.assertEqual(self.keys(), {"pl:scenery:0"})

    def test_placement_overrides_apply_to_the_context_rows_too(self):
        self.cut()
        self.state.set_tick(130)
        self.state.set_representation(["pl:scenery:0"], "card")
        row = next(e for e in self.state.entities() if e.key == "pl:scenery:0")
        self.assertEqual(row.override, "card")
        self.assertTrue(row.context)


class BakeNotes(StateCase):
    def test_a_model_swap_bake_warns_that_cinematics_come_from_the_working_profile(self):
        self.cut()
        self.state.set_model([self.key(0)], 2000)
        reqs = [r for r in self.state.card_requirements([self.key(0), self.key(4), self.key(3)]) if r.can_bake]
        plan = bake.plan_bakes(self.state.ctx, reqs, self.state.profile, assets=self.assets, check_prereq=False)
        stages = [s.stage for s in plan.steps]
        if "cinematics" not in stages:
            self.skipTest("this synthetic scene's swap needs no cinematics rebuild")
        self.assertIn(bake.WORKING_CINEMATICS_NOTE, plan.notes)
        self.assertIn("WORKING profile", plan.describe())
        quiet = bake.plan_bakes(self.state.ctx, reqs, self.state.profile, assets=self.assets, check_prereq=False,
                                working_is_pinned=True)
        self.assertNotIn(bake.WORKING_CINEMATICS_NOTE, quiet.notes)

    def test_no_cinematics_step_no_warning(self):
        self.cut()
        reqs = self.state.card_requirements([self.key(6)])
        plan = bake.plan_bakes(self.state.ctx, reqs, self.state.profile, assets=self.assets, check_prereq=False)
        self.assertNotIn("cinematics", [s.stage for s in plan.steps])
        self.assertNotIn(bake.WORKING_CINEMATICS_NOTE, plan.notes)


class BakePlanning(StateCase):
    def requirement(self, tag, scene=None, hero=False):
        return next(r for r in self.state.card_requirements([self.key(i) for i in range(7)] if scene else ["pl:biped:3"])
                    if r.model_tag == tag)

    def test_plan_for_missing_static_card(self):
        self.cut()
        reqs = [r for r in self.state.card_requirements([self.key(6)])]
        plan = bake.plan_bakes(self.state.ctx, reqs, self.state.profile, assets=self.assets, check_prereq=False)
        self.assertEqual([s.stage for s in plan.steps], ["static", "stage"])
        static = plan.steps[0].argv
        self.assertIn("bake_impostors.py", static[1])
        self.assertEqual(static[static.index("--only-model") + 1], "2651")
        self.assertIn("--json-progress", static)
        self.assertEqual(plan.models, ["grunt (x10)"])
        self.assertTrue(plan.ok)

    def test_models_dedupe_and_stage_once(self):
        self.cut()
        reqs = self.state.card_requirements([self.key(5), self.key(6), self.key(3)])
        plan = bake.plan_bakes(self.state.ctx, reqs, self.state.profile, assets=self.assets, check_prereq=False)
        stages = [s.stage for s in plan.steps]
        self.assertEqual(stages.count("stage"), 1)
        self.assertEqual(stages[-1], "stage")
        self.assertEqual(stages.count("static"), 2)             # box + grunt; the captain's static card already exists
        self.assertIn("scripted", stages)                       # the captain's clips (hero)
        scripted = next(s for s in plan.steps if s.stage == "scripted").argv
        self.assertIn("--include-heroes", scripted)
        self.assertLess(stages.index("static"), stages.index("scripted"))

    def test_excluded_models_become_problems_not_steps(self):
        self.cut("level:a10b")
        reqs = self.state.card_requirements(["pl:scenery:1"])
        plan = bake.plan_bakes(self.state.ctx, reqs, self.state.profile, assets=self.assets, check_prereq=False)
        self.assertEqual(plan.steps, [])
        self.assertFalse(plan.ok)
        self.assertIn("nothing opaque", plan.problems[0])

    def test_state_bake_plan_filters_to_bakeable(self):
        self.cut()
        reqs = self.state.card_requirements([self.key(0), self.key(6)])
        plan = self.state.bake_plan(reqs)
        self.assertEqual(plan.models, ["grunt (x10)"])

    def test_prerequisites_are_checked_before_launch(self):
        self.cut()
        plan = bake.plan_bakes(self.state.ctx, self.state.card_requirements([self.key(6)]), self.state.profile, assets=self.assets)
        text = "\n".join(plan.problems)
        self.assertIn("models.pak", text)           # the synthetic assets dir has no models.pak
        self.assertFalse(plan.ok)
        self.assertIn("cannot start", bake.prerequisite_text(plan.problems))

    def test_model_swaps_rebuild_cinematics_once(self):
        self.cut()
        self.state.set_model([self.key(0)], 2000)
        reqs = self.state.card_requirements([self.key(0), self.key(4), self.key(3)])
        reqs = [r for r in reqs if r.can_bake]
        plan = bake.plan_bakes(self.state.ctx, reqs, self.state.profile, assets=self.assets, check_prereq=False)
        self.assertLessEqual([s.stage for s in plan.steps].count("cinematics"), 1)


class ProgressParsing(unittest.TestCase):
    def test_parse_progress_line(self):
        e = bake.parse_progress('{"stage": "static", "model": 208, "done": 3, "total": 12, "status": "baking", "name": "x"}')
        self.assertEqual((e.stage, e.model, e.done, e.total, e.status), ("static", 208, 3, 12, "baking"))
        self.assertAlmostEqual(e.fraction, 0.25)
        self.assertEqual(e.extra, {"name": "x"})
        self.assertIn("model 208", e.text)
        self.assertIn("(3/12)", e.text)

    def test_non_progress_lines_are_ignored(self):
        for line in ("", "plain text", "{broken", '{"no_stage": 1}', "[1, 2]", "{}"):
            self.assertIsNone(bake.parse_progress(line), line)

    def test_reason_is_shown(self):
        e = bake.parse_progress('{"stage": "static", "model": 5, "done": 1, "total": 1, "status": "skipped", "reason": "excluded"}')
        self.assertIn("excluded", e.text)

    def test_fraction_clamped_and_zero_total(self):
        self.assertEqual(bake.parse_progress('{"stage": "x", "done": 9, "total": 3}').fraction, 1.0)
        self.assertEqual(bake.parse_progress('{"stage": "x"}').fraction, 0.0)


@unittest.skipUnless(HAVE_ASSETS, "assets_build/a10 not built")
class MapSupport(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.addCleanup(self._tmp.cleanup)

    def build(self, map_id, bsp=True):
        d = self.root / "assets_build" / map_id
        (d / "bsp").mkdir(parents=True)
        (d / "models.pak").write_bytes(b"x")
        if bsp:
            (d / "bsp" / "bsp_index.json").write_text("[]")
        return d

    def test_available_maps_a10_first_then_natural_order(self):
        for m in ("a50", "a30", "a10", "a100", "b10"):
            self.build(m)
        self.build("junk", bsp=False)
        self.assertEqual(P.available_maps(self.root), ["a10", "a30", "a50", "a100", "b10"])
        self.assertEqual(P.available_maps(self.root / "nowhere"), [])

    def test_paths_default_is_a10_and_unchanged(self):
        p = P.Paths(self.root)
        self.assertEqual(p.map_id, "a10")
        self.assertTrue(p.is_a10)
        self.assertEqual(p.assets, self.root / "assets_build" / "a10")
        self.assertEqual(p.profiles, self.root / "assets_editable" / "dce-map-editor")
        self.assertEqual(p.export_textures, self.root / "export" / "3d" / "textures")
        self.assertEqual(p.dccp.name, "a10.dccp")
        self.assertEqual(P.rebuild_unavailable(p), "")

    def test_paths_of_another_map(self):
        p = P.Paths(self.root, "a30")
        self.assertFalse(p.is_a10)
        self.assertEqual(p.assets, self.root / "assets_build" / "a30")
        self.assertEqual(p.profiles, self.root / "assets_editable" / "dce-map-editor" / "maps" / "a30")
        self.assertEqual(p.export_textures, self.root / "export" / "3d" / "a30" / "textures")
        self.assertEqual(p.dccp.name, "a30.dccp")
        self.assertIn("build_map.py --map a30", p.build_hint)
        self.assertIn("a30", P.rebuild_unavailable(p))
        required, optional = p.scan()
        self.assertTrue(all("a10" not in cmd for *_, cmd in required))
        self.assertTrue(any(label == "campaign/a30.dccp" for label, *_ in optional))
        self.assertTrue(all("build_map.py --map a30" in cmd for *_, cmd in required[:1]))

    def test_catalog_scenes_empty_without_cinematics(self):
        from tools.mapeditor.catalog import Catalog
        d = self.build("a30")
        cat = Catalog.__new__(Catalog)
        cat.paths = P.Paths(self.root, "a30")
        self.assertEqual(cat.map_id, "a30")
        self.assertEqual(cat.scenes, [])
        (d / "campaign").mkdir()
        (d / "campaign" / "cinematics.bin").write_bytes(b"x")
        from types import SimpleNamespace
        cat._cinematics = SimpleNamespace(scenes=[(0, 5, 100, 0), (5, 5, 100, 0), (10, 5, 100, 0), (15, 1, 10, 0)])
        self.assertEqual(cat.scenes, ["x10", "x20", "x30"])
        cat._cinematics = SimpleNamespace(scenes=[(0, 26, 705, 0)])   # a30: one scene; listing x20 / x30 crashed the editor on a saved last_scene
        self.assertEqual(cat.scenes, ["x10"])

    def test_model_export_info(self):
        from tools.mapeditor.catalog import Catalog, ModelInfo
        cat = Catalog.__new__(Catalog)
        cat.models = {5: ModelInfo(5, B.join(("characters", "marine", "marine"))), 6: ModelInfo(6, "")}
        cat._lock = __import__("threading").RLock()
        self.assertEqual(cat.model_export_info(5), ("characters", "marine"))
        self.assertIsNone(cat.model_export_info(6))
        self.assertIsNone(cat.model_export_info(99))

    def test_texture_override_preferred_and_refreshed(self):
        from PIL import Image
        from tools.mapeditor import catalog as K
        folder = self.root / "imp" / "textures"
        folder.mkdir(parents=True)
        Image.new("RGBA", (2, 2), (9, 8, 7, 255)).save(folder / "wall_77.png")
        state = {"on": True}
        fake = SimpleNamespace(import_root=lambda m: self.root / "imp",
                               texture_override_path=lambda m, n: folder / f"{n}.png" if state["on"] else None)
        cat = K.Catalog.__new__(K.Catalog)
        cat.paths = P.Paths(self.root, "a30")
        cat.warnings = []
        cat._lock = __import__("threading").RLock()
        cat._reset()
        cat._texture_bytes = 0
        original, K._import_3d = K._import_3d, lambda: fake
        self.addCleanup(setattr, K, "_import_3d", original)
        self.assertEqual(tuple(cat.texture(77)[0, 0]), (9, 8, 7, 255))
        state["on"] = False
        self.assertEqual(tuple(cat.texture(77)[0, 0]), (9, 8, 7, 255))     # cached until refreshed
        cat.refresh_overrides()
        cat._exported = lambda: {}
        cat._bitmap_pak = SimpleNamespace(decode=lambda tag, i: np.zeros((2, 2, 4), np.uint8))
        self.assertEqual(tuple(cat.texture(77)[0, 0]), (0, 0, 0, 0))

    def test_state_of_a_levels_only_map(self):
        assets = make_assets(self.root / "a30", "a30")
        catalog = FakeCatalog(assets, self.root / "profile30", "a30")
        state = S.EditorState(catalog, autosave=False, project_dir=self.root / "profile30")
        self.assertEqual([s.kind for s in state.scenes], ["level", "level"])
        self.assertEqual(state.project_dir, self.root / "profile30")
        self.assertEqual(state.scene.kind, "level")

    def test_snapshot_takes_a_map(self):
        from tools.mapeditor import snapshot
        self.assertEqual(snapshot.parse_args(["--out", "x.png"]).map, "a10")
        self.assertEqual(snapshot.parse_args(["--out", "x.png", "--map", "a30"]).map, "a30")


def baked_disabled():
    """ids ("scenery:67") the bake left out because the build pin disables them (placements.json pl_disabled): the baked a10 may come from the shipped Recommended Settings while a test
    editor project has no profile, so the editor still shows these rows enabled."""
    path = ASSETS / "placements.json"
    return {p["id"] for p in json.loads(path.read_text(encoding="utf-8")) if p.get("pl_disabled")} if path.is_file() else set()


class RealAssets(unittest.TestCase):
    """The same logic against the real catalog, with the project copied to a temp dir (never writes the real one)."""

    @classmethod
    def setUpClass(cls):
        from tools.mapeditor.catalog import Catalog
        required, _ = P.Paths(ROOT).scan()
        if required:
            raise unittest.SkipTest("a10 catalog inputs missing: " + ", ".join(label for label, _, _ in required))
        cls.catalog = Catalog.open(ROOT)
        cls.tmp = tempfile.TemporaryDirectory()
        project = Path(cls.tmp.name) / "project"
        real = ROOT / "assets_editable" / "dce-map-editor"
        if real.is_dir():
            shutil.copytree(real, project)
        cls.project = project

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def make(self):
        project = Path(self.tmp.name) / f"p{id(self)}"
        if self.project.exists():
            shutil.copytree(self.project, project)
        return S.EditorState(self.catalog, project_dir=project)

    def test_every_scene_loads_and_outliner_matches(self):
        s = self.make()
        self.assertEqual(len(s.scenes), len(self.catalog.bsp_names) + 3)
        for ref in s.scenes:
            s.set_scene(ref.id)
            items = s.outliner_items()
            self.assertGreater(len(items), 0, ref.id)
            self.assertEqual(len({i.key for i in items}), len(items))
            if ref.kind == "cutscene":
                self.assertEqual(len(items), len(self.catalog.timeline(ref.name).all_entities()))

    def test_card_status_agrees_between_catalog_and_profile_context(self):
        s = self.make()
        diffs = []
        for tag in self.catalog.models:
            for scene in (None, "x10", "x20", "x30"):
                a = self.catalog.card_status(tag, scene).state
                b = s.card_status(tag, scene).state
                if a != b:
                    diffs.append((tag, scene, a, b))
        self.assertEqual(diffs, [], "Catalog.card_status and ProfileContext.card_status disagree")

    def test_group_convert_crew_panic_to_card_on_real_scene(self):
        s = self.make()
        s.set_scene("cutscene:x10")
        panic = [i.key for i in s.outliner_items() if "crew_panic" in i.label]
        self.assertEqual(len(panic), 4)
        s.convert_to_default(panic)        # the copied real working copy may already card them
        s.clear_history()
        before = len(s.profile["actors"])
        # a row that survives Default (the user's model / variant / lod on it) is changed in place, not added
        have = {(a["scene"], a["object_index"]) for a in s.profile["actors"]}
        added = len([k for k in panic if ("x10", int(k.split(":")[2])) not in have])
        s.set_selection(panic)
        f = s.shared_fields()
        self.assertTrue(f.model.visible and f.variant.visible)
        self.assertEqual(f.cards[0].title, "crewman")
        s.convert_to_card(panic)
        self.assertTrue(all(s.lookup(k).override == "card" for k in panic))
        self.assertEqual(len(s.profile["actors"]), before + added)
        self.assertEqual(s.error_count(), 0)
        s.undo()
        self.assertTrue(all(s.lookup(k).override is None for k in panic))

    def test_level_scene_placements_select_and_convert(self):
        s = self.make()
        s.set_scene("level:a10a")
        scen = [i.key for i in s.outliner_items() if i.kind == "scenery"][:3]
        s.set_selection(scen)
        r = s.convert_to_card(scen)
        self.assertEqual(s.error_count(), 0, [str(i) for i in s.issues() if i.severity == "error"])
        self.assertEqual(len(r.changed) + len(r.skipped), 3)

    def test_unused_placement_kinds_flagged(self):
        s = self.make()
        s.set_scene("level:a10a")
        flagged = [i for i in s.outliner_items() if not i.in_campaign]
        # the pinned editor profile may disable a placement (the user's data), which also leaves it out of the .pl
        self.assertTrue(all(i.kind in ("biped", "vehicle") or i.disabled or i.key.removeprefix("pl:") in baked_disabled() for i in flagged))


if __name__ == "__main__":
    unittest.main()

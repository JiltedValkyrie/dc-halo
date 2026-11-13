"""Cutscene/map editor profiles: schema, identity fingerprint, read-only builds, structured validator, card status, budgets."""
import json
from pathlib import Path
import shutil
import struct
import sys
import tempfile
import unittest
from unittest import mock
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import cutscene_profiles as cp  # noqa: E402

B = chr(92)


def dep(tag):
    return {"name": {"tag_index": tag}}


def dcci(scenes):
    """scenes: [(start bsp, [(tick, op, arg, aux), ...]) x3] -> DCCI bytes."""
    events, rows = b"", []
    for bsp, evs in scenes:
        rows.append((len(events) // 48, len(evs), 100, bsp))
        for tick, op, arg, aux in evs:
            events += struct.pack("<4I8f", tick, op, arg, aux, *([0.0] * 8))
    total = len(events) // 48
    return struct.pack("<4s5I", b"DCCI", 1, 3, total, 48, 0) + b"".join(struct.pack("<4I", *r) for r in rows) + events


MODELS = [(208, "characters" + B + "crewman" + B + "crewman"), (402, "characters" + B + "captain" + B + "captain"),
          (169, "vehicles" + B + "fighterbomber" + B + "fighterbomber"), (900, "levels" + B + "a10" + B + "devices" + B + "door" + B + "door"),
          (390, "characters" + B + "cortana" + B + "cortana"), (1000, "scenery" + B + "box" + B + "box"),
          (1001, "scenery" + B + "crate" + B + "crate"), (2651, "characters" + B + "grunt" + B + "grunt")]
OBJECT_MODELS = {207: 208, 401: 402, 1686: 169, 300: 900, 389: 390, 5000: 1000, 5001: 1001, 2650: 2651}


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


def impostors(extra=()):
    rows = [{"tag": 208, "name": "x", "side": 512, "bytes": 91574, "radius": 1.0},
            {"tag": 402, "name": "x", "side": 512, "bytes": 91574, "radius": 1.0},
            {"tag": 169, "name": "x", "side": 512, "bytes": 91574, "radius": 5.0},
            {"tag": 900, "name": "x", "side": 512, "bytes": 91574, "radius": 1.0},
            {"tag": 390, "name": "x", "skipped": "excluded"},
            {"tag": 1001, "name": "x", "skipped": "no opaque textured surface"}]
    return rows + list(extra)


def write(path: Path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    if isinstance(data, bytes):
        path.write_bytes(data)
    else:
        path.write_text(json.dumps(data), encoding="utf-8")


def make_assets(root: Path, **override):
    write(root / "campaign/inventory.json", override.get("inventory", inventory()))
    write(root / "campaign/scripts.json", {"nodes": [], "expressions": []})
    write(root / "models.json", [{"tag": t, "name": n} for t, n in MODELS])
    write(root / "impostors.json", override.get("impostors", impostors()))
    write(root / "bitmaps.json", [])
    write(root / "campaign/cinematic_anims.json", override.get("anims", [
        {"scene": 0, "model": 208, "clips": [{"graph": 1, "name": "a", "index": 0, "frames": 10},
                                             {"graph": 1, "name": "b", "index": 1, "frames": 10}]},
        {"scene": 0, "model": 402, "clips": [{"graph": 2, "name": "c", "index": 0, "frames": 10}]}]))
    write(root / "campaign/scripted_impostors.json", override.get("scripted", [
        {"scene": 0, "model": 208, "clip": 0, "bytes": 92150}, {"scene": 0, "model": 208, "clip": 1, "bytes": 92150}]))
    if "cinematics" in override:
        write(root / "campaign/cinematics.bin", override["cinematics"])
    return root


def mixed_cinematics():
    # scene 0: BSP 1 shows crew_a (card in the profile) and crew_b (model), plus the bomber vehicle
    ev = [(0, 1, 1, 0), (0, 3, 0, 208), (0, 3, 4, 208), (0, 3, 1, 169), (50, 4, 0, 0)]
    return dcci([(1, ev), (1, [(0, 3, 0, 208)]), (1, [(0, 3, 0, 208)])])


class FingerprintAndStoreTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.assets = make_assets(self.root / "a10")
        self.project = self.root / "project"

    def legacy_project(self, actors=None, fingerprint=None):
        """A schema-1 project like the one the old editor wrote."""
        (self.project / "versions").mkdir(parents=True)
        profile = {"schema": 1, "id": "v1", "name": "x10-alt", "baseline": "b", "created_utc": "t",
                   "source_fingerprint": fingerprint or cp.legacy_fingerprint(self.assets),
                   "actors": actors if actors is not None else
                   [{"scene": "x10", "object_index": 0, "object_name": "crew_a", "representation": "card"}]}
        write(self.project / "versions/v1.json", profile)
        write(self.project / "working.json", profile)
        write(self.project / "project.json", {"schema": 1, "current_default": "b", "versions": [{"id": "v1", "name": "x10-alt"}],
                                              "build_version_id": "v1", "working_version_id": "v1"})

    def snapshot(self):
        return {str(p.relative_to(self.root)): (p.stat().st_size, p.stat().st_mtime_ns) if p.is_file() else None
                for p in sorted(self.root.rglob("*"))}

    def test_fingerprint_is_identity_only(self):
        before = cp.source_fingerprint(self.assets)
        write(self.assets / "impostors.json", impostors([{"tag": 5, "name": "new card", "bytes": 1}]))
        write(self.assets / "models.json", [{"tag": 1, "name": "other"}])
        write(self.assets / "bitmaps.json", [{"tag": 1}])
        self.assertEqual(before, cp.source_fingerprint(self.assets))
        inv = inventory()
        inv["object names"][0]["name"] = "renamed"
        write(self.assets / "campaign/inventory.json", inv)
        self.assertNotEqual(before, cp.source_fingerprint(self.assets))

    def test_schema1_version_loads_unchanged_and_migrates_in_memory(self):
        self.legacy_project()
        raw_before = (self.project / "versions/v1.json").read_bytes()
        store = cp.ProfileStore(self.assets, read_only=True, project_dir=self.project)
        self.assertEqual(store.versions()[0]["status"], "legacy")
        profile = store.build_profile()
        self.assertEqual(profile["schema"], cp.SCHEMA)
        self.assertEqual(profile["placements"], [])
        self.assertEqual(profile["source_fingerprint"], store.fingerprint)
        self.assertEqual(profile["actors"][0]["representation"], "card")
        self.assertEqual((self.project / "versions/v1.json").read_bytes(), raw_before)   # file untouched

    def test_baking_a_card_never_makes_a_saved_version_stale(self):
        self.legacy_project()
        # a card bake rewrites impostors.json: the five-file legacy fingerprint no longer matches...
        write(self.assets / "impostors.json", impostors([{"tag": 1001, "name": "x", "side": 256, "bytes": 26038}]))
        store = cp.ProfileStore(self.assets, read_only=True, project_dir=self.project)
        self.assertNotEqual(store.legacy_fingerprint, json.loads((self.project / "versions/v1.json").read_text())["source_fingerprint"])
        # ...but the keys still name the same scenario objects, so it is accepted, not stale
        self.assertEqual(store.versions()[0]["status"], "accepted")
        self.assertFalse(store.versions()[0]["stale"])
        self.assertEqual(store.build_profile()["actors"][0]["object_name"], "crew_a")

    def test_renamed_scenario_object_is_stale_and_build_refuses(self):
        self.legacy_project()
        inv = inventory()
        inv["object names"][0]["name"] = "renamed"
        write(self.assets / "campaign/inventory.json", inv)
        store = cp.ProfileStore(self.assets, read_only=True, project_dir=self.project)
        self.assertTrue(store.versions()[0]["stale"])
        self.assertIn("renamed", " ".join(store.versions()[0]["reasons"]))
        with self.assertRaisesRegex(ValueError, "no longer matches"):
            store.build_profile()

    def test_read_only_store_has_no_side_effects(self):
        self.legacy_project()
        before = self.snapshot()
        store = cp.ProfileStore(self.assets, read_only=True, project_dir=self.project)
        store.build_profile(); store.versions(); store.load_working(); store.reset_defaults()
        cp.load_selected_build_profile(self.assets, project_dir=self.project)
        self.assertEqual(before, self.snapshot())
        for call in (lambda: store.write_working({"schema": 2, "actors": []}),
                     lambda: store.save_as_version("n", {"schema": 2, "actors": []}),
                     lambda: store.mark_build_version("v1")):
            with self.assertRaises(PermissionError):
                call()

    def test_read_only_without_project_creates_nothing(self):
        with self.assertRaises(FileNotFoundError):
            cp.ProfileStore(self.assets, read_only=True, project_dir=self.project)
        self.assertFalse(self.project.exists())
        self.assertIsNone(cp.load_selected_build_profile(self.assets, project_dir=self.project))

    def test_opening_an_existing_project_for_editing_writes_nothing_until_a_save(self):
        self.legacy_project()
        before = self.snapshot()
        store = cp.ProfileStore(self.assets, project_dir=self.project)
        store.load_working(); store.versions()   # reads only
        self.assertEqual(before, self.snapshot())
        store.mark_build_version("v1")   # a real write: now the project records the identity baseline
        self.assertEqual(json.loads((self.project / "project.json").read_text())["current_default"], store.fingerprint)
        self.assertTrue((self.project / "defaults" / f"{store.fingerprint}.json").is_file())

    def test_writable_store_works_and_stale_profile_is_not_restamped(self):
        store = cp.ProfileStore(self.assets, project_dir=self.project)
        profile = store.load_working()
        cp.set_actor_override(profile, "x10", 0, "crew_a", None, None, "card")
        saved = store.save_as_version("alt", profile)
        self.assertEqual(saved["source_fingerprint"], store.fingerprint)
        self.assertEqual(saved["schema"], cp.SCHEMA)
        # a profile whose key names a different object keeps its OLD fingerprint when written back
        stale = json.loads(json.dumps(saved))
        stale["source_fingerprint"] = "old-fingerprint"
        stale["actors"][0]["object_name"] = "somebody_else"
        store.write_working(stale)
        self.assertEqual(json.loads((self.project / "working.json").read_text())["source_fingerprint"], "old-fingerprint")
        # a profile that still matches is stamped with the current identity fingerprint
        fine = json.loads(json.dumps(saved))
        fine["source_fingerprint"] = "old-fingerprint"
        store.write_working(fine)
        self.assertEqual(json.loads((self.project / "working.json").read_text())["source_fingerprint"], store.fingerprint)
        fixed, problems = store.restamp(stale)
        self.assertTrue(problems)
        self.assertNotEqual(fixed["source_fingerprint"], store.fingerprint)

    def test_migrate_project_dir_moves_old_folder_once(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            old, new = Path(tmp) / "cutscene-editor", Path(tmp) / "dce-map-editor"
            self.assertIsNone(cp.migrate_project_dir(new, old))        # nothing to move
            (old / "versions").mkdir(parents=True)
            (old / "project.json").write_text("{}")
            (old / "versions" / "a.json").write_text("{}")
            self.assertEqual(cp.migrate_project_dir(new, old), old)
            self.assertTrue((new / "versions" / "a.json").is_file())
            self.assertFalse(old.exists())
            old.mkdir(); (old / "project.json").write_text("{}")
            self.assertIsNone(cp.migrate_project_dir(new, old))        # new exists: old left alone, never merged
            self.assertTrue((old / "project.json").is_file())
            # A patched / explicit destination that is not the real default folder never moves anything (the real
            # repository folder was once pulled into a test's temp dir this way).
            elsewhere = Path(tmp) / "elsewhere"
            with mock.patch.object(cp, "PROJECT", elsewhere):
                self.assertIsNone(cp.migrate_project_dir())
                self.assertIsNone(cp.migrate_project_dir(elsewhere))
                self.assertFalse(elsewhere.exists())
                store = cp.ProfileStore(self.assets, read_only=False)   # writable open, patched default: no move either
                self.assertEqual(store.project_dir, elsewhere)
            # read-only build opens read the old sibling in place when the new folder is missing
            shutil.rmtree(new)
            (old / "versions").mkdir(exist_ok=True)
            self.assertEqual(cp._legacy_fallback(new), old)
            self.assertEqual(cp._legacy_fallback(old), old)

    def test_real_pinned_x10_alt_still_loads(self):
        real = ROOT / "assets_build/a10"
        project = ROOT / "assets_editable/dce-map-editor"
        if not (real / "campaign/inventory.json").is_file() or not (project / "project.json").is_file():
            self.skipTest("real assets or editor project not present")
        store = cp.ProfileStore(real, read_only=True)
        pinned = store.build_profile()
        self.assertEqual(pinned["schema"], cp.SCHEMA)
        self.assertEqual(len(pinned["actors"]), len(json.loads((project / f"versions/{store.project['build_version_id']}.json").read_text())["actors"]))
        self.assertNotEqual(store.status(json.loads((project / f"versions/{store.project['build_version_id']}.json").read_text()))[0], "stale")


class ProfileDataTests(unittest.TestCase):
    def test_actor_rows_drop_noops_and_normalize_representation(self):
        profile = cp.default_profile()
        cp.set_actor_override(profile, "x10", 5, "a", None, None, "source")
        self.assertEqual(profile["actors"], [])
        cp.set_actor_override(profile, "x10", 5, "a", None, None, "card")
        cp.set_actor_override(profile, "x10", 2, "b", 208, 3, "default", "n")
        self.assertEqual([r["object_index"] for r in profile["actors"]], [2, 5])
        self.assertNotIn("representation", profile["actors"][0])
        self.assertEqual(profile["actors"][0]["variant"], 3)
        cp.clear_actor_override(profile, "x10", 5)
        self.assertEqual(len(profile["actors"]), 1)
        with self.assertRaises(ValueError):
            cp.set_actor_override(profile, "x10", 1, "a", None, None, "wireframe")

    def test_machines_are_never_cards(self):
        """Only characters, vehicles and props are cards: a door / gate / control row saved as Card is corrected to Model."""
        profile = cp.default_profile()
        cp.set_placement_override(profile, "machine", 1, 900, [0, 0, 0], "card")
        cp.set_placement_override(profile, "control", 2, 901, [0, 0, 0], "card")
        cp.set_placement_override(profile, "scenery", 3, 902, [0, 0, 0], "card")
        self.assertEqual({r["kind"]: r["representation"] for r in profile["placements"]},
                         {"machine": "mesh", "control": "mesh", "scenery": "card"})
        old = {"schema": 3, "actors": [], "spawns": [], "placements": [
            {"kind": "machine", "block_index": 7, "model_tag": 5, "pos": [0, 0, 0], "representation": "card"}]}
        self.assertEqual(cp.upgrade_profile(old)["placements"][0]["representation"], "mesh")   # a map saved before the rule

    def test_placement_override_crud_and_keys(self):
        profile = cp.default_profile()
        cp.set_placement_override(profile, "machine", 9, 900, [1, 2, 3], "card", "door_1")
        cp.set_placement_override(profile, "scenery", 3, 1000, (0, 0, 0), "mesh")
        self.assertEqual([(r["kind"], r["block_index"]) for r in profile["placements"]], [("scenery", 3), ("machine", 9)])
        self.assertEqual(cp.placement_representation_byte(profile, "machine", 9), 1)   # a machine is never a card: Card is stored as Model
        self.assertEqual(cp.placement_representation_byte(profile, "scenery", 3), 1)
        self.assertEqual(cp.placement_representation_byte(profile, "scenery", 4), 0)
        cp.set_placement_override(profile, "machine", 9, 900, [1, 2, 3], None)   # Default removes the row
        self.assertEqual(len(profile["placements"]), 1)
        cp.clear_placement_override(profile, "scenery", 3)
        self.assertEqual(profile["placements"], [])
        self.assertEqual(cp.actor_key("x10", 250), "cs:x10:250")
        self.assertEqual(cp.parse_key(cp.placement_key("light_fixture", 4)), ("pl", "light_fixture", 4))
        with self.assertRaises(ValueError):
            cp.set_placement_override(profile, "sound_scenery", 1, 1, (0, 0, 0), "card")

    def test_hero_rows_normalize_and_survive_alone(self):
        self.assertEqual([cp.normalize_hero(v) for v in (None, "", "auto", "On", "off", True, False)],
                         [None, None, None, "on", "off", "on", "off"])
        with self.assertRaises(ValueError):
            cp.normalize_hero("maybe")
        profile = {"schema": 3, "actors": [], "placements": [], "spawns": []}
        cp.set_actor_override(profile, "x10", 5, "a", None, None, None, hero="auto")      # the rules: no row
        self.assertEqual(profile["actors"], [])
        cp.set_actor_override(profile, "x10", 5, "a", None, None, None, hero="Off")
        self.assertEqual(profile["actors"], [{"scene": "x10", "object_index": 5, "object_name": "a", "hero": "off"}])
        self.assertEqual([cp.hero_code({"hero": v}) for v in (None, "on", "off", "bogus")], [0, 1, 2, 0])
        old = {"schema": 3, "actors": [{"scene": "x10", "object_index": 1, "lod": "low", "hero": "auto"}], "placements": [], "spawns": []}
        self.assertEqual(cp.upgrade_profile(old)["actors"], [{"scene": "x10", "object_index": 1, "lod": "low"}])

    def test_lod_rows_normalize_and_survive_alone(self):
        self.assertEqual([cp.normalize_lod(v) for v in (None, "", "auto", "High", "low")], [None, None, None, "high", "low"])
        with self.assertRaises(ValueError):
            cp.normalize_lod("medium")
        profile = cp.default_profile()
        cp.set_actor_override(profile, "x10", 5, "a", None, None, None, lod="auto")
        self.assertEqual(profile["actors"], [])                                   # Auto alone is no row
        cp.set_actor_override(profile, "x10", 5, "a", None, None, None, lod="Low")
        self.assertEqual(profile["actors"], [{"scene": "x10", "object_index": 5, "object_name": "a", "lod": "low"}])
        cp.set_placement_override(profile, "biped", 2, 208, (1, 2, 3), None, lod="high")
        self.assertEqual(profile["placements"][0]["lod"], "high")
        cp.set_spawn_override(profile, 4, "e", "s", lod="low")
        self.assertEqual(profile["spawns"], [{"id": 4, "encounter": "e", "squad": "s", "lod": "low"}])
        up = cp.upgrade_profile(profile)                                         # a lod-only spawn row survives an upgrade
        self.assertEqual((up["actors"], up["placements"], up["spawns"]), (profile["actors"], profile["placements"], profile["spawns"]))
        old = {"schema": 3, "actors": [], "placements": [], "spawns": [{"id": 1, "encounter": "e", "squad": "s", "lod": "auto"}]}
        self.assertEqual(cp.upgrade_profile(old)["spawns"], [])                  # an Auto-only row is a no-op and is dropped
        self.assertEqual([cp.lod_code({"lod": v}) for v in (None, "high", "low", "bogus")], [0, 1, 2, 0])
        self.assertEqual(cp.pl_flags_byte(2, 1), 2 | 1 << 2)
        self.assertEqual(cp.pl_flags_byte(1, 2), 0b1001)
        with self.assertRaises(ValueError):
            cp.pl_flags_byte(3, 0)

    def test_cutscene_hidden_rows_survive_alone_and_set_bit_4(self):
        profile = cp.default_profile()
        cp.set_actor_override(profile, "x10", 5, "a", None, None, None, hidden=True)
        self.assertEqual(profile["actors"], [{"scene": "x10", "object_index": 5, "object_name": "a", "cutscene_hidden": True}])
        cp.set_actor_override(profile, "x10", 5, "a", None, None, None, hidden=False)
        self.assertEqual(profile["actors"], [])                                   # shown again with nothing else set: no row
        cp.set_placement_override(profile, "scenery", 2, 1000, (1, 2, 3), None, hidden=True)
        self.assertEqual(profile["placements"][0]["cutscene_hidden"], True)
        old = {"schema": 3, "actors": [{"scene": "x10", "object_index": 1, "lod": "low", "cutscene_hidden": False}],
               "placements": [], "spawns": []}
        self.assertNotIn("cutscene_hidden", cp.upgrade_profile(old)["actors"][0])  # a false flag is dropped
        self.assertEqual(cp.pl_flags_byte(2, 1, True), 0x10 | 2 | 1 << 2)
        self.assertEqual(cp.pl_flags_byte(0, 0, False), 0)

    def test_offset_rows_normalize_survive_alone_and_prune(self):
        self.assertEqual(cp.normalize_offset([0.04, 1.26, -3]), [0.0, 1.3, -3.0])
        self.assertIsNone(cp.normalize_offset([0, 0.01, 0]))                      # rounds to nothing
        self.assertIsNone(cp.normalize_offset(None))
        self.assertEqual(cp.OFFSET_MAX, 500.0)                                    # #288: an actor placed far from where he belongs (was 100)
        self.assertEqual(cp.normalize_offset([500, -500, 250.04]), [500.0, -500.0, 250.0])   # the whole range is taken
        self.assertEqual(cp.HALO_OFFSET_MAX, 100.0)                               # the halo's s16 bytes keep their range
        for bad in ([1, 2], "abc", [1, 2, True], [1, 2, 501], [-500.1, 0, 0], [float("nan"), 0, 0], [float("inf"), 0, 0], [0, -float("inf"), 0], [0, 0, 1e30]):
            with self.assertRaises(ValueError, msg=bad):
                cp.normalize_offset(bad)
        self.assertEqual(cp.normalize_yaw_offset(90.4), 90)
        self.assertIsNone(cp.normalize_yaw_offset(0.2))
        with self.assertRaises(ValueError):
            cp.normalize_yaw_offset(181)
        self.assertEqual(cp.row_offset({"offset": [1, 2, 3], "yaw_offset": 5}), ((1.0, 2.0, 3.0), 5))
        self.assertEqual(cp.row_offset({"offset": "junk"}), ((0.0, 0.0, 0.0), 0))   # the validator reports it, the bake ignores it
        profile = cp.default_profile()
        cp.set_actor_override(profile, "x10", 5, "a", None, None, None, offset=[1, 0, 0])
        self.assertEqual(profile["actors"], [{"scene": "x10", "object_index": 5, "object_name": "a", "offset": [1.0, 0.0, 0.0]}])
        cp.set_actor_override(profile, "x10", 5, "a", None, None, None, offset=[0, 0, 0], yaw_offset=0)
        self.assertEqual(profile["actors"], [])
        cp.set_placement_override(profile, "scenery", 2, 1000, (1, 2, 3), None, yaw_offset=-45)
        self.assertEqual(profile["placements"][0]["yaw_offset"], -45)
        self.assertEqual(profile["placements"][0]["pos"], [1.0, 2.0, 3.0])         # the scenario position, not the moved one
        old = {"schema": 3, "actors": [{"scene": "x10", "object_index": 1, "lod": "low", "offset": [0, 0, 0], "yaw_offset": 0}],
               "placements": [], "spawns": []}
        self.assertEqual(cp.upgrade_profile(old)["actors"], [{"scene": "x10", "object_index": 1, "lod": "low"}])

    def test_object_type_normalization(self):
        self.assertEqual(cp.normalize_object_kind("device machine"), "machine")
        self.assertEqual(cp.normalize_object_kind("device control"), "control")
        self.assertEqual(cp.normalize_object_kind("light fixture"), "light_fixture")
        self.assertEqual(cp.normalize_object_kind("biped"), "biped")

    def test_exclusion_constants_match_the_bakers(self):
        try:
            import bake_impostors
            import bake_scripted_impostors
        except ImportError:
            self.skipTest("numpy/Pillow unavailable")
        self.assertEqual(cp.EXCLUDE_PREFIXES, bake_impostors.EXCLUDE)
        self.assertEqual(cp.HERO_PREFIXES, bake_scripted_impostors.HEROES)


class ValidatorTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.assets = make_assets(Path(self.tmp.name) / "a10", cinematics=mixed_cinematics())

    def ctx(self, object_models=OBJECT_MODELS):
        return cp.ProfileContext.from_assets(self.assets, object_models=object_models)

    def profile(self, *rows, placements=(), spawns=()):
        out = cp.default_profile()
        out["actors"] = list(rows)
        out["placements"] = list(placements)
        out["spawns"] = list(spawns)
        return out

    def codes(self, issues, severity=None):
        return sorted(i.code for i in issues if severity in (None, i.severity))

    def row(self, index, name, rep="card", **extra):
        return {"scene": "x10", "object_index": index, "object_name": name, "representation": rep, **extra}

    def test_default_model_lookup_uses_the_object_to_model_map(self):
        # object index 5 is a scenery box (object tag 5000 -> model 1000, no card). The old validator looked tag 5000 up in
        # models.json, found nothing and skipped the check; now it resolves 5000 -> 1000 and reports the missing card.
        issues = cp.check_profile(self.profile(self.row(5, "box_1")), self.ctx())
        self.assertEqual(self.codes(issues, cp.WARNING), ["card_needs_static_bake"])
        self.assertEqual(issues[0].keys, ["cs:x10:5"])
        # excluded model: crew actor swapped through the map to cortana (excluded) is reported as such
        issues = cp.check_profile(self.profile(self.row(0, "crew_a", model_tag=390)), self.ctx())
        self.assertIn("card_excluded", self.codes(issues))

    def test_unresolvable_default_model_is_reported_not_silently_valid(self):
        issues = cp.check_profile(self.profile(self.row(0, "crew_a")), cp.ProfileContext(
            inventory=inventory(), model_rows=[{"tag": t, "name": n} for t, n in MODELS], impostor_rows=impostors()))
        self.assertIn("model_lookup_unavailable", self.codes(issues, cp.INFO))

    def test_vehicles_follow_the_same_rules_as_every_model(self):
        # Model is the default for a vehicle too: an explicit Model row is the same note as on any other actor
        issues = cp.check_profile(self.profile(self.row(1, "bomber", "mesh")), self.ctx())
        self.assertEqual(self.codes(issues), ["mesh_is_default"])
        # Card on a vehicle is a real request: checked against the atlas like any card (baked here: nothing to report)
        self.assertEqual(cp.check_profile(self.profile(self.row(1, "bomber", "card")), self.ctx()), [])
        write(self.assets / "impostors.json", [r for r in impostors() if r["tag"] != 169])
        issues = cp.check_profile(self.profile(self.row(1, "bomber", "card")), self.ctx())
        self.assertEqual(self.codes(issues, cp.ERROR), [])                 # degrades to the mesh, never a build error
        self.assertEqual(self.codes(issues, cp.WARNING), ["card_needs_static_bake"])

    def test_card_requests_that_degrade_are_warnings_never_errors(self):
        for index, name, tag, code in ((3, "cap", None, "card_hero_unbaked"), (0, "crew_a", 390, "card_excluded"),
                                       (6, "grunt_1", 1000, "card_needs_static_bake")):
            issues = cp.check_profile(self.profile(self.row(index, name, model_tag=tag) if tag else self.row(index, name)), self.ctx())
            self.assertEqual(self.codes(issues, cp.ERROR), [], code)
            self.assertIn(code, self.codes(issues, cp.WARNING))

    def test_mixed_card_and_mesh_is_info_only_and_does_not_fail_a_build(self):
        profile = self.profile(self.row(0, "crew_a"))   # crew_a card, crew_b (same model 208) stays a model, same BSP
        issues = cp.validate_profile(profile, ctx=self.ctx())   # the raising wrapper must not raise
        mixed = [i for i in issues if i.code == "mixed_representation"]
        self.assertEqual(len(mixed), 1)
        self.assertEqual(mixed[0].severity, cp.INFO)
        self.assertIn("cs:x10:0", mixed[0].keys)

    def test_raising_wrapper_fails_only_for_errors(self):
        with self.assertRaises(cp.ProfileError) as caught:
            cp.validate_profile(self.profile(self.row(1, "bomber", "mesh"), self.row(0, "gone", "card")), ctx=self.ctx())
        self.assertEqual({i.code for i in caught.exception.issues}, {"actor_stale"})
        cp.validate_profile(self.profile(self.row(3, "cap")), ctx=self.ctx())   # warning only: no raise

    def test_stale_and_malformed_keys_are_errors(self):
        for row, code in ((self.row(99, "x"), "actor_key"), ({**self.row(0, "crew_a"), "scene": "x99"}, "actor_key"),
                          (self.row(0, "wrong_name"), "actor_stale"), (self.row(0, "crew_a", model_tag=31337), "model_missing"),
                          (self.row(0, "crew_a", model_tag=208, model_name="old name"), "model_renamed"),
                          (self.row(0, "crew_a", variant=70000), "variant_range"), (self.row(0, "crew_a", rep="wire"), "representation_unknown")):
            self.assertIn(code, self.codes(cp.check_profile(self.profile(row), self.ctx()), cp.ERROR), row)
        dup = cp.check_profile(self.profile(self.row(0, "crew_a"), self.row(0, "crew_a")), self.ctx())
        self.assertIn("actor_duplicate", self.codes(dup, cp.ERROR))

    def test_machine_actors_are_not_rejected_for_model_changes_but_get_a_family_note(self):
        # 'device machine' used to miss the kind table, so any model override on a door was a build error
        issues = cp.check_profile(self.profile(self.row(2, "door_1", None, model_tag=1000)), self.ctx())
        self.assertEqual(self.codes(issues, cp.ERROR), [])
        issues = cp.check_profile(self.profile(self.row(2, "door_1", None, model_tag=208)), self.ctx())
        self.assertEqual(self.codes(issues, cp.ERROR), [])
        self.assertIn("model_family", self.codes(issues, cp.WARNING))

    def test_placement_checks(self):
        ok = {"kind": "machine", "block_index": 0, "model_tag": 900, "pos": [20, 20, 20], "representation": "card"}
        self.assertEqual(self.codes(cp.check_profile(self.profile(placements=[ok]), self.ctx()), cp.ERROR), [])
        for change, code in (({"pos": [20, 20, 21]}, "placement_stale"), ({"model_tag": 208}, "placement_stale"),
                             ({"block_index": 4}, "placement_stale"), ({"kind": "sound"}, "placement_key"),
                             ({"model_tag": 999}, "placement_stale")):
            self.assertIn(code, self.codes(cp.check_profile(self.profile(placements=[{**ok, **change}]), self.ctx()), cp.ERROR), change)
        biped = {"kind": "biped", "block_index": 0, "model_tag": 208, "pos": [1, 2, 3], "representation": "card"}
        self.assertIn("placement_not_in_campaign", self.codes(cp.check_profile(self.profile(placements=[biped]), self.ctx()), cp.WARNING))
        for rep in ("mesh", "card"):   # a vehicle placement: no vehicle-specific notes either way
            vehicle = {"kind": "vehicle", "block_index": 0, "model_tag": 169, "pos": [10, 10, 10], "representation": rep}
            found = cp.check_profile(self.profile(placements=[vehicle]), self.ctx())
            self.assertFalse([c for c in self.codes(found) if c.startswith("vehicle")], rep)
            self.assertEqual(self.codes(found, cp.ERROR), [])
        script = {"kind": "scenery", "block_index": 0, "model_tag": 1000, "pos": [30, 30, 30], "representation": "card"}
        issues = cp.check_profile(self.profile(placements=[script]), self.ctx())
        self.assertIn("placement_script_created", self.codes(issues, cp.INFO))
        self.assertIn("card_needs_static_bake", self.codes(issues, cp.WARNING))

    def test_spawn_rows(self):
        ctx = self.ctx()
        ctx.__dict__["runtime_audit"] = {"spawns": [{"id": 0, "encounter": "e", "squad": "s", "unit": "characters\\grunt\\grunt",
                                                      "model": 208, "bsp": 0}]}
        row = {"id": 0, "encounter": "e", "squad": "s"}
        found = cp.check_profile(self.profile(spawns=[{**row, "model_tag": 402}]), ctx)
        self.assertEqual(self.codes(found, cp.ERROR), [])
        self.assertIn("spawn_model_swapped", self.codes(found, cp.INFO))
        found = cp.check_profile(self.profile(spawns=[{**row, "model_tag": 1000}]), ctx)       # scenery model: warns about the rig
        self.assertIn("spawn_model_family", self.codes(found, cp.WARNING))
        self.assertIn("model_missing", self.codes(cp.check_profile(self.profile(spawns=[{**row, "model_tag": 31337}]), ctx), cp.ERROR))
        self.assertIn("spawn_model_invalid", self.codes(cp.check_profile(self.profile(spawns=[{**row, "model_tag": "x"}]), ctx), cp.ERROR))
        self.assertIn("noop_row", self.codes(cp.check_profile(self.profile(spawns=[{**row, "model_tag": 208}]), ctx), cp.INFO))
        self.assertIn("noop_row", self.codes(cp.check_profile(self.profile(spawns=[row]), ctx), cp.INFO))
        profile = cp.default_profile()
        cp.set_spawn_override(profile, 0, "e", "s", False, 402, "characters\\captain\\captain")
        self.assertEqual(profile["spawns"], [{"id": 0, "encounter": "e", "squad": "s", "model_tag": 402, "model_name": "characters\\captain\\captain"}])
        self.assertEqual(cp.upgrade_profile(profile)["spawns"], profile["spawns"])              # model-only rows survive an upgrade
        cp.set_spawn_override(profile, 0, "e", "s", False, None)
        self.assertEqual(profile["spawns"], [])

    def test_cutscene_hidden_rows_validate(self):
        ctx = self.ctx()
        actor = {"scene": "x10", "object_index": 0, "object_name": "crew_a", "cutscene_hidden": True}
        issues = cp.check_profile(self.profile(actor), ctx)
        self.assertEqual(self.codes(issues, cp.ERROR), [])
        self.assertIn("actor_hidden", self.codes(issues))
        self.assertNotIn("noop_row", self.codes(issues))
        self.assertIn("cutscene_hidden_invalid",
                      self.codes(cp.check_profile(self.profile({**actor, "cutscene_hidden": "yes"}), ctx), cp.ERROR))
        prop = {"kind": "scenery", "block_index": 0, "model_tag": 1000, "pos": [0, 0, 0], "cutscene_hidden": True}
        issues = cp.check_profile(self.profile(placements=[prop]), ctx)
        self.assertIn("placement_hidden", self.codes(issues))
        self.assertNotIn("noop_row", self.codes(issues))
        self.assertIn("hidden_on_disabled", self.codes(cp.check_profile(self.profile(placements=[{**prop, "disabled": True}]), ctx)))

    def test_hero_rows_validate(self):
        ctx = self.ctx()
        actor = {"scene": "x10", "object_index": 0, "object_name": "crew_a", "hero": "on"}
        issues = cp.check_profile(self.profile(actor), ctx)
        self.assertEqual(self.codes(issues, cp.ERROR), [])
        self.assertNotIn("noop_row", self.codes(issues))
        self.assertIn("actor_hero", self.codes(issues, cp.INFO))
        self.assertIn("hero_unknown", self.codes(cp.check_profile(self.profile({**actor, "hero": "maybe"}), ctx), cp.ERROR))

    def test_offset_rows_validate(self):
        ctx = self.ctx()
        actor = {"scene": "x10", "object_index": 0, "object_name": "crew_a", "offset": [1, 0, 0]}
        issues = cp.check_profile(self.profile(actor), ctx)
        self.assertEqual(self.codes(issues, cp.ERROR), [])
        self.assertIn("offset_set", self.codes(issues))
        self.assertNotIn("noop_row", self.codes(issues))
        for bad in ({"offset": [1, 2]}, {"offset": [501, 0, 0]}, {"yaw_offset": 300}, {"yaw_offset": True}):
            self.assertIn("offset_invalid", self.codes(cp.check_profile(self.profile({**actor, **bad}), ctx), cp.ERROR), bad)
        box = {"kind": "scenery", "block_index": 1, "model_tag": 1001, "pos": [31, 31, 31], "yaw_offset": 20}
        issues = cp.check_profile(self.profile(placements=[box]), self.ctx())
        self.assertEqual(self.codes(issues, cp.ERROR), [])
        self.assertIn("offset_set", self.codes(issues, cp.INFO))
        self.assertIn("offset_on_disabled", self.codes(cp.check_profile(self.profile(placements=[{**box, "disabled": True}]), self.ctx()), cp.WARNING))
        door = {"kind": "machine", "block_index": 0, "model_tag": 900, "pos": [20, 20, 20], "offset": [1, 0, 0]}
        self.assertIn("offset_device", self.codes(cp.check_profile(self.profile(placements=[door]), self.ctx()), cp.ERROR))
        named = {"kind": "scenery", "block_index": 0, "model_tag": 1000, "pos": [30, 30, 30], "offset": [1, 0, 0]}
        self.assertIn("offset_named", self.codes(cp.check_profile(self.profile(placements=[named]), self.ctx()), cp.ERROR))

    def test_lod_rows_validate(self):
        ctx = self.ctx()
        ctx.__dict__["runtime_audit"] = {"spawns": [{"id": 0, "encounter": "e", "squad": "s", "unit": "characters\grunt\grunt",
                                                      "model": 208, "bsp": 0}]}
        actor = {"scene": "x10", "object_index": 0, "object_name": "crew_a", "lod": "low"}
        issues = cp.check_profile(self.profile(actor), ctx)
        self.assertEqual(self.codes(issues, cp.ERROR), [])
        self.assertNotIn("noop_row", self.codes(issues))
        self.assertIn("lod_unknown", self.codes(cp.check_profile(self.profile({**actor, "lod": "mid"}), ctx), cp.ERROR))
        biped = {"kind": "biped", "block_index": 0, "model_tag": 208, "pos": [1, 2, 3], "lod": "high"}
        issues = cp.check_profile(self.profile(placements=[biped]), ctx)
        self.assertEqual(self.codes(issues, cp.ERROR), [])
        self.assertNotIn("noop_row", self.codes(issues))
        self.assertIn("lod_unknown", self.codes(cp.check_profile(self.profile(placements=[{**biped, "lod": 7}]), ctx), cp.ERROR))
        spawn = {"id": 0, "encounter": "e", "squad": "s", "lod": "high"}
        issues = cp.check_profile(self.profile(spawns=[spawn]), ctx)
        self.assertEqual(self.codes(issues, cp.ERROR), [])
        self.assertNotIn("noop_row", self.codes(issues))
        self.assertNotIn("noop_row", self.codes(cp.check_profile(self.profile(spawns=[{**spawn, "model_tag": 208}]), ctx)))
        self.assertIn("lod_unknown", self.codes(cp.check_profile(self.profile(spawns=[{**spawn, "lod": "x"}]), ctx), cp.ERROR))

    def test_placement_cull_and_disabled_checks(self):
        box = {"kind": "scenery", "block_index": 1, "model_tag": 1001, "pos": [31, 31, 31]}
        issues = cp.check_profile(self.profile(placements=[{**box, "cull_distance": 25}]), self.ctx())
        self.assertEqual(self.codes(issues, cp.ERROR), [])
        self.assertIn("placement_culled", self.codes(issues, cp.INFO))
        self.assertNotIn("noop_row", self.codes(issues, cp.INFO))
        for bad in (0.01, 7000, "x", True):
            self.assertIn("cull_distance_invalid", self.codes(cp.check_profile(self.profile(placements=[{**box, "cull_distance": bad}]), self.ctx()), cp.ERROR), bad)
        issues = cp.check_profile(self.profile(placements=[{**box, "disabled": True, "cull_distance": 5}]), self.ctx())
        self.assertEqual(self.codes(issues, cp.ERROR), [])
        self.assertIn("placement_disabled", self.codes(issues, cp.INFO))
        self.assertIn("cull_on_disabled", self.codes(issues, cp.WARNING))
        self.assertIn("disabled_invalid", self.codes(cp.check_profile(self.profile(placements=[{**box, "disabled": 1}]), self.ctx()), cp.ERROR))
        door = {"kind": "machine", "block_index": 0, "model_tag": 900, "pos": [20, 20, 20], "disabled": True}
        self.assertIn("disabled_device", self.codes(cp.check_profile(self.profile(placements=[door]), self.ctx()), cp.ERROR))
        biped = {"kind": "biped", "block_index": 0, "model_tag": 208, "pos": [1, 2, 3], "disabled": True}
        self.assertNotIn("placement_not_in_campaign", self.codes(cp.check_profile(self.profile(placements=[biped]), self.ctx()), cp.WARNING))
        old = {"schema": 2, "actors": [], "placements": [{**box, "representation": "card", "cull_distance": 0, "disabled": False}]}
        up = cp.upgrade_profile(old)
        self.assertEqual((up["schema"], up["placements"][0]), (3, {**box, "representation": "card"}))


class CardStatusTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.assets = make_assets(Path(self.tmp.name) / "a10")

    def status(self, tag, scene=None, **kw):
        return cp.ProfileContext.from_assets(self.assets, object_models=OBJECT_MODELS).card_status(tag, scene)

    def test_states(self):
        self.assertEqual(self.status(169).state, cp.READY)
        self.assertEqual(self.status(1000).state, cp.NEEDS_STATIC_BAKE)
        self.assertEqual(self.status(390).state, cp.EXCLUDED)
        self.assertIn("excluded", self.status(390).reason)
        self.assertEqual(self.status(1001).state, cp.EXCLUDED)
        self.assertIn("opaque", self.status(1001).reason)
        self.assertEqual(self.status(31337).state, cp.EXCLUDED)
        self.assertEqual(self.status(208).state, cp.READY)              # no scene: static atlas only
        crew = self.status(208, "x10")                                  # every clip of (x10, 208) is baked
        self.assertEqual((crew.state, crew.clips_have, crew.clips_need, crew.bytes), (cp.READY, 2, 2, 91574 + 2 * 92150))
        self.assertEqual(self.status(208, "x20").state, cp.READY)      # no graph in x20
        self.assertEqual(self.status(402, "x10").state, cp.HERO_UNBAKED)
        self.assertEqual(self.status(402, 0).missing_clips, (0,))

    def test_missing_clip_needs_scripted_bake(self):
        write(self.assets / "campaign/scripted_impostors.json", [{"scene": 0, "model": 208, "clip": 0, "bytes": 92150}])
        status = self.status(208, "x10")
        self.assertEqual((status.state, status.missing_clips, status.clips_have), (cp.NEEDS_SCRIPTED_BAKE, (1,), 1))

    def test_hero_with_baked_clips_is_ready(self):
        write(self.assets / "campaign/scripted_impostors.json", [{"scene": 0, "model": 402, "clip": 0, "bytes": 92150}])
        self.assertEqual(self.status(402, "x10").state, cp.READY)

    def test_clip_crc_mismatch_means_needs_scripted_bake(self):
        model_blob = b"DCMD" + bytes(60)
        graph_blob = b"DCN2" + bytes(60)
        write(self.assets / "models.pak", self.pak(b"DCMP", {208: model_blob}))
        write(self.assets / "campaign/cinematic_anims.pak", self.pak(b"DCAP", {0 << 16 | 208: graph_blob}))
        write(self.assets / "campaign/scripted_impostors.pak", self.pak(b"DCSP", {
            0 << 24 | 0 << 16 | 208: self.dcia(zlib.crc32(graph_blob), zlib.crc32(model_blob)),
            0 << 24 | 1 << 16 | 208: self.dcia(zlib.crc32(graph_blob) ^ 1, zlib.crc32(model_blob))}))   # clip 1: stale graph
        status = self.status(208, "x10")
        self.assertEqual((status.state, status.missing_clips), (cp.NEEDS_SCRIPTED_BAKE, (1,)))
        write(self.assets / "campaign/scripted_impostors.pak", self.pak(b"DCSP", {
            0 << 24 | 0 << 16 | 208: self.dcia(zlib.crc32(graph_blob), zlib.crc32(model_blob)),
            0 << 24 | 1 << 16 | 208: self.dcia(zlib.crc32(graph_blob), zlib.crc32(model_blob))}))
        self.assertEqual(self.status(208, "x10").state, cp.READY)

    def test_stale_static_card_is_flagged_by_model_crc(self):
        model_blob = b"DCMD" + bytes(60)
        write(self.assets / "models.pak", self.pak(b"DCMP", {169: model_blob}))
        rows = impostors()
        rows[2] = {**rows[2], "model_crc": zlib.crc32(model_blob) ^ 5}
        write(self.assets / "impostors.json", rows)
        status = self.status(169)
        self.assertEqual((status.state, status.stale), (cp.READY, True))
        issues = cp.check_profile({**cp.default_profile(), "actors": []}, cp.ProfileContext.from_assets(self.assets))
        self.assertEqual(issues, [])
        rows[2]["model_crc"] = zlib.crc32(model_blob)
        write(self.assets / "impostors.json", rows)
        self.assertFalse(self.status(169).stale)

    @staticmethod
    def pak(magic, blobs):
        head = 8 + 12 * len(blobs)
        index, body = b"", b""
        for key, blob in blobs.items():
            index += struct.pack("<III", key, head + len(body), len(blob))
            body += blob
        return magic + struct.pack("<I", len(blobs)) + index + body

    @staticmethod
    def dcia(graph_crc, model_crc):
        return struct.pack("<4s4H5I", b"DCIA", 1, 10, 4, 8, 64, 32, 48, graph_crc, model_crc) + bytes(40)


class BudgetTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.assets = make_assets(Path(self.tmp.name) / "a10", cinematics=mixed_cinematics())
        self.ctx = cp.ProfileContext.from_assets(self.assets, object_models=OBJECT_MODELS)

    def test_per_bsp_numbers_use_real_atlas_and_clip_sizes(self):
        profile = cp.default_profile()
        cp.set_actor_override(profile, "x10", 0, "crew_a", None, None, "card")
        budget = cp.estimate_budget(profile, ctx=self.ctx)
        entry = next(s for s in budget["scenes"] if s["scene"] == "x10" and s["bsp"] == 1)
        by_tag = {m["tag"]: m for m in entry["card_models"]}
        self.assertEqual(by_tag[208]["bytes"], 91574 + 2 * 92150)   # static + every clip of the (x10, 208) graph
        self.assertNotIn(169, by_tag)                               # the bomber is a vehicle on Default: a model
        self.assertNotIn("vehicle", by_tag[208])
        self.assertEqual(entry["card_bytes"], 91574 + 2 * 92150)
        self.assertEqual(entry["mixed_models"], [208])
        self.assertEqual(entry["cap_bytes"], 4096 * 1024)
        self.assertEqual(entry["headroom_bytes"], entry["cap_bytes"] - entry["card_bytes"])
        self.assertFalse(entry["over_cap"])
        self.assertEqual(by_tag[208]["keys"], ["cs:x10:0"])
        self.assertEqual(budget["caps"], {"cinema_bytes": 4194304, "gameplay_bytes": 2097152, "reserve_bytes": 786432})
        # Card on the bomber is counted like any other card request
        cp.set_actor_override(profile, "x10", 1, "bomber", None, None, "card")
        entry = next(s for s in cp.estimate_budget(profile, ctx=self.ctx)["scenes"] if s["scene"] == "x10" and s["bsp"] == 1)
        by_tag = {m["tag"]: m for m in entry["card_models"]}
        self.assertEqual((by_tag[169]["bytes"], by_tag[169]["keys"]), (91574, ["cs:x10:1"]))
        self.assertEqual(entry["card_bytes"], 91574 * 2 + 2 * 92150)

    def test_default_profile_has_no_cards(self):
        budget = cp.estimate_budget(cp.default_profile(), ctx=self.ctx)
        for entry in budget["scenes"]:   # vehicles included: Default is the model for every kind
            self.assertEqual((entry["card_models"], entry["card_bytes"], entry["mixed_models"]), ([], 0, []), entry["bsp"])

    def test_model_swap_changes_what_is_counted(self):
        profile = cp.default_profile()
        cp.set_actor_override(profile, "x10", 0, "crew_a", 402, None, "card")   # swap to captain, card
        budget = cp.estimate_budget(profile, ctx=self.ctx)
        entry = next(s for s in budget["scenes"] if s["scene"] == "x10" and s["bsp"] == 1)
        self.assertIn(402, [m["tag"] for m in entry["card_models"]])
        self.assertEqual(entry["mixed_models"], [])

    def test_over_cap_is_a_warning_with_offending_keys(self):
        many = [{"scene": 0, "model": 208, "clip": i, "bytes": 92150} for i in range(60)]
        write(self.assets / "campaign/scripted_impostors.json", many)
        write(self.assets / "campaign/cinematic_anims.json", [{"scene": 0, "model": 208, "clips": [
            {"graph": 1, "name": str(i), "index": i, "frames": 10} for i in range(60)]}])
        profile = cp.default_profile()
        cp.set_actor_override(profile, "x10", 0, "crew_a", None, None, "card")
        ctx = cp.ProfileContext.from_assets(self.assets, object_models=OBJECT_MODELS)
        issues = cp.check_profile(profile, ctx)
        over = [i for i in issues if i.code == "card_budget_cap"]
        self.assertEqual(len(over), 1)
        self.assertEqual(over[0].severity, cp.WARNING)
        self.assertIn("cs:x10:0", over[0].keys)
        self.assertFalse([i for i in issues if i.severity == cp.ERROR])

    def gameplay_ctx(self, cinematics=True, big=3 * 1024 * 1024):
        """Assets where one carded scenery model (box 1000, in a10a) alone exceeds the 2 MB gameplay cap."""
        rows = impostors([{"tag": 1000, "name": "x", "side": 512, "bytes": big, "radius": 1.0}])
        assets = make_assets(Path(self.tmp.name) / "gp", impostors=rows, **({"cinematics": mixed_cinematics()} if cinematics else {}))
        write(assets / "placements.json", [{"id": "scenery:0", "kind": "scenery", "block_index": 0, "model_tag": 1000,
                                            "bsps": ["a10a"], "in_campaign": True}])
        return cp.ProfileContext.from_assets(assets, object_models=OBJECT_MODELS)

    def placement_profile(self, representation="card"):
        profile = cp.default_profile()
        profile["placements"] = [{"kind": "scenery", "block_index": 0, "name": "box_1", "pos": [30, 30, 30],
                                  "model_tag": 1000, "representation": representation}]
        return profile

    def test_placement_only_profile_gets_gameplay_budget_warnings(self):
        for cinematics in (True, False):   # the gameplay estimate must not depend on cinematics.bin
            with self.subTest(cinematics=cinematics):
                ctx = self.gameplay_ctx(cinematics)
                profile = self.placement_profile()
                self.assertEqual(profile["actors"], [])
                issues = cp.check_profile(profile, ctx)
                over = [i for i in issues if i.code == "card_budget_cap"]
                self.assertEqual(len(over), 1, [i.code for i in issues])
                self.assertIn("gameplay a10a", over[0].message)
                self.assertIn("scenery:0", " ".join(over[0].keys))
                self.assertFalse([i for i in issues if i.severity == cp.ERROR])

    def test_budget_is_skipped_for_empty_mesh_only_and_erroring_profiles(self):
        ctx = self.gameplay_ctx()
        budget_codes = {"card_budget_cap", "card_budget_tight"}
        self.assertFalse(budget_codes & {i.code for i in cp.check_profile(cp.default_profile(), ctx)})
        self.assertFalse(budget_codes & {i.code for i in cp.check_profile(self.placement_profile("mesh"), ctx)})
        bad = self.placement_profile("sprite")
        issues = cp.check_profile(bad, ctx)
        self.assertEqual([i.code for i in issues if i.severity == cp.ERROR], ["representation_unknown"])
        self.assertFalse(budget_codes & {i.code for i in issues})

    def test_real_pinned_budget(self):
        real = ROOT / "assets_build/a10"
        if not (real / "campaign/cinematics.bin").is_file() or not (ROOT / "assets_editable/dce-map-editor/project.json").is_file():
            self.skipTest("real assets or editor project not present")
        ctx = cp.ProfileContext.from_assets(real)
        if ctx.object_models is None:
            self.skipTest("object model map unavailable")
        pinned = cp.ProfileStore(real, read_only=True).build_profile()
        issues = cp.check_profile(pinned, ctx)
        self.assertFalse([i for i in issues if i.severity == cp.ERROR])
        # Every counted card is one the pinned profile asks for (no implicit vehicle cards); a mixed card + mesh model (the
        # x10-alt shape that aborted the cutscene) is reported, never an error. Which models those are is the user's data.
        requested = {cp.actor_key(r["scene"], r["object_index"]) for r in pinned["actors"] if r.get("representation") == "card"}
        scenes = cp.estimate_budget(pinned, ctx=ctx)["scenes"]
        self.assertTrue(any(s["scene"] == "x10" and s["bsp_name"] == "a10b" for s in scenes))
        for entry in scenes:
            self.assertTrue(set(entry["mixed_models"]) <= {m["tag"] for m in entry["card_models"]}, entry["bsp_name"])
            for model in entry["card_models"]:
                if model["name"] == "characters\cortana\cortana":
                    self.assertTrue(model["keys"], model)   # the port's default card (effective_actor), no profile row asks for it
                    continue
                self.assertTrue(model["keys"] and set(model["keys"]) <= requested, model)
            self.assertFalse(entry["over_cap"], entry["bsp_name"])


class HaloTests(unittest.TestCase):
    """Placement glow discs (profile `halo`): normalize, row and .pl bytes, the setter, upgrade and the validator."""
    VALID = {"brightness": 1.5, "size": 2.5, "feather": 0.25, "depth": 3.0, "hue": 90.0, "x": 0.5, "y": -1.0, "z": 2.0, "top": True}
    DEFAULTS = {"brightness": 1.0, "size": 1.0, "feather": 0.5, "depth": 0.0, "hue": 0.0, "x": 0.0, "y": 0.0, "z": 0.0, "top": False}
    BOX = {"kind": "scenery", "block_index": 1, "model_tag": 1001, "pos": [31, 31, 31]}   # the fixture scenery crate, unnamed

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.assets = make_assets(Path(self.tmp.name) / "a10", cinematics=mixed_cinematics())

    def ctx(self):
        return cp.ProfileContext.from_assets(self.assets, object_models=OBJECT_MODELS)

    def codes(self, issues, severity=None):
        return sorted(i.code for i in issues if severity in (None, i.severity))

    def test_absent_or_zero_brightness_is_no_halo(self):
        self.assertIsNone(cp.normalize_halo(None))
        self.assertIsNone(cp.normalize_halo({}))
        self.assertIsNone(cp.normalize_halo({"brightness": 0}))
        self.assertIsNone(cp.normalize_halo({"brightness": 0.0, "size": 3}))

    def test_full_dict_round_trips_unchanged(self):
        self.assertEqual(cp.normalize_halo(self.VALID), self.VALID)

    def test_partial_dict_fills_the_defaults(self):
        # the defaults normalize_halo fills in (cutscene_profiles.py: size 1.0, feather 0.5, the rest 0 / False)
        self.assertEqual(cp.normalize_halo({"brightness": 1.0}), self.DEFAULTS)

    def test_range_boundaries_are_accepted(self):
        top = {"brightness": cp.HALO_BRIGHT_MAX, "size": cp.HALO_SIZE_MAX, "feather": 1.0, "depth": cp.HALO_DEPTH_MAX,
               "hue": 360, "x": cp.HALO_OFFSET_MAX, "y": -cp.HALO_OFFSET_MAX, "z": 0}
        self.assertEqual(cp.normalize_halo(top)["hue"], 360.0)
        self.assertEqual(cp.normalize_halo({"brightness": 0.001, "feather": 0})["feather"], 0.0)

    def test_out_of_range_fields_raise(self):
        bad_values = (
            {"brightness": cp.HALO_BRIGHT_MAX + 0.1}, {"brightness": -0.5},
            {"brightness": 1, "size": cp.HALO_SIZE_MAX + 0.1}, {"brightness": 1, "size": -1},
            {"brightness": 1, "feather": -0.1}, {"brightness": 1, "feather": 1.1},
            {"brightness": 1, "depth": cp.HALO_DEPTH_MAX + 0.1}, {"brightness": 1, "depth": -1},
            {"brightness": 1, "hue": -1}, {"brightness": 1, "hue": 361},
            {"brightness": 1, "x": cp.HALO_OFFSET_MAX + 0.1}, {"brightness": 1, "y": -cp.HALO_OFFSET_MAX - 0.1},
            {"brightness": 1, "z": 1000},
        )
        for bad in bad_values:
            with self.assertRaises(ValueError, msg=bad):
                cp.normalize_halo(bad)

    def test_unknown_field_raises(self):
        with self.assertRaises(ValueError):
            cp.normalize_halo({"brightness": 1, "sparkle": 2})

    def test_non_dict_value_raises(self):
        for bad in ("bright", [1, 2], 5, True):
            with self.assertRaises(ValueError, msg=bad):
                cp.normalize_halo(bad)

    def test_non_number_and_non_bool_fields_raise(self):
        # bool is an int in Python: True / False are rejected for numeric fields, as normalize_offset rejects them
        for bad in ({"brightness": "bright"}, {"brightness": True}, {"brightness": 1, "hue": True},
                    {"brightness": 1, "size": "2"}, {"brightness": 1, "top": 1}, {"brightness": 1, "top": "yes"}):
            with self.assertRaises(ValueError, msg=bad):
                cp.normalize_halo(bad)

    def test_row_halo_returns_the_dict_or_none(self):
        self.assertIsNone(cp.row_halo(None))
        self.assertIsNone(cp.row_halo({}))
        self.assertEqual(cp.row_halo({"halo": self.VALID}), self.VALID)
        self.assertIsNone(cp.row_halo({"halo": {"brightness": 1, "sparkle": 2}}))   # invalid: swallowed, the validator reports it

    def test_halo_bytes_of_no_halo_is_sixteen_zero_bytes(self):
        self.assertEqual(cp.halo_bytes(None), bytes(16))
        self.assertEqual(cp.halo_bytes({}), bytes(16))

    def test_halo_bytes_decode_back_within_quantization(self):
        packed = cp.halo_bytes(self.VALID)
        self.assertEqual((len(packed), cp.HALO_STRUCT.size), (16, 16))
        brightness, size, feather, depth, hue, flags, reserved_a, reserved_b, x, y, z = cp.HALO_STRUCT.unpack(packed)
        self.assertEqual((reserved_a, reserved_b), (0, 0))
        decoded = {"brightness": brightness * cp.HALO_BRIGHT_MAX / 255, "size": size * cp.HALO_SIZE_MAX / 255,
                   "feather": feather / 255, "depth": depth * cp.HALO_DEPTH_MAX / 255, "hue": hue * 360.0 / 255,
                   "x": x * cp.OFFSET_UNIT, "y": y * cp.OFFSET_UNIT, "z": z * cp.OFFSET_UNIT, "top": bool(flags & 1)}
        steps = {"brightness": cp.HALO_BRIGHT_MAX / 255, "size": cp.HALO_SIZE_MAX / 255, "feather": 1 / 255,
                 "depth": cp.HALO_DEPTH_MAX / 255, "hue": 360.0 / 255, "x": 0.05, "y": 0.05, "z": 0.05}
        for key, step in steps.items():
            self.assertAlmostEqual(decoded[key], self.VALID[key], delta=step, msg=key)
        self.assertTrue(decoded["top"])
        self.assertEqual(cp.HALO_STRUCT.unpack(cp.halo_bytes(cp.normalize_halo({"brightness": 1})))[5], 0)   # top False: flag clear

    def test_setter_writes_the_halo_key_and_halo_none_removes_the_row(self):
        profile = cp.default_profile()
        cp.set_placement_override(profile, "scenery", 3, 1000, (0, 0, 0), None, halo=self.VALID)
        self.assertEqual(cp.placement_override(profile, "scenery", 3)["halo"], self.VALID)
        cp.set_placement_override(profile, "scenery", 3, 1000, (0, 0, 0), None, halo=None)   # nothing else set: row gone
        self.assertEqual(profile["placements"], [])

    def test_setter_halo_none_keeps_other_fields_of_the_row(self):
        profile = cp.default_profile()
        cp.set_placement_override(profile, "scenery", 3, 1000, (0, 0, 0), None, cull_distance=20, halo=self.VALID)
        cp.set_placement_override(profile, "scenery", 3, 1000, (0, 0, 0), None, cull_distance=20, halo=None)
        row = cp.placement_override(profile, "scenery", 3)
        self.assertEqual((row["cull_distance"], "halo" in row), (20.0, False))
        cp.set_placement_override(profile, "scenery", 3, 1000, (0, 0, 0), None, halo={})   # an empty dict is no halo
        self.assertNotIn("halo", cp.placement_override(profile, "scenery", 3))

    def test_upgrade_drops_an_empty_halo_and_keeps_a_real_one(self):
        old = {"schema": 3, "actors": [], "spawns": [], "placements": [
            {**self.BOX, "block_index": 0, "halo": {}},
            {**self.BOX, "block_index": 1, "halo": None},
            {**self.BOX, "block_index": 2, "halo": 0},
            {**self.BOX, "block_index": 3, "halo": self.VALID}]}
        up = cp.upgrade_profile(old)
        self.assertEqual([("halo" in r) for r in up["placements"]], [False, False, False, True])
        self.assertEqual(up["placements"][3]["halo"], self.VALID)

    def test_validator_reports_a_valid_halo_as_info(self):
        profile = cp.default_profile()
        cp.set_placement_override(profile, "scenery", 1, 1001, (31, 31, 31), None, halo=self.VALID)
        issues = cp.check_profile(profile, self.ctx())
        self.assertEqual(self.codes(issues, cp.ERROR), [])
        self.assertIn("halo_set", self.codes(issues, cp.INFO))
        self.assertNotIn("noop_row", self.codes(issues))

    def test_validator_reports_an_invalid_halo_as_error(self):
        profile = cp.default_profile()
        for bad in ({"brightness": 1, "hue": 9999}, {"brightness": 1, "sparkle": 1}, {"brightness": 2.5}):
            profile["placements"] = [{**self.BOX, "halo": bad}]   # bypasses the setter, as a hand-edited profile would
            self.assertIn("halo_invalid", self.codes(cp.check_profile(profile, self.ctx()), cp.ERROR), bad)

    def test_validator_warns_about_a_halo_on_a_removed_placement(self):
        profile = cp.default_profile()
        cp.set_placement_override(profile, "scenery", 1, 1001, (31, 31, 31), None, halo=self.VALID, disabled=True)
        issues = cp.check_profile(profile, self.ctx())
        self.assertEqual(self.codes(issues, cp.ERROR), [])
        self.assertIn("halo_on_disabled", self.codes(issues, cp.WARNING))
        self.assertNotIn("halo_set", self.codes(issues))


if __name__ == "__main__":
    unittest.main()

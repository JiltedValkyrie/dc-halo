"""Recommended Settings (tools/mapeditor/recommended): her pinned map versions and reflection choices ship with the repo.
A new profile starts from them (editor default folder only), Reset to source defaults still gives the OpenCE state, a fresh clone builds from them."""
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))
import cutscene_profiles as cp  # noqa: E402
import reflection_materials as rm  # noqa: E402
from test_cutscene_profiles import make_assets  # noqa: E402

SHIPPED = ROOT / "tools" / "mapeditor" / "recommended"
MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "d40")


class ShippedFilesTests(unittest.TestCase):
    def test_every_map_file_is_a_profile_with_an_id(self):
        for m in MAPS:
            raw = json.loads((SHIPPED / "profiles" / f"{m}.json").read_text(encoding="utf-8"))
            self.assertTrue(raw["id"], m)
            self.assertEqual(cp.recommended_file(m), SHIPPED / "profiles" / f"{m}.json")
        self.assertIsNone(cp.recommended_file("c20"))   # empty Source Default only: nothing shipped
        self.assertIsNone(cp.recommended_file(None))

    def test_shipped_profiles_are_her_saved_files_with_only_the_envelope_ours(self):
        """Her ruling 2026-11-08: "my saved file is always to be used as the recommended default settings for someone who clones the repo and builds from scratch".
        Nothing is stripped (a disabled spawn / biped stays disabled: File > Recommended Settings turns it off in her editor, a non-a10 bake still keeps it on, F-MAP-PIN-BAKE).
        The envelope is the tool's: name, a derived uuid5 id (so the button adds a fresh version), created_utc; tools/recommended_refresh.py writes it."""
        for p in sorted((SHIPPED / "profiles").glob("*.json")):
            raw = json.loads(p.read_text(encoding="utf-8"))
            self.assertEqual(raw["name"], "Recommended Settings", p.name)
            self.assertEqual(raw["id"][14], "5", f"{p.name}: id is a uuid5 derived from her version id")
            self.assertEqual(sorted(k for k in raw if k != "cameras"), ["actors", "baseline", "created_utc", "id", "name", "placements", "schema", "source_fingerprint", "spawns"], p.name)   # cameras: a10 only, her saved camera edits (2026-11-22)
            self.assertEqual(p.read_text(encoding="utf-8"), json.dumps(raw, indent=2, sort_keys=True) + "\n", p.name)   # the tool's format

    def test_the_a10_file_keeps_her_saved_departures(self):
        raw = json.loads((SHIPPED / "profiles" / "a10.json").read_text(encoding="utf-8"))
        by = {(r["kind"], r["block_index"]): r for r in raw["placements"]}
        for tank in (137, 138, 139):
            self.assertEqual(by[("scenery", tank)]["offset"], [-0.9, 0.0, 0.0])        # her oxy tanks at the Jeffrey hatch, 0.9 wu west
        for tank in (63, 64, 68):
            self.assertNotIn("offset", by[("scenery", tank)])                          # back at the scenario spot
        self.assertNotIn(("scenery", 181), by)                                         # bsp5_bank enabled as she re-enabled it
        self.assertEqual(sum(1 for r in raw["spawns"] if r.get("disabled")), 10)       # the 10 bridge / crossfire crew she turned off (11 until her 2026-11-22 save)
        tubes = [r for r in raw["placements"] if r.get("draw_off")]
        self.assertTrue(tubes)                                                         # she ticked Draw: off herself (cryotube machines, tag 1675), shipped as saved
        self.assertEqual({(r["kind"], r["model_tag"]) for r in tubes}, {("machine", 1675)})

    def test_no_local_path_or_user_name_in_shipped_json(self):
        bad = re.compile(r"[A-Za-z]:[\\/]|/Users/|/home/|" + "ji" + "lte", re.I)
        for p in SHIPPED.rglob("*.json"):
            self.assertIsNone(bad.search(p.read_text(encoding="utf-8")), p.name)


class SeedTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.assets = make_assets(self.root / "a10")
        self.project = self.root / "project"
        self.rid = json.loads((SHIPPED / "profiles" / "c10.json").read_text(encoding="utf-8"))["id"]

    def test_explicit_project_dir_is_never_seeded(self):
        store = cp.ProfileStore(self.assets, project_dir=self.project)
        self.assertIsNone(store.recommended_map)
        self.assertEqual([v["name"] for v in store.project["versions"]], ["Source Default"])

    def test_new_profile_starts_from_recommended_settings(self):
        store = cp.ProfileStore(self.assets, project_dir=self.project, recommended_map="c10")
        names = [v["name"] for v in store.project["versions"]]
        self.assertEqual(names, ["Source Default", cp.RECOMMENDED_NAME])
        self.assertEqual(store.project["build_version_id"], self.rid)
        self.assertEqual(store.project["working_version_id"], self.rid)
        self.assertEqual(json.loads((self.project / "working.json").read_text(encoding="utf-8"))["id"], self.rid)

    def test_option_off_starts_from_source_defaults(self):
        store = cp.ProfileStore(self.assets, project_dir=self.project, recommended_map="c10", use_recommended=False)
        self.assertEqual([v["name"] for v in store.project["versions"]], ["Source Default"])
        self.assertNotEqual(store.project["build_version_id"], self.rid)
        self.assertIsNotNone(store.ensure_recommended())   # still loadable on demand
        self.assertIn(cp.RECOMMENDED_NAME, [v["name"] for v in store.project["versions"]])

    def test_reset_to_source_defaults_returns_the_opence_state(self):
        store = cp.ProfileStore(self.assets, project_dir=self.project, recommended_map="c10")
        fresh = store.reset_defaults()
        self.assertEqual(fresh["actors"], [])
        self.assertEqual(fresh["placements"], [])
        self.assertEqual(json.loads((self.project / "working.json").read_text(encoding="utf-8"))["placements"], [])
        self.assertEqual(store.project["build_version_id"], self.rid)   # the pin and the saved version stay

    def test_existing_project_is_not_touched(self):
        cp.ProfileStore(self.assets, project_dir=self.project)
        before = {p.name: p.read_bytes() for p in self.project.rglob("*.json")}
        cp.ProfileStore(self.assets, project_dir=self.project, recommended_map="c10")
        self.assertEqual(before, {p.name: p.read_bytes() for p in self.project.rglob("*.json") if p.name in before})

    def test_fresh_clone_read_only_build_uses_recommended_and_writes_nothing(self):
        store = cp.ProfileStore(self.assets, read_only=True, project_dir=self.project, recommended_map="c10")
        self.assertFalse(self.project.exists())
        self.assertEqual(store.project["build_version_id"], self.rid)   # the fake assets here are not c10: the pin is read, not validated
        self.assertEqual(store.load_version(self.rid)["id"], self.rid)

    def test_read_only_without_recommended_still_fails(self):
        with self.assertRaises(FileNotFoundError):
            cp.ProfileStore(self.assets, read_only=True, project_dir=self.project)


class ReflectionFallbackTests(unittest.TestCase):
    def test_foreign_root_never_falls_back(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(rm.load("a10", tmp), rm.load("zzz", tmp))
            self.assertEqual(rm.load_global(tmp), {})

    def test_repo_root_falls_back_to_the_shipped_file_when_the_editor_folder_has_none(self):
        with tempfile.TemporaryDirectory() as tmp:
            shipped = Path(tmp) / "all_maps.json"
            shipped.write_text('{"names": {"x": true}}', encoding="utf-8")
            real = rm.SHIPPED
            rm.SHIPPED = Path(tmp)
            try:
                text = rm._read_file(Path(tmp) / "missing.json", "all_maps.json", None)
            finally:
                rm.SHIPPED = real
            self.assertIn('"x"', text)


if __name__ == "__main__":
    unittest.main()

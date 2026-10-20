"""Per material reflection opt-out: file API, the editor's path rule, converter hooks. Temp roots only."""
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bsp as cb  # noqa: E402
import reflection_materials as rm  # noqa: E402
from tools.mapeditor.paths import Paths  # noqa: E402

MODEL, SA, SB = "characters\\x\\x", "shaders\\a", "shaders\\b"


class Fake:
    path = "levels\\a30\\shaders\\metal"


class Temp(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)


class FileApi(Temp):
    def test_project_dir_matches_editor_paths(self):
        for m in ("a10", "a30", "a50"):
            self.assertEqual(rm.project_dir(m, self.root), Paths(self.root, m).profiles)

    def test_missing_and_corrupt_load_empty(self):
        self.assertEqual(rm.load("a10", self.root), {"version": 1, "models": {}, "bsp": {}})
        p = rm.file_path("a10", self.root)
        p.parent.mkdir(parents=True)
        p.write_text("{nope")
        self.assertEqual(rm.load("a10", self.root)["models"], {})

    def test_set_get_prune(self):
        rm.set_shader("a30", "model", MODEL, SA, False, self.root)
        rm.set_shader("a30", "bsp", "a30_a", "3:s", True, self.root)
        self.assertIs(rm.shader_override("a30", "model", MODEL, SA, self.root), False)
        self.assertIs(rm.shader_override("a30", "bsp", "a30_a", "3:s", self.root), True)
        self.assertIsNone(rm.shader_override("a30", "model", MODEL, SB, self.root))
        self.assertFalse(rm.enabled("a30", "model", MODEL, SA, True, self.root))
        self.assertTrue(rm.enabled("a30", "model", MODEL, SB, True, self.root))
        rm.set_shader("a30", "model", MODEL, SA, None, self.root)
        self.assertNotIn(MODEL, rm.load("a30", self.root)["models"])
        raw = rm.file_path("a30", self.root).read_bytes()
        self.assertTrue(raw.endswith(b"\n") and b"\r" not in raw)
        with self.assertRaises(ValueError):
            rm.set_shader("a30", "x", "k", "s", False, self.root)

    def test_apply_command(self):
        a = rm.apply_command("a30", "model", 12)
        self.assertIn("convert_models.py", a[1])
        self.assertEqual(a[a.index("--only-model") + 1], "12")
        b = rm.apply_command("a30", "bsp", "a30_a")
        self.assertIn("convert_bsp.py", b[1])
        self.assertEqual(b[-2:], ["--bsp", "a30_a"])


class Hooks(Temp):
    def test_session_opt_out_and_catalog_merge(self):
        rm.set_shader("a10", "model", MODEL, SA, False, self.root)
        s = rm.Session("a10", self.root)
        self.assertFalse(s.model_on(MODEL, SA))
        self.assertTrue(s.model_on(MODEL, SB))
        s.note_model(MODEL, SA)
        s.note_model(MODEL, SA)
        s.note_bsp("a10a", "2:s", "s (material 2)")
        s.write_catalog([MODEL, "other"], ["a10a"])
        path = rm.catalog_path("a10", self.root)
        self.assertEqual(json.loads(path.read_text()),
                         {"models": {MODEL: [SA]}, "bsp": {"a10a": [{"key": "2:s", "label": "s (material 2)"}]}})
        stamp = path.stat().st_mtime_ns
        s.write_catalog([MODEL])
        self.assertEqual(path.stat().st_mtime_ns, stamp)
        s2 = rm.Session("a10", self.root, use_file=False)   # an item rebuilt with nothing qualifying leaves the catalog, others stay
        self.assertTrue(s2.model_on(MODEL, SA))
        s2.write_catalog([MODEL])
        self.assertEqual(json.loads(path.read_text())["models"], {})
        self.assertIn("a10a", json.loads(path.read_text())["bsp"])

    def test_world_env_opt_out(self):
        cube = mock.Mock(index=7)
        n = {"perpendicular color": (1, 1, 1), "parallel color": (.5, .5, .5), "perpendicular brightness": 1.0, "parallel brightness": 1.0}
        key = "4:" + Fake.path
        rm.set_shader("a30", "bsp", "a30_a", key, False, self.root)
        with mock.patch.object(cb.er, "world_env_source", return_value=(n, cube)), mock.patch.object(cb, "REFLECT_SHORT", "a30_a"):
            with mock.patch.object(cb, "REFLECT", None):
                self.assertEqual(cb.world_env(Fake, 0, 4)[0], 7)
            sess = rm.Session("a30", self.root)
            with mock.patch.object(cb, "REFLECT", sess):
                self.assertEqual(cb.world_env(Fake, 0, 4), (cb.WORLD_ENV_NONE,) + (0.0,) * 8 + (0,))
                self.assertEqual(cb.world_env(Fake, 0, 5)[0], 7)
            self.assertEqual([e["key"] for e in sess.bsp["a30_a"]], [key, "5:" + Fake.path])

    def test_world_env_shared_rule(self):
        cube = mock.Mock(index=7)
        n = {"perpendicular color": (1, 1, 1), "parallel color": (.5, .5, .5), "perpendicular brightness": 1.0, "parallel brightness": 1.0}
        rm.set_global("metal", False, self.root)
        rm.set_shader("a30", "bsp", "a30_a", "5:" + Fake.path, True, self.root)
        with mock.patch.object(cb.er, "world_env_source", return_value=(n, cube)), mock.patch.object(cb, "REFLECT_SHORT", "a30_a"):
            with mock.patch.object(cb, "REFLECT", rm.Session("a30", self.root)):
                self.assertEqual(cb.world_env(Fake, 0, 4)[0], cb.WORLD_ENV_NONE)
                self.assertEqual(cb.world_env(Fake, 0, 5)[0], 7)
            with mock.patch.object(cb, "REFLECT", rm.Session("a30", self.root, use_file=False)):
                self.assertEqual(cb.world_env(Fake, 0, 4)[0], 7)


class SharedRule(Temp):
    def test_name_key(self):
        for text, want in (("levels\\a10\\shaders\\Panel Scuff", "panel scuff"), ("shaders/Panel Scuff", "panel scuff"),
                           ("4:levels\\a30\\shaders\\Metal", "metal"), ("Metal (material 12)", "metal"),
                           ("  metal (MATERIAL 3) ", "metal"), ("plain", "plain"), ("a\\b (material x)", "b (material x)")):
            self.assertEqual(rm.name_key(text), want, text)

    def test_set_global_rejects_an_empty_name(self):
        for bad in ("", "  "):
            with self.assertRaises(ValueError):
                rm.set_global(bad, True, self.root)
        self.assertFalse(rm.global_file_path(self.root).exists())

    def test_global_path_and_robustness(self):
        self.assertEqual(rm.global_file_path(self.root), self.root / "assets_editable" / "dce-map-editor" / "reflection_all_maps.json")
        self.assertEqual(rm.load_global(self.root), {})
        p = rm.global_file_path(self.root)
        p.parent.mkdir(parents=True)
        p.write_text("{nope")
        self.assertEqual(rm.load_global(self.root), {})
        p.write_text(json.dumps({"names": {"a": True, "b": 1, "c": False}}))
        self.assertEqual(rm.load_global(self.root), {"a": True, "c": False})
        p.write_text(json.dumps({"names": []}))
        self.assertEqual(rm.load_global(self.root), {})

    def test_set_global(self):
        rm.set_global("zz", False, self.root)
        rm.set_global("aa", True, self.root)
        raw = rm.global_file_path(self.root).read_bytes()
        self.assertTrue(raw.endswith(b"\n") and b"\r" not in raw)
        self.assertLess(raw.index(b'"aa"'), raw.index(b'"zz"'))
        self.assertIs(rm.global_override("zz", self.root), False)
        rm.set_global("zz", None, self.root)
        self.assertIsNone(rm.global_override("zz", self.root))
        self.assertEqual(rm.load_global(self.root), {"aa": True})

    def test_precedence_matrix(self):
        sk = "shaders\\Panel Scuff"
        for per in (None, True, False):
            for glob in (None, True, False):
                for default in (True, False):
                    with self.subTest(per=per, glob=glob, default=default):
                        rm.set_shader("a30", "model", MODEL, sk, per, self.root)
                        rm.set_global("panel scuff", glob, self.root)
                        want = default if per is None and glob is None else (per if per is not None else glob)
                        self.assertIs(rm.enabled("a30", "model", MODEL, sk, default, self.root), want)
                        src = "map" if per is not None else "all_maps" if glob is not None else "default"
                        self.assertEqual(rm.source("a30", "model", MODEL, sk, self.root), src)

    def test_session_shared_rule_never_creates(self):
        rm.set_global("panel scuff", False, self.root)
        rm.set_global("other", True, self.root)
        rm.set_shader("a30", "model", MODEL, "x\\Panel Scuff", True, self.root)
        rm.set_shader("a30", "bsp", "a30_a", "1:x\\Panel Scuff", True, self.root)
        s = rm.Session("a30", self.root)
        self.assertFalse(s.model_on(MODEL, "x\\PANEL SCUFF"))
        self.assertTrue(s.model_on(MODEL, "x\\Panel Scuff"))          # per-map True wins over the shared False
        self.assertFalse(s.bsp_on("a30_a", "2:y\\Panel Scuff"))
        self.assertTrue(s.bsp_on("a30_a", "1:x\\Panel Scuff"))
        self.assertTrue(s.model_on(MODEL, "x\\other"))                 # True only keeps; Session never adds anything
        s.note_model(MODEL, "x\\nothing")
        self.assertEqual(s.models, {MODEL: ["x\\nothing"]})
        with mock.patch.object(rm, "IGNORE", True):
            self.assertTrue(rm.Session("a30", self.root).model_on(MODEL, "x\\PANEL SCUFF"))
        self.assertTrue(rm.Session("a30", self.root, use_file=False).model_on(MODEL, "x\\PANEL SCUFF"))

    def test_no_files_no_change(self):
        s = rm.Session("a10", self.root)
        self.assertTrue(s.model_on(MODEL, SA) and s.bsp_on("a10a", "0:" + SA))

    def _build(self, m, cat, models=None, pak=True):
        d = self.root / "assets_build" / m
        d.mkdir(parents=True, exist_ok=True)
        if pak:
            (d / "models.pak").write_bytes(b"")
        (d / rm.CATALOG).write_text(json.dumps(cat))
        if models is not None:
            (d / "models.json").write_text(json.dumps(models))

    def test_affected_items(self):
        self._build("a30", {"models": {MODEL: ["s\\Metal", "s\\glass"]}, "bsp": {"a30_a": [{"key": "3:s\\Metal", "label": "Metal (material 3)"}, {"key": "4:s\\x", "label": "x"}]}})
        self._build("a50", {"models": {"m2": ["t\\METAL"]}, "bsp": {}})
        self._build("nopak", {"models": {"m3": ["s\\metal"]}}, pak=False)
        (self.root / "assets_build" / "empty").mkdir()
        got = rm.affected_items("metal", self.root)
        self.assertEqual(got, [dict(map="a30", scope="model", key=MODEL, shader_key="s\\Metal"),
                               dict(map="a30", scope="bsp", key="a30_a", shader_key="3:s\\Metal"),
                               dict(map="a50", scope="model", key="m2", shader_key="t\\METAL")])
        self.assertEqual(rm.affected_items("metal", self.root, maps=["a50"]), got[2:])
        self.assertEqual(rm.affected_items("nothing", self.root), [])
        self.assertEqual(rm.affected_items("metal", self.root / "none"), [])

    def test_apply_commands(self):
        self._build("a30", {}, models=[{"tag": 12, "name": MODEL}])
        items = [dict(map="a30", scope="model", key=MODEL, shader_key="a"), dict(map="a30", scope="model", key=MODEL, shader_key="b"),
                 dict(map="a30", scope="bsp", key="a30_a", shader_key="1:a"), dict(map="a30", scope="bsp", key="a30_a", shader_key="2:a"),
                 dict(map="a30", scope="model", key="ghost", shader_key="a"), dict(map="a50", scope="model", key=MODEL, shader_key="a")]
        cmds, skipped = rm.apply_commands(items, self.root)
        self.assertEqual(cmds, [rm.apply_command("a30", "model", 12), rm.apply_command("a30", "bsp", "a30_a")])
        self.assertEqual(len(skipped), 2)
        self.assertIn("ghost", skipped[0])
        self.assertIn("no models.json", skipped[1])
        self.assertEqual(rm.apply_commands([], self.root), ([], []))


if __name__ == "__main__":
    unittest.main()

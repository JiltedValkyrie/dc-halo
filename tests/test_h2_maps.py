"""tools/assets/h2_maps.py: every Halo 2 map the build reads is pulled from HALO2_XISO into export/h2/maps, once, with a clear stop for a map the disc lacks."""
import os
import re
import sys
import tempfile
import types
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import h2_maps as hm  # noqa: E402

NAMES = ("a.map", "b.map", "c.map")


def disc_folder(root, names, sub="maps"):
    for n in names:
        p = Path(root) / sub / n if sub else Path(root) / n
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(n.encode() * 10)
    return Path(root)


class EnsureTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.dest = self.root / "export"
        patch = mock.patch.dict(os.environ, {"DCE_H2_MAPS": ""})
        patch.start()
        self.addCleanup(patch.stop)

    def test_extracts_every_map_from_an_extracted_disc_folder(self):
        disc = disc_folder(self.root / "disc", NAMES)
        there, done, missing = hm.ensure(disc, self.dest, NAMES)
        self.assertEqual((there, done, missing), ([], list(NAMES), []))
        self.assertEqual((self.dest / "b.map").read_bytes(), b"b.map" * 10)
        self.assertFalse(list(self.dest.glob("*.part")))

    def test_disc_top_folder_without_maps_dir_works(self):
        disc = disc_folder(self.root / "disc", NAMES, sub="")
        self.assertEqual(hm.ensure(disc, self.dest, NAMES)[1], list(NAMES))

    def test_second_run_is_idempotent_and_needs_no_disc(self):
        hm.ensure(disc_folder(self.root / "disc", NAMES), self.dest, NAMES)
        before = {p.name: p.stat().st_mtime_ns for p in self.dest.iterdir()}
        with mock.patch.dict(os.environ, {"HALO2_XISO": ""}):
            self.assertEqual(hm.ensure(None, self.dest, NAMES), (list(NAMES), [], []))
        self.assertEqual(before, {p.name: p.stat().st_mtime_ns for p in self.dest.iterdir()})

    def test_only_the_missing_maps_are_extracted(self):
        self.dest.mkdir()
        (self.dest / "a.map").write_bytes(b"mine")
        there, done, _ = hm.ensure(disc_folder(self.root / "disc", NAMES), self.dest, NAMES)
        self.assertEqual((there, done), (["a.map"], ["b.map", "c.map"]))
        self.assertEqual((self.dest / "a.map").read_bytes(), b"mine")   # never overwritten

    def test_a_map_in_a_dce_h2_maps_folder_counts_as_present(self):
        other = self.root / "other"
        other.mkdir()
        (other / "a.map").write_bytes(b"x")
        with mock.patch.dict(os.environ, {"DCE_H2_MAPS": str(other)}):
            there, done, _ = hm.ensure(disc_folder(self.root / "disc", NAMES), self.dest, NAMES)
        self.assertEqual((there, done), (["a.map"], ["b.map", "c.map"]))
        self.assertFalse((self.dest / "a.map").exists())

    def test_a_map_the_disc_lacks_is_reported_by_name_and_the_rest_still_extracted(self):
        disc = disc_folder(self.root / "disc", ("a.map", "c.map"))
        there, done, missing = hm.ensure(disc, self.dest, NAMES)
        self.assertEqual((done, missing), (["a.map", "c.map"], ["b.map"]))
        with mock.patch.object(hm, "ensure", return_value=(there, done, missing)), mock.patch("sys.stderr") as err:
            self.assertEqual(hm.main([]), 1)
        self.assertIn("b.map", "".join(c.args[0] for c in err.write.call_args_list))

    def test_no_disc_set_stops_with_the_names(self):
        with mock.patch.dict(os.environ, {"HALO2_XISO": ""}), self.assertRaises(SystemExit) as stop:
            hm.ensure(None, self.dest, NAMES)
        self.assertIn("HALO2_XISO", str(stop.exception))
        self.assertIn("a.map", str(stop.exception))

    def test_xiso_image_is_read_in_chunks_into_part_then_renamed(self):
        data = {"maps/a.map": bytes(range(256)) * 40}

        class FakeIso:
            def __init__(self, path):
                pass

            def find(self, path):
                if path not in data:
                    raise FileNotFoundError(path)
                return 7, len(data[path])

            def _read(self, start, size, rel=0):
                return data["maps/a.map"][rel:rel + size]

        image = self.root / "h2.iso"
        image.write_bytes(b"x")
        with mock.patch.dict(sys.modules, {"xiso": types.SimpleNamespace(XIso=FakeIso)}), mock.patch.object(hm, "CHUNK", 1000):
            there, done, missing = hm.ensure(image, self.dest, ("a.map", "b.map"))
        self.assertEqual((done, missing), (["a.map"], ["b.map"]))
        self.assertEqual((self.dest / "a.map").read_bytes(), data["maps/a.map"])
        self.assertFalse(list(self.dest.glob("*.part")))

    def test_a_short_disc_read_stops_and_leaves_no_map(self):
        class ShortIso:
            def __init__(self, path):
                pass

            def find(self, path):
                return 7, 5000

            def _read(self, start, size, rel=0):
                return b"x" * (size if rel < 2000 else 10)

        image = self.root / "h2.iso"
        image.write_bytes(b"x")
        with mock.patch.dict(sys.modules, {"xiso": types.SimpleNamespace(XIso=ShortIso)}), mock.patch.object(hm, "CHUNK", 1000):
            with self.assertRaises(SystemExit) as stop:
                hm.ensure(image, self.dest, ("a.map",))
        self.assertIn("ends early", str(stop.exception))
        self.assertEqual(list(self.dest.iterdir()), [])


class ConvertTests(unittest.TestCase):
    """convert(): the arena conversions and the gallery sky, each skipped when its output exists (the converters are run by a fake)."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.assets = Path(self.tmp.name) / "assets_build"
        self.maps = Path(self.tmp.name) / "maps"
        self.calls = []

    def fake(self, make=True, code=0):
        def run(argv, env=None):
            self.calls.append((argv, env))
            if make and not code:
                if "convert_h2bsp.py" in argv[1]:
                    out = Path(argv[argv.index("--out") + 1])
                    out.mkdir(parents=True, exist_ok=True)
                    (out / (argv[2][:-4] + ".dcb")).write_bytes(b"x")
                    if "--objects" in argv:
                        (out / (argv[2][:-4] + ".objects.dcb")).write_bytes(b"x")
                    (out / (argv[2][:-4] + ".h2b.json")).write_bytes(b"{}")
                else:
                    out = Path(argv[argv.index("--output") + 1])
                    out.mkdir(parents=True, exist_ok=True)
                    (out / (hm.THEME_NAME if "extract-h2-music" in argv[1] else hm.SKY_NAME)).write_bytes(b"x")
            return types.SimpleNamespace(returncode=code)
        return run

    def test_makes_the_arenas_then_the_sky_with_the_documented_arguments(self):
        made = hm.convert(self.assets, self.maps, run=self.fake())
        self.assertEqual(made, [*hm.ARENAS, "gallery sky", "gallery theme"])
        arenas = [c[0] for c in self.calls[:len(hm.ARENAS)]]
        self.assertEqual([a[2] for a in arenas], [n + ".map" for n in hm.ARENAS])
        self.assertEqual(arenas[0][3:], ["--out", str(self.assets / "h2" / "lockout")])   # docs/archive/multiplayer/H2B_WAR_GAMES.md: map + --out, plain level
        self.assertEqual(arenas[2][3:], ["--out", str(self.assets / "h2" / "midship"), "--objects"])   # #499: Midship (mp_maps.MP_H2_OBJECTS) also as the objects variant
        self.assertEqual(self.calls[len(hm.ARENAS)][0][2:], ["--output", str(self.assets / "menu")])
        self.assertTrue(self.calls[len(hm.ARENAS) + 1][0][1].endswith("extract-h2-music.py") and self.calls[len(hm.ARENAS) + 1][0][2:] == ["--output", str(self.assets / "menu")])
        self.assertTrue(all(str(self.maps) in c[1]["DCE_H2_MAPS"] for c in self.calls))

    def test_second_run_converts_nothing(self):
        hm.convert(self.assets, self.maps, run=self.fake())
        self.calls.clear()
        self.assertEqual(hm.convert(self.assets, self.maps, run=self.fake()), [])
        self.assertEqual(self.calls, [])

    def test_only_the_missing_product_is_made(self):
        (self.assets / "h2" / "midship").mkdir(parents=True)
        (self.assets / "h2" / "midship" / "midship.dcb").write_bytes(b"mine")
        (self.assets / "h2" / "midship" / "midship.h2b.json").write_bytes(b"{}")
        (self.assets / "h2" / "midship" / "midship.objects.dcb").write_bytes(b"mine too")
        self.assertNotIn("midship", hm.convert(self.assets, self.maps, run=self.fake()))
        self.assertEqual((self.assets / "h2" / "midship" / "midship.dcb").read_bytes(), b"mine")

    def test_a_plain_midship_is_converted_again_for_its_objects(self):
        """#499: a tree converted before Midship staged its placed objects has the report but no .objects.dcb: made again."""
        (self.assets / "h2" / "midship").mkdir(parents=True)
        (self.assets / "h2" / "midship" / "midship.dcb").write_bytes(b"plain")
        (self.assets / "h2" / "midship" / "midship.h2b.json").write_bytes(b"{}")
        made = hm.convert(self.assets, self.maps, run=self.fake())
        self.assertIn("midship", made)
        self.assertTrue((self.assets / "h2" / "midship" / "midship.objects.dcb").is_file())

    def test_a_failed_or_empty_conversion_stops_naming_the_step(self):
        for kwargs in ({"code": 3}, {"make": False}):
            with self.assertRaises(SystemExit) as stop:
                hm.convert(self.assets, self.maps, run=self.fake(**kwargs))
            self.assertIn("lockout", str(stop.exception))

    def test_an_arena_that_died_after_its_dcb_is_converted_again(self):
        half = self.assets / "h2" / "lockout"
        half.mkdir(parents=True)
        (half / "lockout.dcb").write_bytes(b"half")   # the converter writes the .dcb first, the report last
        made = hm.convert(self.assets, self.maps, run=self.fake())
        self.assertIn("lockout", made)
        self.assertTrue((half / "lockout.h2b.json").is_file())

    def test_dce_h2_maps_folders_come_before_the_export_cache(self):
        with mock.patch.dict(os.environ, {"DCE_H2_MAPS": "first"}):
            hm.convert(self.assets, self.maps, run=self.fake())
        self.assertEqual(self.calls[0][1]["DCE_H2_MAPS"].split(os.pathsep), ["first", str(self.maps)])

    def test_the_real_converters_take_the_arguments_convert_passes(self):
        import subprocess
        for script, args in (("convert_h2bsp.py", ["x.map", "--out", "o"]), ("export_h2_sky.py", ["--output", "o"]), ("../extract-h2-music.py", ["--output", "o"])):
            out = subprocess.run([sys.executable, str(ROOT / "tools" / "assets" / script), "--help"], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, script)
            for flag in [a for a in args if a.startswith("--")]:
                self.assertIn(flag, out.stdout, script)

    def test_the_cli_extracts_then_converts_unless_told_not_to(self):
        with mock.patch.object(hm, "ensure", return_value=([], [], [])), mock.patch.object(hm, "convert", return_value=[]) as conv:
            self.assertEqual(hm.main(["--no-convert"]), 0)
            conv.assert_not_called()
            self.assertEqual(hm.main([]), 0)
            conv.assert_called_once()


class ListAndWiringTests(unittest.TestCase):
    def test_list_covers_the_maps_the_build_sources_name(self):
        read = lambda rel: (ROOT / rel).read_text(encoding="utf-8")
        named = set(re.findall(r'"([a-z0-9_]+\.map)"', read("tools/assets/h2map.py").split("SHARED = ")[1].split("\n")[0]))
        named |= set(re.findall(r'"([a-z0-9_]+\.map)"', read("tools/assets/h2_chief.py").split("NEEDED = ")[1].split("\n")[0]))
        named |= set(re.findall(r'"([0-9a-z_]+\.map)", "objects', read("tools/assets/h2_cortana_anims.py")))
        named |= set(re.findall(r'^MAP = "([a-z0-9_]+\.map)"', read("tools/assets/export_h2_sky.py"), re.M))
        arenas = read("tools/assets/arena_bake.py").split("H2_ARENAS = ")[1].split("\n")[0]
        named |= {k + ".map" for k in re.findall(r'"([a-z]+)": \(\(', arenas)}
        named |= {k + ".map" for k in re.findall(r'"([a-z]+)": "hangemhigh"', read("tools/assets/mp_maps.py"))}
        self.assertGreaterEqual(len(named), 10)
        self.assertEqual(sorted(named - set(hm.H2_MAPS)), [])
        self.assertEqual(len(set(hm.H2_MAPS)), len(hm.H2_MAPS))

    def test_launcher_and_build_script_run_it_before_any_bake(self):
        launcher = (ROOT / "launcher" / "launcher.py").read_text(encoding="utf-8")
        self.assertLess(launcher.index("--prepare-map"), launcher.index('"h2_maps.py"'))
        self.assertLess(launcher.index('"h2_maps.py"'), launcher.index("extract-menu-audio.py"))
        ps1 = (ROOT / "tools" / "build-game.ps1").read_text(encoding="utf-8")
        self.assertLess(ps1.index("& $py $h2prep --prepare-map"), ps1.index("& $py $h2maps"))
        self.assertLess(ps1.index("& $py $h2maps"), ps1.index("& $py $h2prep --no-preview --out $fresh"))


if __name__ == "__main__":
    unittest.main()

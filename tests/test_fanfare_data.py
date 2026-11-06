"""F-GRUNT-BIRTHDAY (#23): the skull fanfare, the Halo 2 Grunt Birthday Party sound, baked into the sfx pak of the ten campaign maps by tools/assets/fanfare_audio.py.
The data file holds the ADPCM (the build decodes it and reads no other source), the wrapper appends it without `cls` / `src_*` keys (sfx_areas.rates_sizer
keeps the size), the tagindex row is found by name, PICKUP_SOUNDS pins it. Nothing here reads the real assets_build."""
import base64
import hashlib
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))
import build_map  # noqa: E402
import custom_models as cm  # noqa: E402
import fanfare_audio as ff  # noqa: E402
import sfx_areas  # noqa: E402
import verify_build_inputs as vbi  # noqa: E402

NAME = "sound\\sfx\\ui\\grunt_birthday_party"
HOOK_LANDED = True   # flip with Senior's src/level.c hook: test_the_level_name_matches then REQUIRES the name in level.c
CAMPAIGN = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")


class Data(unittest.TestCase):
    def test_the_data_file_is_the_untrimmed_clip(self):
        d, adpcm = ff.load()
        self.assertEqual(d["sound"], NAME)
        self.assertEqual((d["rate"], d["channels"], d["samples"]), (11025, 1, 29106))   # 2.64 s at 11025 Hz, mono
        self.assertEqual(len(adpcm), d["samples"] // 2)   # AICA ADPCM: 4 bits a sample
        self.assertEqual(len(adpcm), 14553)
        self.assertEqual(-(-len(adpcm) // 32) * 32, 14560)
        self.assertEqual(hashlib.sha256(adpcm).hexdigest(), d["sha256"])
        self.assertEqual(base64.b64decode(d["adpcm_b64"]), adpcm)
        self.assertTrue(d["_comment"])

    def test_no_other_source_is_read(self):
        text = (ROOT / "tools/assets/fanfare_audio.py").read_text(encoding="utf-8")
        for needle in ("import/", "import\\", "ffmpeg", "subprocess"):
            self.assertNotIn(needle, text)


class Wrapper(unittest.TestCase):
    def fixture(self, rows):
        t = Path(tempfile.mkdtemp(prefix="fanfare_"))
        (t / "audio").mkdir()
        (t / "audio" / "sfx.bin").write_bytes(b"\1" * 100)
        (t / "audio" / "audio_manifest.json").write_text(json.dumps({"map": "x", "entries": [
            dict(sound="a", tag=1, perm="p", gain=1.0, skip=0.0, pak="sfx", offset=0, size=100, rate=22050, channels=1, samples=200, rms=1, peak=2, cls=3, src_rate=22050, src_samples=200)]}))
        (t / "tagindex.bin").write_bytes(cm.write_tagindex(rows))
        return t

    def test_appends_the_entry_and_the_row(self):
        t = self.fixture([(b"!dns", "a", 1), (b"mtib", "b", 1)])
        e = ff.apply(t / "audio", t / "tagindex.bin")
        self.assertEqual(e["tag"], 2)
        self.assertEqual(e["size"], 14553)
        self.assertEqual(e["offset"], 128)   # 100 B padded to 32
        self.assertFalse({"cls", "src_rate", "src_samples"} & set(e))
        self.assertEqual((t / "audio" / "sfx.bin").stat().st_size, 128 + 14553)
        rows = cm.read_tagindex((t / "tagindex.bin").read_bytes())
        self.assertEqual(rows[2], (b"!dns", NAME, 1))
        manifest = json.loads((t / "audio" / "audio_manifest.json").read_text())
        self.assertEqual([x["sound"] for x in manifest["entries"]], ["a", NAME])

    def test_the_row_is_found_by_name_on_a_rerun(self):
        t = self.fixture([(b"!dns", "a", 1)])
        ff.apply(t / "audio", t / "tagindex.bin")
        rows = cm.read_tagindex((t / "tagindex.bin").read_bytes()) + [(b"edom", "terminal", 1)]   # ff-terminal appends after it
        (t / "tagindex.bin").write_bytes(cm.write_tagindex(rows))
        e = ff.apply(t / "audio", t / "tagindex.bin")
        rows = cm.read_tagindex((t / "tagindex.bin").read_bytes())
        self.assertEqual([r[1] for r in rows].count(NAME), 1)
        self.assertEqual(e["tag"], 1)
        manifest = json.loads((t / "audio" / "audio_manifest.json").read_text())
        self.assertEqual(sum(1 for x in manifest["entries"] if x["sound"] == NAME), 1)

    def test_the_size_survives_the_rate_sizer(self):
        t = self.fixture([(b"!dns", "a", 1)])
        e = ff.apply(t / "audio", t / "tagindex.bin")
        size_of = sfx_areas.rates_sizer({}, {}, 22050)   # no `cls` in the meta: the entry keeps its size at any class rate
        self.assertEqual(size_of({"size": e["size"]}, e), 14553)


class Wiring(unittest.TestCase):
    def test_pinned_by_name(self):
        self.assertIn(NAME, sfx_areas.PICKUP_SOUNDS)

    def test_every_campaign_map_runs_the_wrapper(self):
        for name in CAMPAIGN:
            if name == "a10":
                self.assertEqual(build_map.A10_STEPS["audio"], ["tools/assets/fanfare_audio.py"])
            else:
                self.assertEqual(build_map.steps(name)["audio"][0], "tools/assets/fanfare_audio.py", name)

    def test_the_stale_step_names_the_wrapper_and_the_json(self):
        files = vbi.STEP_SOURCES["audio"]
        self.assertEqual(set(files), {"tools/audio/convert_audio.py", "tools/assets/fanfare_audio.py", "tools/audio/data/grunt_birthday_party.json"})
        self.assertIn(("tagindex.bin", "audio"), vbi.STEP_OUTPUTS)

    def test_a_rebake_of_audio_runs_sfx_after_it(self):
        for name in ("a10", "c40"):
            self.assertEqual(vbi.rebake_steps(name, ["audio"])[0], "audio", name)

    def test_the_level_name_matches(self):
        src = (ROOT / "src/level.c").read_text(encoding="utf-8")
        if not HOOK_LANDED and "grunt_birthday_party" not in src:
            self.skipTest("SKIPPED LOUDLY: Senior's hook (src/level.c pickup_sounds_find names[4]) has not landed; set HOOK_LANDED = True in this file with it, then this test REQUIRES the name")
        self.assertIn(NAME.replace("\\", "\\\\"), src)   # the C literal of the same name


class Stale(unittest.TestCase):
    def built(self, rows, tag):
        t = Path(tempfile.mkdtemp(prefix="fanfare_built_"))
        (t / "c40" / "audio").mkdir(parents=True)
        (t / "c40" / "tagindex.bin").write_bytes(cm.write_tagindex(rows))
        (t / "c40" / "audio" / "audio_manifest.json").write_text(json.dumps({"entries": [dict(sound=NAME, tag=tag, pak="sfx")]}))
        return t

    def test_a_row_that_is_there_is_not_stale(self):
        t = self.built([(b"!dns", "a", 1), (b"!dns", NAME, 1)], 1)
        self.assertEqual(vbi.fanfare_problem(t, "c40"), "")

    def test_a_dropped_row_is_stale(self):
        t = self.built([(b"!dns", "a", 1)], 1)   # a models rebake sliced the row off
        self.assertIn("no fanfare row", vbi.fanfare_problem(t, "c40"))
        self.assertIn("audio", vbi.stale_bake_steps(t, "c40", ROOT))

    def test_an_imported_actor_on_the_tag_is_stale(self):
        t = self.built([(b"!dns", "a", 1), (b"edom", "imported actor", 1), (b"!dns", NAME, 1)], 1)   # the manifest points at tag 1, now an actor
        self.assertIn("tag 2", vbi.fanfare_problem(t, "c40"))

    def test_a_manifest_without_the_entry_is_stale(self):
        t = self.built([(b"!dns", NAME, 1)], 0)
        (t / "c40" / "audio" / "audio_manifest.json").write_text(json.dumps({"entries": []}))
        self.assertIn("no fanfare entry", vbi.fanfare_problem(t, "c40"))

    def test_a_changed_data_file_is_stale(self):
        root = Path(tempfile.mkdtemp(prefix="fanfare_root_"))
        for rel in vbi.STEP_SOURCES["audio"]:
            (root / rel).parent.mkdir(parents=True, exist_ok=True)
            (root / rel).write_bytes((ROOT / rel).read_bytes())
        t = self.built([(b"!dns", NAME, 1)], 0)
        self.assertTrue(vbi.record_step(t / "c40", "audio", root=root))
        self.assertNotIn("audio", vbi.stale_bake_steps(t, "c40", root))
        (root / "tools/audio/data/grunt_birthday_party.json").write_text("{}")
        self.assertIn("audio", vbi.stale_bake_steps(t, "c40", root))

    def test_convert_audio_is_a_source(self):
        self.assertIn("tools/audio/convert_audio.py", vbi.STEP_SOURCES["audio"])

    def test_a_tags_or_custom_models_rebake_reruns_the_audio_chain_in_order(self):
        for name in ("a10", "c40"):
            for step in ("tags", "custom-models"):
                got = vbi.rebake_steps(name, [step])
                self.assertIn("audio", got, (name, step))
                self.assertEqual(got[-1] if name == "a10" else got[got.index("sfx")], "sfx", (name, step))   # sfx closes the audio chain
                self.assertLess(got.index("audio"), got.index("sfx"), (name, step))
                if "custom-models" in got:
                    self.assertLess(got.index("custom-models"), got.index("audio"), (name, step))

    def test_only_a10_reruns_audio_after_models_or_bitmaps(self):
        self.assertIn("audio", vbi.rebake_steps("a10", ["models"]))   # custom_models.apply slices the tagindex there
        self.assertNotIn("audio", vbi.rebake_steps("c40", ["models"]))   # convert_models leaves the tagindex alone

    def test_the_audio_chain_follows_convert_audio(self):
        chain = vbi.rebake_steps("c40", ["audio"])
        self.assertEqual(chain[0], "audio")
        self.assertEqual(chain[-1], "sfx")
        for later in ("stitch-music", "dialogue", "aivox", "ambient"):   # convert_audio rewrites the whole audio folder
            self.assertIn(later, chain)


class Chains(unittest.TestCase):
    def test_hangemhigh_h2_ambience_is_in_the_audio_chain(self):
        import build_map
        self.assertIn("h2-ambience", vbi.AUDIO_REBAKE.split(","))
        table = build_map.steps("hangemhigh")
        self.assertIn("h2-ambience", table)
        chain = vbi.audio_chain("hangemhigh")
        self.assertEqual(chain[0], "audio")
        self.assertEqual(chain[-1], "sfx")
        self.assertIn("h2-ambience", chain)
        self.assertLess(chain.index("ambient"), chain.index("h2-ambience"))

    def test_audio_with_vehicle_audio_runs_sfx_last(self):
        for name in ("a10", "c40"):
            for steps in (["audio", "vehicle-audio"], ["tags", "vehicle-audio"]):
                got = vbi.rebake_steps(name, steps)
                self.assertEqual(got[0] if "tags" not in steps else got[0], "audio", (name, steps))
                self.assertEqual(got[-1] if name == "a10" else got[got.index("sfx")], "sfx", (name, steps))
                self.assertLess(got.index("vehicle-audio"), got.index("sfx"), (name, steps))
                self.assertEqual(got.count("sfx"), 1)
                self.assertLess(got.index("audio"), got.index("vehicle-audio"), (name, steps))

    def test_vehicle_audio_alone_is_vehicle_audio_then_sfx(self):
        for name in ("a10", "c40"):
            self.assertEqual(vbi.rebake_steps(name, ["vehicle-audio"]), ["vehicle-audio", "sfx"], name)

    def test_only_a_missing_import_falls_back(self):
        from unittest import mock
        with mock.patch.dict(sys.modules, {"build_map": None}):   # ImportError on import
            self.assertEqual(vbi.audio_chain("c40"), ["audio", "sfx"])

    def test_the_profile_hint_names_the_maps_own_chain(self):
        self.assertIn("rebake_cmd(name, ['audio'])", (ROOT / "tools/verify_build_inputs.py").read_text(encoding="utf-8"))


class Corrupt(unittest.TestCase):
    def test_a_missing_or_bad_file_is_a_named_exit(self):
        from unittest import mock
        for text in (None, "{", "{}", json.dumps({"adpcm_b64": "!!"})):
            fake = Path(tempfile.mkdtemp(prefix="fanfare_data_")) / "grunt_birthday_party.json"
            if text is not None:
                fake.write_text(text)
            with mock.patch.object(ff, "DATA", fake):
                with self.assertRaises(SystemExit) as cm_:
                    ff.load()
            self.assertIn("grunt_birthday_party.json", str(cm_.exception))

    def test_a_wrong_shape_is_refused(self):
        from unittest import mock
        d, adpcm = ff.load()
        for key, value in (("samples", 29104), ("rate", 22050), ("channels", 2)):
            bad = dict(d, **{key: value})
            fake = Path(tempfile.mkdtemp(prefix="fanfare_data_")) / "grunt_birthday_party.json"
            fake.write_text(json.dumps(bad))
            with mock.patch.object(ff, "DATA", fake):
                with self.assertRaises(SystemExit, msg=key):
                    ff.load()


if __name__ == "__main__":
    unittest.main()

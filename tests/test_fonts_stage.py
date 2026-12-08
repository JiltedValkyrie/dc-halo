"""A staged disc always has its font paks (Lead 2026-11-13: a stage-only build had no dossier_fonts_ru.pak): build_map.stage_a10_disc runs
convert_fonts.py --if-stale first; the stamp (assets_build/menu/fonts_stamp.json, PC only) skips it when the inputs and the written paks are as
recorded."""
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_fonts as cf  # noqa: E402


class FontStamp(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        t = Path(self.tmp.name)
        self.ru = t / "lang_ru.json"
        self.ru.write_text('{"strings": []}', encoding="utf-8")
        out = t / "fonts.pak"
        self.patch = mock.patch.multiple(cf, OUT=out, SUBTITLE_LATIN_OUT=t / "sl.pak", SUBTITLE_RU_OUT=t / "sr.pak", DOSSIER_OUT=t / "d.pak",
                                         DOSSIER_RU_OUT=t / "dr.pak", HUD_RU_OUT=t / "hr.pak", STAMP=t / "fonts_stamp.json",
                                         DOSSIER_JA_OUT=t / "dj.pak", JA_PAUSE_OUTS={g: t / f"jp_{g}.pak" for g in cf.JA_PAUSE_OUTS}, DOSSIER_EL_OUT=t / "de.pak", HUD_EL_OUT=t / "he.pak", SUBTITLE_EL_OUT=t / "se.pak",   # every output of outputs() lives here: a test must never write the real assets_build paks
                                         LANG_RU_JSON=self.ru)
        self.patch.start()
        for p in cf.outputs():
            p.write_bytes(b"pak " + p.name.encode())

    def tearDown(self):
        self.patch.stop()
        self.tmp.cleanup()

    def record(self):
        cf.STAMP.write_text(json.dumps({"stamp": cf.stamp("a10"), "outputs": cf.written()}), encoding="utf-8")

    def test_current_only_when_inputs_and_paks_are_as_recorded(self):
        self.assertFalse(cf.current("a10"))   # no stamp: a fresh clone builds them
        self.record()
        self.assertTrue(cf.current("a10"))
        self.assertFalse(cf.current("b30"))   # another map's fonts
        cf.OUT.write_bytes(b"other")          # a pak not as written
        self.assertFalse(cf.current("a10"))
        self.record()
        self.ru.write_text('{"strings": [{"text": "A", "tr": "\\u0410"}]}', encoding="utf-8")   # the Russian text grew a letter: the RU pak follows
        self.assertFalse(cf.current("a10"))
        self.record()
        cf.SUBTITLE_RU_OUT.unlink()           # a pak gone
        self.assertFalse(cf.current("a10"))
        cf.SUBTITLE_RU_OUT.write_bytes(b"pak sr.pak")
        self.record()
        self.assertTrue(cf.current("a10"))
        cf.HUD_RU_OUT.unlink()                # O3: the RU HUD letters are one of the paks
        self.assertFalse(cf.current("a10"))

    def test_no_real_pak_is_touched(self):   # O3b (Lead): every output of the test lives in its temporary folder
        for p in cf.outputs():
            self.assertTrue(str(p).startswith(self.tmp.name), p)

    def test_stamp_names_the_inputs(self):
        s = cf.stamp("a10")
        for p in ("tools/assets/convert_fonts.py", "tools/assets/halotags.py", "src/menu_widgets.h"):
            self.assertIn(p, s["inputs"])
        self.assertTrue(any(p.startswith("third_party/saira-semi-condensed/") for p in s["inputs"]))
        for p in ("src/lang_ja.json", "src/lang_el.json", "third_party/ibm-plex-sans-jp/IBMPlexSansJP-Medium-subset.ttf",
                  "third_party/ibm-plex-sans-greek/IBMPlexSans-Medium-subset.ttf"):   # Parity 2026-11-29: the JA / EL paks follow their text and font
            self.assertIn(p, s["inputs"])


class StageHook(unittest.TestCase):
    def test_every_disc_stage_checks_the_fonts_first(self):
        bm = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        stage = bm[bm.index("def stage_a10_disc():"):]
        self.assertLess(stage.index("ensure_fonts()"), stage.index("shutil.rmtree(DISC)"))
        ensure = bm[bm.index("def ensure_fonts():"):bm.index("def stage_a10_disc():")]
        self.assertIn('"convert_fonts.py"), "--if-stale"]', ensure)
        self.assertIn('ROOT / "build" / "convert_fonts.log"', ensure)   # silent: its lines in a log, one line on the console
        self.assertIn(".json", bm[bm.index("PC_ONLY_SUFFIXES ="):][:80])   # fonts_stamp.json never goes on the disc

    def test_if_stale_skips_before_reading_the_map(self):
        conv = (ROOT / "tools/assets/convert_fonts.py").read_text(encoding="utf-8")
        main = conv[conv.index("def main():"):]
        self.assertLess(main.index("if args.if_stale and current(args.map):"), main.index("ht.load_map(args.map)"))
        self.assertLess(main.index("print(f\"DOSSIER fonts"), main.index("STAMP.write_text("))   # the stamp after every pak


if __name__ == "__main__":
    unittest.main()

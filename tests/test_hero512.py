"""The Chief's and Cortana's cutscene-only 512 px base maps (src/hero512.h, level.c hero512_*, convert_bitmaps.encode_hero512, apply_preferred_models.py).
User rulings 2026-10-22: 512 VQ for those two base textures in cutscenes only, Balanced and up, Performance keeps its low cap, the gameplay textures stay byte for byte."""
import io
import re
import sys
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

from test_depth_cues import LEVEL, ROOT, build_and_run, function

sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bitmaps as cbm  # noqa: E402


class HostTests(unittest.TestCase):
    def test_policy(self):
        self.assertIn("hero512_test: ok", build_and_run("hero512_test.c", []))


class ConverterTests(unittest.TestCase):
    def test_encode_512_chain(self):
        rng = np.random.default_rng(7)
        px = rng.integers(0, 256, (512, 512, 4), dtype=np.uint8)
        px[..., 3] = 255
        e = cbm.encode_hero512(Image.fromarray(px, "RGBA"))
        self.assertEqual((e["side"], e["mips"], e["fmt"]), (512, 10, cbm.FMT_565))
        self.assertEqual(e["flags"], cbm.F_TWIDDLE | cbm.F_MIPS | cbm.F_VQ)
        # 2 KB codebook, then (side / 2)^2 indices for 512..2 and the replicated 1x1 level's one index: 87382 + 2048
        self.assertEqual(len(e["blob"]), 2048 + sum((512 >> k) ** 2 // 4 for k in range(9)) + 1)

    def test_a_smaller_source_adds_nothing(self):
        small = Image.fromarray(np.full((256, 256, 4), 255, np.uint8), "RGBA")
        self.assertIsNone(cbm.encode_hero512(small))

    def test_gameplay_entries_stay(self):
        # the 256 px Chief entry and the 128 px default are exactly what they were: the 512 map is a separate entry, never the limit of choose()
        self.assertEqual(cbm.HIRES_TEXTURE_LIMIT, 256)
        self.assertIn("characters\\cyborg\\bitmaps\\cyborg", cbm.HIRES_BITMAPS)
        self.assertEqual(cbm.LIMIT["default"], 128)
        self.assertEqual(cbm.HERO512_DATA_INDEX, 0xB0)
        self.assertNotIn(cbm.HERO512_DATA_INDEX, (0x90, 0xA0, 0xF0))
        self.assertTrue(0x80 + 32 < cbm.HERO512_DATA_INDEX)   # sky composites are 0x80 + the picture's map scale
        src = (ROOT / "tools/assets/convert_bitmaps.py").read_text(encoding="utf-8")
        for fn in ("def choose(", "def convert_tag(", "def target_size(", "def side_for("):
            body = src[src.index(fn):]
            body = body[:body.index("\ndef ", 1)] if "\ndef " in body[1:] else body
            self.assertNotIn("HERO512", body, fn)
        self.assertEqual(cbm.HERO512_BITMAPS, {"characters\\cyborg\\bitmaps\\cyborg"})

    def test_cortana_package_texture(self):
        import custom_models as cm
        package = ROOT / "import/prefer/characters/cortana/cortana.dcactor"
        if not package.is_file():
            self.skipTest("no Cortana package")
        pkg = cm.read_package(package)
        image = Image.open(io.BytesIO(pkg["files"]["textures/cortana.png"])).convert("RGBA")
        self.assertEqual(image.size, (512, 512))
        self.assertEqual(cm.encode_image(image)["side"], cm.MAX_SIDE)   # the gameplay entry is still 128 px
        apply_src = (ROOT / "tools/assets/apply_preferred_models.py").read_text(encoding="utf-8")
        self.assertIn('("characters\\\\cortana\\\\cortana", "cortana")', apply_src)   # her base map only, not the rain tile
        self.assertIn("cbm.HERO512_DATA_INDEX", apply_src)


class WiringTests(unittest.TestCase):
    def test_gameplay_and_other_textures_never_reach_it(self):
        scope = function("texture_for_scope")
        self.assertNotIn("hero512", scope)   # the one lookup every texture takes is untouched
        self.assertNotIn("hero512", function("texture_land"))
        regions = function("draw_regions")
        self.assertEqual(len(re.findall(r"hero512_pick\(", regions)), 1)
        self.assertIn("if (hero512_on && t && !m->num_limit[shader])", regions)
        models = function("draw_models")
        self.assertIn("hero512_on = (m->chief || m->cortana) && mode != IMPOSTOR_DRAW_FAR && hero512_cutscene();", models)
        self.assertIn("hero512_on = 0;", models)
        self.assertIn("return hero512_scope(tex_cap_on, cinema_mode || cinematic_on);", function("hero512_cutscene"))

    def test_the_pool_is_left_as_found(self):
        frame = function("hero512_frame")
        self.assertIn("if (!cut)", frame)
        for text in ("hero512_free_vram(i)", "free(hero512_slot[i].ram)", "memset(&hero512_slot[i], 0"):
            self.assertIn(text, frame)
        self.assertIn("render_drain();", function("hero512_free_vram"))   # the TA may still read it
        self.assertIn("hero512_forget();", function("unload_assets"))
        self.assertLess(function("unload_assets").index("hero512_forget();"), function("unload_assets").index("free(entries)"))
        self.assertIn("hero512_frame();", function("render_world"))

    def test_loaded_while_the_cutscene_loads(self):
        self.assertIn("hero512_prepare(entry);", function("preload_model_textures"))
        self.assertIn("cinema_mode && (models[i].chief || models[i].cortana)", function("preload_model_textures"))
        self.assertIn("hero512_prepare(models[i].tex[k])", function("hero512_prepare_models"))   # the in-level cutscene's first frame
        self.assertIn("if (cut && !was_cutscene) hero512_prepare_models();", function("hero512_frame"))
        self.assertNotIn("hero512", function("campaign_events"))   # the script event handler (and its host harness) are untouched
        self.assertIn("hero512_cutscene()", function("hero512_prepare"))

    def test_no_texcap_for_the_512_entry(self):
        upload = function("hero512_upload")
        self.assertIn("pvr_txr_load(hero512_slot[s].ram", upload)
        for text in ("texcap", "texture_for_scope"):
            self.assertNotIn(text, upload)
        self.assertIn("TEXCAP_MAX_SIDE 256", (ROOT / "src/texcap.h").read_text(encoding="utf-8"))


class DocsTests(unittest.TestCase):
    def test_docs_say_it(self):
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        self.assertIn("512", readme[readme.index("Object detail"):])
        self.assertIn("hero512", (ROOT / "docs/PERF_NOTES.md").read_text(encoding="utf-8"))
        self.assertIn("512", (ROOT / "docs/ASSETS.md").read_text(encoding="utf-8")[(ROOT / "docs/ASSETS.md").read_text(encoding="utf-8").index("Texture width limit"):])


if __name__ == "__main__":
    unittest.main()

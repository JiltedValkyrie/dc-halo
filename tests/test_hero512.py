"""The cutscene-only 512 px base maps of every character (src/hero512.h, level.c hero512_*, convert_bitmaps.encode_hero512, apply_preferred_models.py).
User rulings 2026-10-22 and 2026-10-25: 512 VQ for the character base textures in cutscenes only, Balanced and up, Performance keeps its low cap, the gameplay textures stay
byte for byte, the Halo 2 Chief stays 256, a scene whose pool does not hold them all is lowered by priority (the budget loader of outpost_voice.c)."""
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
        self.assertIsNone(cbm.encode_hero512(small, 256))   # the Chief's gameplay map is 256 already
        tiny = Image.fromarray(np.full((128, 128, 4), 255, np.uint8), "RGBA")
        self.assertIsNone(cbm.encode_hero512(tiny, 128))    # never upscaled, never the same size twice
        self.assertIsNone(cbm.encode_hero512(Image.fromarray(np.full((8, 8, 4), 255, np.uint8), "RGBA")))

    def test_the_twin_side_rule_and_bytes_match_the_header(self):
        """tools and src/hero512.h say the same: the largest power of two, at most 512, whose square holds no more pixels than the original (never upscaled)."""
        for w, h, side in ((512, 512, 512), (1024, 1024, 512), (512, 256, 256), (256, 512, 256), (256, 256, 256), (128, 256, 128), (128, 128, 128), (64, 64, 64), (8, 8, 0)):
            self.assertEqual(cbm.hero512_twin_side(w, h), side, (w, h))
        for side, size in ((512, 89430), (256, 23894), (128, 7510)):
            rng = np.random.default_rng(side)
            px = rng.integers(0, 256, (side, side, 4), dtype=np.uint8)
            px[..., 3] = 255
            e = cbm.encode_hero512(Image.fromarray(px, "RGBA"))
            self.assertEqual((e["side"], len(e["blob"])), (side, size))   # the numbers hero512_twin_bytes and the report quote
        e = cbm.encode_hero512(Image.fromarray(np.full((256, 512, 4), 200, np.uint8), "RGBA"), 128)
        self.assertEqual(e["side"], 256)   # a 512x256 original: a square 256 twin over the 128 gameplay map

    def test_which_bitmaps_are_candidates(self):
        yes = ("characters\\cyborg\\bitmaps\\cyborg", "characters\\captain\\bitmaps\\captain_body", "characters\\captain\\bitmaps\\captain_head", "characters\\marine_armored\\bitmaps\\marine_torso",
               "characters\\marine\\bitmaps\\marine_body johnson", "characters\\crewman\\bitmaps\\crewman_body", "characters\\pilot\\bitmaps\\pilot_body", "characters\\elite\\bitmaps\\elite torso",
               "characters\\grunt\\bitmaps\\grunt torso", "characters\\jackal\\bitmaps\\jackal head", "characters\\hunter\\bitmaps\\hunter torso", "characters\\floodcombat elite\\bitmaps\\floodcombat elite",
               "characters\\sentinel\\bitmaps\\sentinel", "characters\\monitor\\bitmaps\\monitor_base", "characters\\elite\\elite_special\\bitmaps\\elite special")
        no = ("characters\\cyborg\\bitmaps\\cyborg multipurpose", "characters\\cyborg\\bitmaps\\cyborg reflection armor", "characters\\cyborg\\bitmaps\\cubemap mirror surface",
              "characters\\cyborg\\bitmaps\\detail corroded metal light", "characters\\cyborg\\fp\\bitmaps\\cyborg hands", "characters\\cortana\\bitmaps\\cortana_body",
              "characters\\cortana\\halo_enhanced\\bitmaps\\cortana_body_he", "characters\\elite\\bitmaps\\elite torso multi", "characters\\elite\\bitmaps\\plasma shield noise",
              "characters\\jackal\\bitmaps\\shield mask", "characters\\marine\\bitmaps\\face_marcus", "characters\\captain\\bitmaps\\captain_eyes", "characters\\elite\\bitmaps\\elite teeth",
              "weapons\\assault rifle\\bitmaps\\assault rifle", "vehicles\\warthog\\bitmaps\\warthog", "levels\\a10\\bitmaps\\wall", "cinematics\\scenery\\pipe\\bitmaps\\pipe")
        for path in yes:
            self.assertTrue(cbm.hero512_candidate(path), path)
        for path in no:
            self.assertFalse(cbm.hero512_candidate(path), path)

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
        self.assertEqual(cbm.HERO512_SIDE, 512)
        self.assertNotIn("HERO512_BITMAPS", src)

    def test_cortana_package_texture(self):
        import custom_models as cm
        package = ROOT / "import/prefer/characters/cortana/cortana.dcactor"
        if not package.is_file():
            self.skipTest("no Cortana package")
        pkg = cm.read_package(package)
        image = Image.open(io.BytesIO(pkg["files"]["textures/cortana.png"])).convert("RGBA")
        self.assertEqual(image.size, (512, 512))
        self.assertEqual(cm.encode_image(image)["side"], cm.MAX_SIDE)   # the package default is still 128 px
        import apply_preferred_models as apm
        for path in ("characters\\cortana\\cortana", "characters\\cortana\\halo_enhanced\\halo_enhanced"):
            side = apm.gameplay_side(path, "cortana")
            self.assertEqual(side, 256)   # her gameplay body map is 256 px (her ruling 2026-10-27), at src/texcap.h TEXCAP_MAX_SIDE, never 512
            encoded = cm.encode_image(image, side)
            self.assertEqual((encoded["side"], encoded["fmt"], len(encoded["blob"])), (256, cbm.FMT_4444, 23894))
            self.assertEqual(cbm.encode_hero512(image)["side"], 512)   # the cutscene twin is still the larger map
        self.assertEqual(apm.gameplay_side("characters\\cortana\\cortana", "rain"), cm.MAX_SIDE)   # the rain tile stays 128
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
        self.assertIn("hero512_on = hero512_resident_n && (m->character || m->chief || m->cortana || m->cine_twin) && mode != IMPOSTOR_DRAW_FAR && hero512_cutscene();", models)
        self.assertIn("hero512_on = 0;", models)
        self.assertIn("hero_base_tex_size(HERO_CHIEF1, tex_cap_on, hero512_ladder_step) == 0", function("hero512_cutscene"))   # the preset / ladder test on a main character (HERO_OTHER is 0 since the settings diet)
        self.assertIn("m->shadow_hero ? HERO_LEAD : HERO_OTHER", function("hero512_add"))   # Keyes and Johnson keep their 512 maps
        self.assertIn("cinema_mode || cinematic_on", function("hero512_cutscene"))

    def test_the_pool_is_left_as_found(self):
        frame = function("hero512_frame")
        self.assertIn("else if (!cut && hero512_planned) hero512_release();", frame)
        release = function("hero512_release")
        for text in ("render_drain();", "tex_vram_free(t);", "memset(hero512_slot, 0, sizeof(hero512_slot));"):
            self.assertIn(text, release)   # the TA may still read it, the pool gets it back, the list is empty
        self.assertIn("hero512_forget();", function("unload_assets"))
        self.assertLess(function("unload_assets").index("hero512_forget();"), function("unload_assets").index("free(entries)"))
        self.assertIn("hero512_frame();", function("render_world"))

    def test_planned_while_the_cutscene_loads_and_on_the_first_frame_of_an_in_level_one(self):
        self.assertIn("hero512_plan();", function("preload_scene_models"))
        self.assertLess(function("preload_scene_models").index("preload_model_textures(0);"), function("preload_scene_models").rindex("hero512_plan();"))   # after the textures and the cards
        self.assertIn("if (cut && !hero512_planned) hero512_plan();", function("hero512_frame"))
        self.assertNotIn("hero512", function("campaign_events"))   # the script event handler (and its host harness) are untouched
        self.assertNotIn("hero512", function("preload_model_textures"))
        plan = function("hero512_plan")
        self.assertIn("if (!hero512_cutscene()) return;", plan)
        self.assertIn("hero512_rank_key(", function("hero512_plan") + function("hero512_add"))
        self.assertIn("hero512_fits(&b, hero512_slot[i].bytes) && hero512_upload(i)", plan)   # each map only if it fits the pool (the voices' pattern)
        self.assertIn('printf("CUTSCENE 512: %u of %u at 512, %lu KB free\\n"', plan)
        self.assertIn("hero_base_tex_size(kind, tex_cap_on, hero512_ladder_step)", function("hero512_add"))   # the one switch (Halo 2 Chief 0, Performance 0, tight ladder step 0)
        self.assertIn("m->alt_campaign ? HERO_CHIEF2", function("hero512_add"))

    def test_the_list_keeps_the_highest_priorities_and_skips_what_is_never_seen(self):
        add = function("hero512_add")
        self.assertIn("if (hero512_count >= HERO512_SLOTS) {", add)   # a full table gives its lowest priority up for a higher one
        self.assertIn("if (key >= hero512_slot[worst].key) return;", add)
        plan = function("hero512_plan")
        self.assertIn("model_card_requested(m) && !model_mesh_requested(m)", plan)   # drawn as a card: its mesh textures are never seen
        self.assertIn("m->cc[k] & MODEL_CC_MAP", plan)   # a tinted copy is drawn over the base map

    def test_no_texcap_and_no_ram_copy_for_the_512_entry(self):
        upload = function("hero512_upload")
        self.assertIn("pvr_txr_load(buf,", upload)
        self.assertIn("free(buf);", upload)   # the buffer lives for one read
        for text in ("texcap", "texture_for_scope", "hero512_slot[s].ram"):
            self.assertNotIn(text, upload)
        self.assertIn("TEXCAP_MAX_SIDE 256", (ROOT / "src/texcap.h").read_text(encoding="utf-8"))


class DocsTests(unittest.TestCase):
    def test_docs_say_it(self):
        readme = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        self.assertIn("512", readme[readme.index("Object detail"):])
        self.assertIn("hero512", (ROOT / "docs/PERF_NOTES.md").read_text(encoding="utf-8"))
        if (ROOT / "docs/archive/reference/ASSETS.md").exists():
            self.assertIn("512", (ROOT / "docs/archive/reference/ASSETS.md").read_text(encoding="utf-8")[(ROOT / "docs/archive/reference/ASSETS.md").read_text(encoding="utf-8").index("Texture width limit"):])


if __name__ == "__main__":
    unittest.main()

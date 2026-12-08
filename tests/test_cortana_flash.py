"""Cortana's holo emitter flash (hs effect_new `cortana on off`, emit up and emit down) in the baked cutscenes.

OpenCE: hs/hs.c:6173 hs_effect_new_evaluate -> hs_library_external.c:722 -> effects/effects.c effect_new (one event of 1.5 s, one
particle block of count 5, `cortana projections` sprites, self illuminated, additive, and snd! cortana_appear).
Port: tools/assets/build_cinematics.py OP_EFFECT -> cinematic.c -> level.c att_effect_start (the scripted instance of the .att).

Host: tests/cortana_flash_test.c (the real a10b.att emitter: first particle, count, end). Pins: the sprite textures are preloaded
for the scene (level.c att_effect_prefetch from preload_scene_models, cinematic_scene_effect_tags) and a failed upload is retried
(level.c fx_tag_header / fx_tag_compile; before, the first miss was final for the BSP). Data (skipped unless built): the x10 and x20
scenes fire the effect at the ticks docs/archive/campaign/CUTSCENE_CENSUS.md lists."""
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EFFECT_TAG = 1767          # cinematics\effects\cortana effects\cortana on off (a10 tag index)
PROJECTIONS_TAG = 1770     # cinematics\effects\cortana effects\bitmaps\cortana projections
OP_EFFECT = 28
X10_EFFECT_TICKS = [3143]
X20_EFFECT_TICKS = [389, 855, 2393, 2919, 3678]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def function_body(text, header):
    start = text.index(header)
    end = text.index("\n}\n", start)
    return text[start:end]


class CortanaFlashHost(unittest.TestCase):
    def test_emitter_runs_its_one_shot_effect(self):
        att = ROOT / "assets_build/a10/bsp/a10b.att"
        if not att.exists():
            self.skipTest("a10 emitter tables not built")
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:   # temp dir: no host .exe left in the tree
            exe = Path(tmp) / "cortana_flash_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/cortana_flash_test.c"),
                            str(ROOT / "src/fx.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe), str(att), str(EFFECT_TAG)], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("cortana_flash_test: ok", run.stdout)


class CortanaFlashPins(unittest.TestCase):
    def test_scene_effect_gatherer(self):
        cin = read("src/cinematic.c")
        body = function_body(cin, "size_t cinematic_scene_effect_tags(")
        self.assertIn("e->op != OP_EFFECT", body)
        self.assertIn("count < capacity", body)
        self.assertIn("size_t cinematic_scene_effect_tags(unsigned scene, uint32_t *out, size_t capacity);", read("src/cinematic.h"))

    def test_scene_preload_uploads_effect_sheets(self):
        level = read("src/level.c")
        prefetch = function_body(level, "static void att_effect_prefetch(uint32_t tag) {")
        self.assertIn("gen->kind != FX_GEN_PART", prefetch)
        self.assertIn("texture_for(find_entry(att_set.sprites[k].tag, att_set.sprites[k].bitmap));", prefetch)
        preload = function_body(level, "static int preload_scene_models(unsigned scene,unsigned bsp) {")
        call = preload.index("cinematic_scene_effect_tags(scene,effect_tags,16)")
        self.assertIn("att_effect_prefetch(effect_tags[k])", preload)
        self.assertLess(call, preload.index("preload_model_textures(0);"))   # before the scene's own map textures take the rest
        self.assertIn("if (cinema_mode) {   /* the effects the scene fires", preload)

    def test_failed_sheet_upload_is_retried(self):
        level = read("src/level.c")
        lookup = function_body(level, "static const pvr_poly_hdr_t *fx_tag_header(uint32_t tag, unsigned bitmap, int additive) {")
        self.assertIn("fx_tag_hdr[i].state = 0;", lookup)
        self.assertNotIn("state = 2;", lookup)
        self.assertIn("fx_tag_compile(i, tag, bitmap)", lookup)
        compile_body = function_body(level, "static int fx_tag_compile(unsigned i, uint32_t tag, unsigned bitmap) {")
        self.assertIn("if (!t) return 0;", compile_body)


class CortanaFlashData(unittest.TestCase):
    def test_x10_and_x20_fire_the_effect_at_the_census_ticks(self):
        base = ROOT / "assets_build/a10/campaign"
        if not (base / "cinematics.bin").exists():
            self.skipTest("a10 cinematics not built")
        data = (base / "cinematics.bin").read_bytes()
        nscenes = struct.unpack_from("<I", data, 8)[0]
        events = 24 + 16 * nscenes
        ticks = {}
        for scene in (0, 1):   # x10, x20
            first, count = struct.unpack_from("<2I", data, 24 + 16 * scene)
            ticks[scene] = [struct.unpack_from("<4I8f", data, events + i * 48)[0] for i in range(first, first + count)
                            if struct.unpack_from("<4I8f", data, events + i * 48)[1:3] == (OP_EFFECT, EFFECT_TAG)]
        self.assertEqual(ticks[0], X10_EFFECT_TICKS)
        self.assertEqual(ticks[1], X20_EFFECT_TICKS)

    def test_projection_sheet_is_in_the_pak(self):
        pak = ROOT / "assets_build/a10/bitmaps.pak"
        if not pak.exists():
            self.skipTest("a10 bitmaps not built")
        data = pak.read_bytes()
        count = struct.unpack_from("<I", data, 4)[0]
        tags = [struct.unpack_from("<I", data, 8 + 32 * i)[0] for i in range(count)]
        self.assertEqual(tags.count(PROJECTIONS_TAG), 2)   # data 0 and 1 (the sprite sheet's two bitmaps)


if __name__ == "__main__":
    unittest.main()

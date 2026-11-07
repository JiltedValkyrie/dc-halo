"""The found-skull pickup's model data (tools/assets/skull_model.py, GitHub #33): weapons\\ball\\ball appended to the maps that hold a skull place, wearing a texture already resident in the map (0 VRAM).
Source rules always run; the bake itself runs only when the Xbox multiplayer map is reachable (HALO_XISO) and the maps are built."""
import json
import shutil
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import custom_models as cust  # noqa: E402
import skull_model as K  # noqa: E402
import verify_build_inputs as V  # noqa: E402
import export_skulls as E  # noqa: E402

BUILT = ("models.pak", "bitmaps.pak", "tagindex.bin", "models.json", "bitmaps.json")


class Wiring(unittest.TestCase):
    def test_every_map_with_a_skull_place_has_the_step(self):
        text = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        self.assertIn('if name in skull_maps() and name != FULL_CAMPAIGN:', text)
        self.assertIn('table["skull-model"] = [T + "skull_model.py", "--map", name]', text)
        self.assertIn('"skull-model": ["tools/assets/skull_model.py", "--map", "a10"]', text)
        self.assertIn('"preferred-models", "skull-model", "campaign-runtime"', text)   # a10: after custom-models and preferred-models, which slice and append
        self.assertIn('"ff-terminal": "P3", "skull-model": "P3"', text)

    def test_a_rebake_of_models_runs_the_skull_step_last(self):
        for name in sorted({p["map"] for p in E.load()[1]}):
            for step in ("models", "bitmaps", "tags"):
                chain = V.rebake_steps(name, [step])
                if name == "a10":   # its chain: after custom-models and preferred-models, before the campaign steps
                    if step != "tags":
                        self.assertEqual(chain[chain.index("preferred-models") + 1], "skull-model", chain)
                else:
                    self.assertEqual(chain[-1], "skull-model", (name, step, chain))
        self.assertNotIn("skull-model", V.rebake_steps("c10", ["models"]))   # c10 holds no skull place

    def test_a_stale_skull_model_alone_is_the_step_itself_and_an_empty_list_builds_nothing(self):   # F-BUILD-SFX-PASSES: a10 returned [] and --refresh-stale then built every a10 step
        self.assertEqual(V.rebake_steps("a10", ["skull-model"]), ["skull-model"])
        self.assertEqual(V.rebake_steps("c40", ["skull-model"]), ["skull-model"])
        self.assertEqual(V.rebake_steps("a10", []), [])
        text = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        self.assertIn("if not want:   # an empty list is nothing to build", text)   # refresh_stale skips it before build_a10_map / build

    def test_a_map_without_a_skull_place_needs_nothing(self):
        self.assertEqual(V.skull_model_problem(ROOT / "assets_build", "c10"), "")

    def test_the_tag_names_match_what_the_runtime_asks_for(self):
        self.assertEqual(K.MODEL_NAME, V.SKULL_MODEL_NAME)
        self.assertEqual(K.MODEL_NAME, "weapons\\ball\\ball")   # level.c mp_art_rows named_tag("edom", ...)


class Retarget(unittest.TestCase):
    def test_the_shader_follows_the_bitmap_and_the_detail_layer_goes(self):
        # a DCMD header (96 B) with one shader and one detail row: only the fields retarget() touches
        blob = bytearray(96 + 16 + 32)
        blob[:4] = b"DCMD"
        struct.pack_into("<H", blob, 12, 1)                                   # shaders
        struct.pack_into("<9I", blob, 48, 96, 96, 96, 96, 96, 112, 112, 112, 112)   # section offsets; shaders at 96
        struct.pack_into("<IHHII", blob, 96, 1590, 0, 1, 1590, 1 | 128)       # xbox shader, perm, kind alpha, base bitmap, flags two-sided + other
        struct.pack_into("<II", blob, 72, 112, 1)                              # detail table at 112, 1 row
        struct.pack_into("<IfffBBH", blob, 112, 1592, 1.0, 1.0, 4.0, 0, 0, 1)
        out = K.retarget(bytes(blob), 3212)
        tag, perm, kind, base, flags = struct.unpack_from("<IHHII", out, 96)
        self.assertEqual((tag, kind, base, flags), (3212, 0, 3212, 1))        # opaque, only two-sided kept
        detail = struct.unpack_from("<IfffBBH", out, 112)
        self.assertEqual(detail[0], 0xFFFFFFFF)
        self.assertEqual(detail[-1], 0)                                       # not eligible


@unittest.skipUnless((ROOT / "assets_build" / "c40" / "models.pak").is_file(), "c40 is not built")
class Bake(unittest.TestCase):
    def test_the_step_is_idempotent_and_costs_what_the_report_says(self):
        try:
            built = K.build_source()
        except (SystemExit, OSError, KeyError) as error:
            self.skipTest(f"the Xbox map is not reachable: {error}")
        work = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, work, True)
        (work / "c40").mkdir()
        for name in BUILT:
            shutil.copy(ROOT / "assets_build" / "c40" / name, work / "c40" / name)
        first = K.apply(work / "c40", built=built)
        before = {n: (work / "c40" / n).read_bytes() for n in BUILT}
        second = K.apply(work / "c40", built=built)
        self.assertEqual(first, second)
        self.assertEqual(before, {n: (work / "c40" / n).read_bytes() for n in BUILT})
        self.assertLess(first["model_bytes"], 12 * 1024)   # RAM
        self.assertEqual((first["bitmap_bytes"], first["vram_bytes"]), (0, 0))   # resident texture: no bitmap of its own
        tags = cust.read_tagindex((work / "c40" / "tagindex.bin").read_bytes())
        self.assertEqual(tags[first["model_tag"]][:2], (b"edom", K.MODEL_NAME))
        self.assertEqual(tags[first["bitmap_tag"]][:2], (b"mtib", K.texture_name("c40")))
        self.assertFalse([t for t in tags if t[1] == K.OLD_BITMAP_NAME])   # the first version's own map is gone


class Textures(unittest.TestCase):
    def test_every_skull_map_names_a_resident_texture(self):
        table = json.loads(K.TEXTURES.read_text(encoding="utf-8"))
        for name in sorted({p["map"] for p in E.load()[1]}):
            self.assertIn(name, table)
            self.assertTrue(table[name].strip())


if __name__ == "__main__":
    unittest.main()

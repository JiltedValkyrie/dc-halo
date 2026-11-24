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

    def test_every_campaign_map_carries_the_model(self):   # #474: HEAD START holds the skull on a map with no place too (b40, c20 drew nothing and the gun was blocked)
        self.assertEqual(V.SKULL_MODEL_MAPS, E.CAMPAIGN)
        self.assertTrue(all(V.skull_model_problem_map(name) for name in E.CAMPAIGN))
        self.assertFalse(V.skull_model_problem_map("bloodgulch"))
        text = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        self.assertIn("set(export_skulls.CAMPAIGN) | {p[\"map\"] for p in export_skulls.load()[1]}", text)
        self.assertIn("sorted(set(E.CAMPAIGN) | {p[\"map\"] for p in places})", (ROOT / "tools" / "assets" / "skull_model.py").read_text(encoding="utf-8"))

    def test_a_rebake_of_models_runs_the_skull_step_last(self):
        for name in E.CAMPAIGN:
            for step in ("models", "bitmaps", "tags"):
                chain = V.rebake_steps(name, [step])
                if name == "a10":   # its chain: after custom-models and preferred-models, before the campaign steps
                    if step != "tags":
                        self.assertEqual(chain[chain.index("preferred-models") + 1], "skull-model", chain)
                else:
                    self.assertEqual(chain[-1], "skull-model", (name, step, chain))
        self.assertEqual(V.rebake_steps("c10", ["models"])[-1], "skull-model")   # c10 holds no skull place, and carries the model since #474

    def test_a_stale_skull_model_alone_is_the_step_itself_and_an_empty_list_builds_nothing(self):   # F-BUILD-SFX-PASSES: a10 returned [] and --refresh-stale then built every a10 step
        self.assertEqual(V.rebake_steps("a10", ["skull-model"]), ["skull-model"])
        self.assertEqual(V.rebake_steps("c40", ["skull-model"]), ["skull-model"])
        self.assertEqual(V.rebake_steps("a10", []), [])
        text = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        self.assertIn("if not want:   # an empty list is nothing to build", text)   # refresh_stale skips it before build_a10_map / build

    def test_a_map_outside_the_campaign_needs_nothing(self):
        self.assertEqual(V.skull_model_problem(ROOT / "assets_build", "bloodgulch"), "")

    def test_the_tag_names_match_what_the_runtime_asks_for(self):
        self.assertEqual(K.MODEL_NAME, V.SKULL_MODEL_NAME)
        self.assertEqual(K.MODEL_NAME, "weapons\\ball\\ball")   # level.c mp_art_rows named_tag("edom", ...)


class Retarget(unittest.TestCase):
    def test_the_shader_follows_the_bitmap_and_the_detail_layer_goes(self):
        # a DCMD header (96 B) with one shader and one detail row: only the fields retarget() touches
        blob = bytearray(96 + 16 + 32)
        blob[:4] = b"DCMD"
        struct.pack_into("<H", blob, 12, 1)                                   # shaders
        struct.pack_into("<9I", blob, 36, 96, 96, 96, 96, 96, 112, 112, 112, 112)   # section offsets; shaders at 96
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
        self.assertFalse(first["own_bitmap"])
        tags = cust.read_tagindex((work / "c40" / "tagindex.bin").read_bytes())
        self.assertEqual(tags[first["model_tag"]][:2], (b"edom", K.MODEL_NAME))
        self.assertEqual(tags[first["bitmap_tag"]][:2], (b"mtib", K.texture_name("c40")))
        self.assertFalse([t for t in tags if t[1] == K.OLD_BITMAP_NAME])   # the first version's own map is gone

    def test_the_ball_wears_its_own_map_214(self):
        try:
            built = K.build_source()
            own = K.build_bitmap()
        except (SystemExit, OSError, KeyError) as error:
            self.skipTest(f"the Xbox map is not reachable: {error}")
        work = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, work, True)
        (work / "c40").mkdir()
        for name in BUILT:
            shutil.copy(ROOT / "assets_build" / "c40" / name, work / "c40" / name)
        first = K.apply(work / "c40", built=built, own=own)
        before = {n: (work / "c40" / n).read_bytes() for n in BUILT}
        second = K.apply(work / "c40", built=built, own=own)
        self.assertEqual(first, second)   # idempotent: the same tags, the same bytes
        self.assertEqual(before, {n: (work / "c40" / n).read_bytes() for n in BUILT})
        self.assertTrue(first["own_bitmap"])
        self.assertEqual(first["bitmap_bytes"], 2048)   # #474: 1,024 B ARGB8888 palette + 32 x 32 index bytes, one level
        self.assertEqual(first["vram_bytes"], 1024)   # the palette goes to PVR palette RAM, only the texels take VRAM
        tags = cust.read_tagindex((work / "c40" / "tagindex.bin").read_bytes())
        self.assertEqual(tags[first["bitmap_tag"]][:2], (b"mtib", K.OWN_BITMAP_NAME))
        row = [r for r in cust.read_bitmaps((work / "c40" / "bitmaps.pak").read_bytes()) if r[0] == first["bitmap_tag"]]
        self.assertEqual(len(row), 1)
        self.assertEqual((row[0][4], row[0][5], row[0][6], row[0][7], len(row[0][8])), (32, 4, 17, 1, 2048))   # 32 x 32, PAL8, twiddled + palette bank 0, no mips
        models = dict(cust.read_models((work / "c40" / "models.pak").read_bytes()))
        offs = struct.unpack_from("<9I", models[first["model_tag"]], 36)
        shader = struct.unpack_from("<IHHII", models[first["model_tag"]], offs[4])
        self.assertEqual((shader[0], shader[3]), (first["bitmap_tag"], first["bitmap_tag"]))   # the model's one shader points at it
        raw = built[0]   # the retarget touches the shader row and the detail table only: the sections around them are the converter's bytes (it once wrote at the wrong offset = vertex 0)
        self.assertEqual(models[first["model_tag"]][offs[7]:offs[8]], raw[offs[7]:offs[8]])   # vertices
        self.assertEqual(models[first["model_tag"]][offs[8]:offs[8] + 2 * 369], raw[offs[8]:offs[8] + 2 * 369])   # indices
        bj = [r for r in json.loads((work / "c40" / "bitmaps.json").read_text(encoding="utf-8")) if r.get("tag") == first["bitmap_tag"]]
        self.assertEqual(len(bj), 1)
        # the other maps' tags did not move: only rows appended
        old = cust.read_tagindex((ROOT / "assets_build" / "c40" / "tagindex.bin").read_bytes())
        self.assertEqual(tags[:len(old) - 1], old[:len(old) - 1])


class OwnMapRules(unittest.TestCase):
    """#214 source rules (no Xbox map, no built map needed)."""

    def test_the_own_map_is_the_retail_base_map_32_px(self):
        self.assertEqual(K.OWN_BITMAP_NAME, "weapons\\ball\\bitmaps\\gameball_l00")
        self.assertEqual(K.OWN_SIDE, 32)
        text = (ROOT / "tools" / "assets" / "skull_model.py").read_text(encoding="utf-8")
        self.assertIn("--floor-texture", text)   # the older look stays a switch
        self.assertIn("pal8_encode", text)        # convert_bitmaps' own 8 bit palette encoder (#474: twiddled, one level, no mips), no second encoder
        self.assertIn('"own_bitmap": own is not None', text)

    def test_a_report_from_before_the_own_map_is_stale(self):
        work = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, work, True)
        place = E.load()[1][0]["map"]
        (work / place).mkdir()
        tag = struct.pack("<4sII", b"edom", 8 + 12, 1)
        (work / place / "tagindex.bin").write_bytes(b"DCTI" + struct.pack("<I", 1) + tag + K.MODEL_NAME.encode("latin-1") + b"\0")
        (work / place / "skull_model.json").write_text(json.dumps({"model_tag": 0}), encoding="utf-8")
        self.assertIn("before #214", V.skull_model_problem(work, place))
        (work / place / "skull_model.json").write_text(json.dumps({"model_tag": 0, "own_bitmap": True}), encoding="utf-8")
        self.assertIn("RGB565 + mips", V.skull_model_problem(work, place))   # #474: a bake from before the PAL8 skull map (32 x 32, no mips)
        (work / place / "skull_model.json").write_text(json.dumps({"model_tag": 0, "own_bitmap": True, "bitmap_format": "pal8"}), encoding="utf-8")
        self.assertIn("no ball_fp", V.skull_model_problem(work, place))   # #331: a report from before the held skull's oddball arm set
        (work / place / "skull_model.json").write_text(json.dumps({"model_tag": 0, "own_bitmap": True, "bitmap_format": "pal8", "ball_fp": {}}), encoding="utf-8")
        self.assertIn("lacks the ball first person rows", V.skull_model_problem(work, place))   # ... and an anims.pak without the three rows
        rows = [(K.BALL_GUN_KEY | 0, b"DCAR"), (K.BALL_ARMS_KEY | 0, b"DCAR"), (K.GRAPH_KEY | K.BALL_FP_ANTR_KEY, b"DCN2")]
        (work / place / "anims.pak").write_bytes(cust.write_anims(rows))
        self.assertEqual(V.skull_model_problem(work, place), "")


class Textures(unittest.TestCase):
    def test_every_skull_map_names_a_resident_texture(self):
        table = json.loads(K.TEXTURES.read_text(encoding="utf-8"))
        for name in sorted({p["map"] for p in E.load()[1]}):
            self.assertIn(name, table)
            self.assertTrue(table[name].strip())


if __name__ == "__main__":
    unittest.main()

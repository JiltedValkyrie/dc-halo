"""Halo 2 Cortana swap: the H2 map reader, the retarget onto the H1 rig, explicit package skinning and the preferred-model step
(tools/assets/h2map.py, h2_cortana.py, custom_models.read_skin / build_blob, apply_preferred_models.py). Synthetic parts always run;
the parts on real data skip without export/h2/maps (the user's Halo 2 disc) or assets_build/a10. Nothing here writes the real build."""
import io
import json
import shutil
import struct
import sys
import tempfile
import unittest
import unittest.mock
import zipfile
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tools/assets"))
import apply_preferred_models as apm  # noqa: E402
import custom_models as cu  # noqa: E402
import h2_cortana as hc  # noqa: E402
import h2map  # noqa: E402

ASSETS = ROOT / "assets_build" / "a10"
FILES = ("models.pak", "models.json", "bitmaps.pak", "bitmaps.json", "tagindex.bin")
HAVE_A10 = all((ASSETS / f).exists() for f in FILES)
HAVE_H2 = hc.H2_SOURCE.is_file()
CORTANA = 390   # characters\cortana\cortana in a10

TRI = """v 0 0 0.1
v 0.01 0 0.1
v 0 0.01 0.1
vt 0 0
vt 1 0
vt 0 1
usemtl {mat}
f 1/1 2/2 3/3
"""


def skin_text(nodes, rows):
    return json.dumps({"format": 1, "nodes": [f"n{i}" for i in range(nodes)], "vertices": rows})


class Unpacking(unittest.TestCase):
    def test_normal_unpacks_11_11_10_signed(self):
        x, y, z = 1023, (2048 - 1023) & 0x7FF, 0   # +1, -1, 0
        n = h2map.unpack_normal(np.array([x | (y << 11) | (z << 22)], np.uint32))
        np.testing.assert_allclose(n[0], np.array([1, -1, 0]) / np.sqrt(2), atol=1e-6)

    def test_every_h2_bone_has_a_row_and_fitted_rows_name_bip01_nodes(self):
        for name, (h1, fit) in hc.BONE_MAP.items():
            self.assertTrue(h1.startswith(("bip01 ", "frame ")), name)
            if fit:
                self.assertTrue(h1.startswith("bip01 "), name)


class MapPreparation(unittest.TestCase):
    def test_missing_halo2_source_has_clear_error(self):
        with tempfile.TemporaryDirectory() as directory:
            with unittest.mock.patch.object(hc, "H2_SOURCE", Path(directory) / "01b_spacestation.map"):
                with self.assertRaisesRegex(SystemExit, "HALO2_XISO is required"):
                    hc.prepare_map("")

    def test_extracted_disc_map_copies_into_export_cache(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            extracted = root / "halo2" / "maps"
            extracted.mkdir(parents=True)
            source = extracted / hc.H2_MAP_NAME
            source.write_bytes(b"halo2 map fixture")
            destination = root / "export" / "h2" / "maps" / hc.H2_MAP_NAME
            with unittest.mock.patch.object(hc, "H2_SOURCE", destination):
                self.assertEqual(hc.prepare_map(root / "halo2"), destination)
            self.assertEqual(destination.read_bytes(), source.read_bytes())


class Deform(unittest.TestCase):
    """One bone along +x, origin 0, child joint at 1; the H1 node sits at z = 5, the bone 1.5x longer at body scale 0.5."""

    def setUp(self):
        self.h2 = {"worlds": np.array([np.eye(4)])}
        w1 = np.eye(4)
        w1[2, 3] = 5.0
        self.h1 = {"worlds": np.array([w1])}
        self.f = dict(anchor=np.array([0]), target=np.array([0]), ratio=np.array([1.5]), span=np.array([1.0]), body=0.5)

    def test_segment_stretches_past_child_shifts_behind_origin_does_not(self):
        pts = np.array([[0.5, 0.2, 0.0], [3.0, 0.0, 0.0], [-1.0, 0.0, 0.0]])
        out = hc.deform(self.f, self.h2, self.h1, np.zeros(3, np.int64), pts)
        np.testing.assert_allclose(out[0], [0.375, 0.1, 5.0])            # 0.5 * 1.5 * 0.5, cross axis body only
        np.testing.assert_allclose(out[1], [(3.0 + 0.5) * 0.5, 0, 5.0])  # past the joint: shifted by the stretch of the segment
        np.testing.assert_allclose(out[2], [-0.5, 0, 5.0])               # behind the origin: body scale only


class ExplicitSkin(unittest.TestCase):
    def donor(self):
        return (ASSETS / "models.pak").read_bytes() and dict(cu.read_models((ASSETS / "models.pak").read_bytes()))[CORTANA]

    @unittest.skipUnless(HAVE_A10, "assets_build/a10 not built")
    def test_read_skin_checks_the_node_list_and_ranges(self):
        donor = self.donor()
        nodes = int(np.frombuffer(donor, "<u2", 1, 4)[0])
        rows = cu.read_skin(skin_text(nodes, [[1, 2, 30000]] * 3), donor)
        self.assertEqual(rows.tolist(), [[1, 2, 30000]] * 3)
        for bad in (skin_text(nodes - 1, [[0, 0, 1]]), skin_text(nodes, [[nodes, 0, 1]]), skin_text(nodes, [[0, 0, 40000]]), "{"):
            with self.assertRaises(cu.CustomModelError):
                cu.read_skin(bad, donor)

    @unittest.skipUnless(HAVE_A10, "assets_build/a10 not built")
    def test_build_blob_takes_the_package_bones_per_obj_vertex(self):
        donor = self.donor()
        nodes = int(np.frombuffer(donor, "<u2", 1, 4)[0])
        groups = cu.parse_obj_materials(TRI.format(mat="m"))
        skin = np.array([[3, 4, 32767], [5, 6, 16000], [7, 7, 32767]])
        blob, stats = cu.build_blob(donor, groups, {"m": {"kind": "additive"}}, {"m": 1}, skin=skin)
        from tools.mapeditor import formats as F
        d = F.parse_dcmd_blob(blob)
        got = {tuple(round(float(x), 4) for x in v["p"]): (int(v["n0"]), int(v["n1"]), int(v["w"])) for v in d.verts}
        self.assertEqual(got[(0.0, 0.0, 0.1)], (3, 4, 32767))
        self.assertEqual(got[(0.01, 0.0, 0.1)], (5, 6, 16000))
        self.assertEqual(got[(0.0, 0.01, 0.1)], (7, 7, 32767))
        self.assertEqual(len(d.nodes), nodes)
        with self.assertRaises(cu.CustomModelError):   # fewer skin rows than OBJ vertices
            cu.build_blob(donor, groups, {"m": {}}, {"m": 1}, skin=skin[:2])


@unittest.skipUnless(HAVE_A10, "assets_build/a10 not built")
class PreferredSwap(unittest.TestCase):
    """A package with other material names reuses the earlier package's bitmap tag (no orphan texture row)."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.dir = Path(self.tmp.name)
        self.root = self.dir / "a10"
        self.root.mkdir()
        for f in FILES:
            shutil.copy(ASSETS / f, self.root / f)
        prefer = self.dir / "import" / "prefer"
        self.pkg = prefer / "characters" / "cortana" / "cortana.dcactor"
        self.pkg.parent.mkdir(parents=True)
        self.level_c = self.dir / "level.c"   # the engine the HARD RULE reads (apm.require_cortana2_engine): old look until a test says otherwise
        self.level_c.write_text("/* no CORTANA2 */\n", encoding="utf-8")
        for name, value in (("ROOT", self.dir), ("PREFER", prefer), ("ENGINE_LEVEL_C", self.level_c)):
            old = getattr(apm, name)
            setattr(apm, name, value)
            self.addCleanup(setattr, apm, name, old)
        donor = dict(cu.read_models((ASSETS / "models.pak").read_bytes()))[CORTANA]
        self.nodes = int(np.frombuffer(donor, "<u2", 1, 4)[0])

    def write(self, mat, skin=True, extras=False):
        from PIL import Image
        png = io.BytesIO()
        Image.new("RGBA", (8, 8), (10, 20, 200, 255)).save(png, "PNG")
        meta = {"format": 1, "donor": "characters\\cortana\\cortana", "materials": {mat: {"texture": "t.png", "kind": "additive"}}}
        if extras:
            meta["extras"] = {"rain": {"texture": "t.png", "kind": "additive"}}
        with zipfile.ZipFile(self.pkg, "w") as z:
            z.writestr("actor.json", json.dumps(meta))
            z.writestr("model.obj", TRI.format(mat=mat))
            z.writestr("t.png", png.getvalue())
            if skin:
                z.writestr("skin.json", skin_text(self.nodes, [[0, 0, 32767]] * 3))

    def preferred_rows(self):
        rows = cu.read_tagindex((self.root / "tagindex.bin").read_bytes())
        return {i: n for i, (_c, n, _u) in enumerate(rows) if n.startswith("preferred\\characters\\cortana\\cortana\\")}

    def test_material_rename_reuses_the_tag_and_explicit_skin_is_signed(self):
        self.write("first")
        apm.apply(self.root)
        first = self.preferred_rows()
        self.assertEqual(list(first.values()), ["preferred\\characters\\cortana\\cortana\\first"])
        self.write("second")
        apm.apply(self.root)
        second = self.preferred_rows()
        self.assertEqual(second, {next(iter(first)): "preferred\\characters\\cortana\\cortana\\second"})
        bitmaps = [b for b in json.loads((self.root / "bitmaps.json").read_text()) if b["name"].startswith("preferred\\")]
        self.assertEqual([b["name"] for b in bitmaps], ["preferred\\characters\\cortana\\cortana\\second"])
        info = next(m for m in json.loads((self.root / "models.json").read_text()) if m["tag"] == CORTANA)
        self.assertTrue(info["preferred_skin"].startswith("explicit:"))
        self.assertIn(info["triangles"], (1, 2))   # orient() may give a lone one-sided triangle its back face

    def shaders_of(self):
        import struct
        blob = dict(cu.read_models((self.root / "models.pak").read_bytes()))[CORTANA]
        count = struct.unpack_from("<H", blob, 12)[0]
        off = struct.unpack_from("<9I", blob, 36)[4]
        return [struct.unpack_from("<IHHII", blob, off + 16 * i) for i in range(count)]

    def test_extras_become_a_part_less_flagged_shader_with_its_own_bitmap(self):
        prefix = "preferred\\characters\\cortana\\cortana\\"
        self.write("first", extras=True)
        apm.apply(self.root)
        rows = self.preferred_rows()
        self.assertEqual(sorted(rows.values()), [prefix + "first", prefix + "rain"])
        by_name = {n.rsplit("\\", 1)[1]: i for i, n in rows.items()}
        shaders = self.shaders_of()
        self.assertEqual(len(shaders), 2)
        self.assertEqual((shaders[0][3], shaders[0][4] & cu.SHADER_RAIN), (by_name["first"], 0))   # (bit 0, two sided, may be set for a lone triangle)
        self.assertEqual((shaders[1][2], shaders[1][3], shaders[1][4]), (2, by_name["rain"], cu.SHADER_RAIN))   # additive, no part uses it
        # a package built without the extras is rebuilt without them, and with them again, keeping one rain tag
        self.write("first")
        apm.apply(self.root)
        self.assertEqual(len(self.shaders_of()), 1)
        self.write("first", extras=True)
        apm.apply(self.root)
        self.assertEqual(len(self.shaders_of()), 2)
        self.assertEqual(len([n for n in self.preferred_rows().values() if n.endswith("rain")]), 1)

    def write_cortana2(self, glint_role="glint", side=8):
        """The cortana2 package shape (h2_cortana.package with a glint): an alpha material, the rain extra and the glint extra."""
        from PIL import Image
        png, tile = io.BytesIO(), io.BytesIO()
        Image.new("RGBA", (side, side), (10, 20, 200, 140)).save(png, "PNG")
        Image.new("RGBA", (32, 32), (50, 120, 90, 255)).save(tile, "PNG")
        meta = {"format": 1, "donor": "characters\\cortana\\cortana", "materials": {"cortana": {"texture": "t.png", "kind": "alpha"}},
                "extras": {"cortana_rain": {"texture": "t.png", "kind": "additive"},
                           "cortana_glint": {"texture": "g.png", "kind": "additive", "role": glint_role}}}
        with zipfile.ZipFile(self.pkg, "w") as z:
            z.writestr("actor.json", json.dumps(meta))
            z.writestr("model.obj", TRI.format(mat="cortana"))
            z.writestr("t.png", png.getvalue())
            z.writestr("g.png", tile.getvalue())
            z.writestr("skin.json", skin_text(self.nodes, [[0, 0, 32767]] * 3))

    def test_cortana2_alpha_material_rain_and_glint_extras(self):
        """cortana2: the material is alpha (kind 1, a 4444 texture), the rain extra keeps SHADER_RAIN, the glint extra gets SHADER_GLINT."""
        prefix = "preferred\\characters\\cortana\\cortana\\"
        self.engine_has_cortana2()
        self.write_cortana2()
        apm.apply(self.root)
        rows = self.preferred_rows()
        self.assertEqual(sorted(rows.values()), [prefix + "cortana", prefix + "cortana_glint", prefix + "cortana_rain"])
        by_name = {n.rsplit("\\", 1)[1]: i for i, n in rows.items()}
        shaders = self.shaders_of()
        self.assertEqual(len(shaders), 3)
        self.assertEqual((shaders[0][2], shaders[0][3]), (cu.KINDS["alpha"], by_name["cortana"]))
        self.assertEqual(shaders[0][4] & (cu.SHADER_RAIN | cu.SHADER_GLINT), 0)
        flags = {s[3]: s[4] for s in shaders[1:]}
        self.assertEqual(flags, {by_name["cortana_glint"]: cu.SHADER_GLINT, by_name["cortana_rain"]: cu.SHADER_RAIN})
        # no texanim: a custom model is DCMD version 1 and the runtime reads texanim only from version 3 up (level.c load_model_texanim),
        # so no gain clock ever multiplies her colour (no flicker; texanim_part_apply never sees her parts)
        blob = dict(cu.read_models((self.root / "models.pak").read_bytes()))[CORTANA]
        self.assertLess(struct.unpack_from("<H", blob, 4 + 2 * 7)[0], 3)
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("if (version < 3 || size < 104) return;", level[level.index("static void load_model_texanim("):][:400])
        import convert_bitmaps as cbm
        fmt = {r[0]: r[5] for r in cu.read_bitmaps((self.root / "bitmaps.pak").read_bytes()) if r[1] == 0}
        self.assertEqual(fmt[by_name["cortana"]], cbm.FMT_4444)    # partial alpha: ARGB4444
        self.assertEqual(fmt[by_name["cortana_glint"]], cbm.FMT_565)   # opaque tile, drawn additive

    def test_her_gameplay_body_map_is_256_and_a_map_built_at_128_is_encoded_again(self):
        """Her ruling 2026-10-27: the gameplay body map is 256 px (apm.GAMEPLAY_SIDE_PREFERRED), the rain tile stays at MAX_SIDE. A map applied
        while the body was 128 is re-encoded on the next apply although the package bytes (the signature) did not change."""
        from PIL import Image
        self.engine_has_cortana2()
        self.write_cortana2(side=256)
        def sides():
            by_name = {n.rsplit("\\", 1)[1]: i for i, n in self.preferred_rows().items()}
            side = {r[0]: r[4] for r in cu.read_bitmaps((self.root / "bitmaps.pak").read_bytes()) if r[1] == 0}
            return side[by_name["cortana"]], side[by_name["cortana_rain"]]
        old = apm.GAMEPLAY_SIDE_PREFERRED
        apm.GAMEPLAY_SIDE_PREFERRED = {}
        try:
            apm.apply(self.root)   # an earlier build: 128 px body
        finally:
            apm.GAMEPLAY_SIDE_PREFERRED = old
        self.assertEqual(sides(), (cu.MAX_SIDE, cu.MAX_SIDE))
        apm.apply(self.root)
        self.assertEqual(sides(), (256, cu.MAX_SIDE))
        before = (self.root / "bitmaps.pak").read_bytes()
        apm.apply(self.root)   # nothing changed: the fast path, the same bytes
        self.assertEqual((self.root / "bitmaps.pak").read_bytes(), before)

    def test_an_unknown_extra_role_is_refused(self):
        self.engine_has_cortana2()
        self.write_cortana2(glint_role="sparkle")
        with self.assertRaises(cu.CustomModelError):
            apm.apply(self.root)

    def engine_has_cortana2(self):
        self.level_c.write_text("#define CORTANA2 1   /* the engine switch */\n", encoding="utf-8")

    def test_hard_rule_no_cortana2_package_without_the_engine_code(self):
        """Her look and the engine ship together: a cortana2 package is refused while level.c lacks CORTANA2, and nothing is written."""
        before = (self.root / "models.pak").read_bytes()
        self.write_cortana2()
        with self.assertRaisesRegex(cu.CustomModelError, "land level.c first"):
            apm.apply(self.root)
        self.assertEqual((self.root / "models.pak").read_bytes(), before)

    def test_hard_rule_no_old_look_once_the_engine_has_cortana2(self):
        """She always has the cortana2 look: with the engine code in, the old additive Cortana package is refused."""
        self.engine_has_cortana2()
        self.write("first")
        with self.assertRaisesRegex(cu.CustomModelError, "always has the cortana2 look"):
            apm.apply(self.root)


HALO_ENHANCED = "characters\\cortana\\halo_enhanced\\halo_enhanced"


@unittest.skipUnless(HAVE_A10, "assets_build/a10 not built")
class PreferredAlso(unittest.TestCase):
    """b40 and c40 draw Cortana as characters\\cortana\\halo_enhanced\\halo_enhanced (same rig as a10 / d40's characters\\cortana\\cortana): the one
    package is built onto it too (PREFER_ALSO), with its own bitmap tags. Here a10's Cortana model stands in under the halo_enhanced name."""

    def setUp(self):
        PreferredSwap.setUp(self)
        infos = json.loads((self.root / "models.json").read_text())
        for row in infos:
            if row.get("tag") == CORTANA:
                row["name"] = HALO_ENHANCED
                row.pop("preferred", None)
                row.pop("preferred_skin", None)
        (self.root / "models.json").write_text(json.dumps(infos))
        PreferredSwap.write(self, "first")

    def test_the_package_is_built_onto_the_second_model_with_its_own_bitmap(self):
        report = apm.apply(self.root)
        self.assertEqual(report["paths"], [HALO_ENHANCED])
        names = [n for _c, n, _u in cu.read_tagindex((self.root / "tagindex.bin").read_bytes()) if n.startswith("preferred\\")]
        self.assertIn("preferred\\" + HALO_ENHANCED + "\\first", names)
        info = next(m for m in json.loads((self.root / "models.json").read_text()) if m["tag"] == CORTANA)
        self.assertEqual((info["name"], info["preferred"]), (HALO_ENHANCED, str(self.pkg.relative_to(self.dir))))
        before = (self.root / "models.pak").read_bytes()
        apm.apply(self.root)   # applying again changes nothing
        self.assertEqual((self.root / "models.pak").read_bytes(), before)

    def test_a_model_with_another_rig_is_refused(self):
        blob = bytearray(dict(cu.read_models((self.root / "models.pak").read_bytes()))[CORTANA])
        node0 = struct.unpack_from("<I", blob, 36)[0]
        blob[node0 + 8] ^= 0x40   # a bind translation of the first node
        models = dict(cu.read_models((self.root / "models.pak").read_bytes()))
        models[CORTANA] = bytes(blob)
        (self.root / "models.pak").write_bytes(cu.write_models(sorted(models.items())))
        with self.assertRaises(cu.CustomModelError):
            apm.apply(self.root)

    def test_hero_512_map_and_the_rig_fingerprint(self):
        self.assertIn((HALO_ENHANCED, "cortana"), apm.HERO512_PREFERRED)
        self.assertEqual(apm.targets(self.pkg), ["characters\\cortana\\cortana", HALO_ENHANCED])
        donor = dict(cu.read_models((ASSETS / "models.pak").read_bytes()))[CORTANA]
        self.assertEqual(apm.rig_sha1(donor), apm.RIG_SHA1["characters\\cortana\\cortana"])

    def test_the_built_maps_agree_where_they_exist(self):
        """a10 / d40 (cortana) and b40 / c40 (halo_enhanced) share one node and marker table, whatever package they carry."""
        seen = 0
        for map_id, path in (("a10", "characters\\cortana\\cortana"), ("d40", "characters\\cortana\\cortana"), ("b40", HALO_ENHANCED), ("c40", HALO_ENHANCED)):
            built = ROOT / "assets_build" / map_id
            if not all((built / f).exists() for f in FILES):
                continue
            infos = json.loads((built / "models.json").read_text())
            tag = next((r["tag"] for r in infos if r.get("name") == path), None)
            if tag is None:
                continue
            seen += 1
            self.assertEqual(apm.rig_sha1(dict(cu.read_models((built / "models.pak").read_bytes()))[tag]), apm.RIG_SHA1["characters\\cortana\\cortana"], map_id)
        self.assertGreater(seen, 0)


class HaloEnhancedGreen(unittest.TestCase):
    """#106: b40 / c40 Cortana (halo_enhanced) is CE's green: the package maps are built green for that target only, and her halos follow (level.c cortana_hue)."""

    def test_only_halo_enhanced_body_and_rain(self):
        self.assertEqual(set(apm.HE_GREEN), {HALO_ENHANCED})
        self.assertEqual(set(apm.HE_GREEN[HALO_ENHANCED]), {"cortana", "cortana_rain"})   # the glint stays (already teal)

    def test_blue_turns_dark_green_same_size_and_alpha(self):
        from PIL import Image
        img = Image.new("RGBA", (16, 16), (150, 130, 255, 200))
        out = apm.he_green(img, apm.HE_GREEN[HALO_ENHANCED]["cortana"])
        self.assertEqual((out.size, out.mode), (img.size, "RGBA"))
        r, g, b, a = out.getpixel((8, 8))
        self.assertEqual(a, 200)
        self.assertGreater(g, max(r, b))
        self.assertLess(max(r, g, b), 255 * 0.5)

    def test_the_colour_rule_is_in_the_texture_signature(self):
        pkg = {"files": {"textures/cortana.png": b"x"}, "meta": {}}
        self.assertEqual(apm.texture_signature(pkg, "characters\cortana\cortana"), apm.texture_signature(pkg))   # a10 / d40: unchanged
        self.assertNotEqual(apm.texture_signature(pkg, HALO_ENHANCED), apm.texture_signature(pkg))   # a change of the rule rebuilds b40 / c40

    def test_level_c_halo_enhanced_flag_and_hue(self):
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        self.assertIn("!strcmp(name, CORTANA_ENHANCED_MODEL_NAME) ? 2 : 0", level)
        self.assertIn("return m->cortana == 2 && !tuners_live() ? hue + CORTANA_HE_HUE : hue;", level)
        self.assertEqual(level.count("cortana_hue(m, h["), 3)   # SHADE, the halos, the inner light


class CortanaNames(unittest.TestCase):
    """Everything keyed on "is Cortana" knows both retail models (src/level.c is_cortana_model_name, convert_models.HERO_MODELS)."""

    def test_runtime_and_tools_name_both(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn('#define CORTANA_ENHANCED_MODEL_NAME "characters\\\\cortana\\\\halo_enhanced\\\\halo_enhanced"', level)
        self.assertIn("CORTANA_MODEL_NAME, CORTANA_ENHANCED_MODEL_NAME,", level)   # HERO_MODELS
        self.assertEqual(level.count("is_cortana_model_name("), 4)   # the helper and its three users
        self.assertNotIn('!strcmp(name, "characters\\\\cortana\\\\cortana")', level)
        self.assertNotIn('!strcmp(tn, "characters\\\\cortana\\\\cortana")', level)
        import convert_models
        self.assertIn(HALO_ENHANCED, convert_models.HERO_MODELS)


@unittest.skipUnless(HAVE_H2 and HAVE_A10, "needs export/h2/maps (Halo 2 disc) and assets_build/a10")
class RealCortana(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.h2 = hc.load_h2()
        cls.h1 = hc.load_h1()
        cls.r = hc.retarget(cls.h2, cls.h1)

    def test_hair_loop_is_halo2_idle_motion_on_the_four_hair_nodes(self):
        hair = hc.hair_overlay(self.h2, self.h1)
        self.assertEqual([n["node"] for n in hair["nodes"]], [26, 27, 28, 29])
        self.assertEqual((hair["period_ms"], hair["samples"]), (3300, hc.HAIR_SAMPLES))   # 99 frames at 30 Hz (frame 99 closes the loop)
        for n in hair["nodes"]:
            self.assertTrue(0.3 < n["peak_deg"] < 3.0, n)                            # the idle sways the hair a degree or so
            np.testing.assert_allclose(np.linalg.norm(n["keys"], axis=1), 1.0, atol=1e-9)
        sec = cu.hair_section(hc.hair_json(hair), len(self.h1["names"]))
        self.assertEqual(len(sec), 16 + 4 * 16 + 4 * hc.HAIR_SAMPLES * 8)

    def test_h2_hollywood_lod_reads_whole(self):
        self.assertEqual((len(self.h2["positions"]), len(self.h2["triangles"]), len(self.h2["names"])), (1999, 2688, 65))
        np.testing.assert_allclose(self.h2["weights"].sum(1), 1.0, atol=1e-9)
        self.assertLess(self.h2["bones"].max(), 65)

    def test_fitted_cortana_is_h1_sized_and_her_face_rides_the_head_rigidly(self):
        h1, r = self.h1["positions"], self.r["positions"]
        self.assertAlmostEqual(np.ptp(r[:, 2]) / np.ptp(h1[:, 2]), 1.0, delta=0.05)
        self.assertAlmostEqual(np.ptp(r[:, 1]) / np.ptp(h1[:, 1]), 1.0, delta=0.05)
        f, names = self.r["fit"], self.h2["names"]
        head = names.index("head")
        only_head = np.all((f["anchor"][self.h2["bones"]] == head) | (self.h2["weights"] < 1e-9), axis=1)
        q = hc.deform(f, self.h2, self.h1, np.full(only_head.sum(), head), self.h2["positions"][only_head])
        np.testing.assert_allclose(r[only_head], q, atol=1e-9)

    def test_skin_names_h1_nodes_two_per_vertex(self):
        self.assertLess(max(self.r["n0"].max(), self.r["n1"].max()), len(self.h1["names"]))
        self.assertTrue(((self.r["w"] >= 0.5) & (self.r["w"] <= 1.0)).all())


class RainTile(unittest.TestCase):
    @unittest.skipUnless(HAVE_H2, "needs export/h2/maps (Halo 2 disc)")
    def test_tile_is_a_small_dim_tinted_trace_a(self):
        img = hc.rain_texture(h2map.H2Map(hc.H2_SOURCE))
        self.assertEqual(img.size, (hc.RAIN_SIZE, hc.RAIN_SIZE))
        a = np.asarray(img).astype(float)
        self.assertEqual(a[..., 3].min(), 255)
        self.assertLessEqual(a[..., :3].max(), 255 * hc.RAIN_GAIN + 1)   # the brightest column is only as bright as the gain
        self.assertGreater(a[..., 2].mean(), a[..., 0].mean())             # blue tint
        self.assertGreater(a[..., :3].max(), 100)                          # not empty

    def test_runtime_flag_matches_the_c_define(self):
        text = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        self.assertIn(f"#define MODEL_SHADER_RAIN {cu.SHADER_RAIN}u", text)


class Cortana2Bake(unittest.TestCase):
    """cortana2 (docs/archive/graphics/SH4DER_CORTANA.md): the texture bake and the glint tile, and their numbers against the storyboard and the library."""

    def test_constants_are_the_storyboards_and_the_librarys(self):
        import importlib.util
        import re
        spec = importlib.util.spec_from_file_location("sb", ROOT / "tools" / "sh4der_cortana_storyboard.py")
        sb = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(sb)
        pairs = ((hc.C2_BODY, sb.BODY), (hc.C2_FLESH_GAIN, sb.FLESH_GAIN), (hc.C2_TINT_MIX, sb.TINT_MIX), (hc.C2_FLESH_ALPHA, sb.FLESH_ALPHA),
                 (hc.GLINT_INDEX, sb.GLINT["bitmap"]))
        for ours, theirs in pairs:
            self.assertAlmostEqual(ours, theirs, places=9)
        for ours, theirs in ((hc.C2_H2_TINT, sb.H2_TINT), (hc.GLINT_TINT, sb.GLINT["tint"])):
            self.assertEqual(tuple(ours), tuple(theirs))
        header = (ROOT / "third_party" / "sh4der-core" / "include" / "sh4der_holo.h").read_text(encoding="utf-8")
        self.assertAlmostEqual(float(re.search(r"#define SH4DER_HOLO_BODY\s+([0-9.]+)f", header).group(1)), hc.C2_BODY, places=6)
        self.assertTrue(hc.CORTANA2)   # she always has the new look

    def test_every_build_generates_her_package_before_the_preferred_models_step(self):
        """Her ruling ("she HAS to be EXACTLY like this"): tools/build-game.ps1 runs h2_cortana.py (package generation) on every build, right
        after --prepare-map and before apply_preferred_models, and fails the build if it fails. The package is tracked: the build writes its
        fresh copy under build/ (never over the tracked one, which made the image '-dirty') and stops when the bytes differ."""
        script = (ROOT / "tools" / "build-game.ps1").read_text(encoding="utf-8")
        prep = script.index("& $py $h2prep --prepare-map")
        gen = script.index("& $py $h2prep --no-preview --out $fresh")
        apply = script.index("apply_preferred_models.py")
        self.assertLess(prep, gen)
        self.assertLess(gen, apply)
        self.assertIn('throw "Cortana package generation failed', script[gen:apply])
        self.assertIn('build\\cortana_check.dcactor', script[:gen])
        self.assertIn("Get-FileHash $fresh", script[gen:apply])
        self.assertIn("commit the regenerated package", script[gen:apply])
        self.assertNotRegex(script, r"\$h2prep --no-preview\s*\n")   # never the bare call that rewrote the tracked package

    def test_out_option_writes_the_package_elsewhere(self):
        """--out: the build's check copy goes where it is told; the default is still the tracked package."""
        ap_src = (ROOT / "tools" / "assets" / "h2_cortana.py").read_text(encoding="utf-8")
        self.assertIn('ap.add_argument("--out", type=Path, default=OUTPUT', ap_src)
        self.assertIn("out=ns.out)", ap_src)

    def test_package_bytes_do_not_depend_on_the_clock(self):
        """Fixed zip timestamps: the same inputs give the same package, so the per-build regeneration rebuilds her model only on a real change."""
        import time
        tiers = {t: dict(positions=np.zeros((3, 3)), normals=np.tile([0.0, 0.0, 1.0], (3, 1)), uvs=np.zeros((3, 2)), triangles=np.array([[0, 1, 2]]),
                     n0=np.zeros(3, int), n1=np.zeros(3, int), w=np.ones(3)) for t in ("performance", "balanced", "fidelity")}
        from PIL import Image
        tex = Image.new("RGBA", (8, 8))
        with tempfile.TemporaryDirectory() as tmp:
            a, b = Path(tmp) / "a.dcactor", Path(tmp) / "b.dcactor"
            hc.package(tiers, {"names": ["n0"]}, tex, tex, out=a, glint=tex)
            time.sleep(2.1)   # past a zip timestamp step
            hc.package(tiers, {"names": ["n0"]}, tex, tex, out=b, glint=tex)
            self.assertEqual(a.read_bytes(), b.read_bytes())

    @unittest.skipUnless(HAVE_H2, "needs export/h2/maps (Halo 2 disc)")
    def test_texture_trim_clear_flesh_translucent_and_4444(self):
        """Halo 2 draws her body alpha blended by cortana_alpha: the circuit bands (alpha 0) are see-through, not opaque; no code is baked
        in (the rain is the runtime's own additive pass)."""
        import convert_bitmaps as cbm
        mp = h2map.H2Map(hc.H2_SOURCE)
        img = hc.texture(mp)
        a = np.asarray(img).astype(float) / 255
        h2a = np.asarray(mp.bitmap(hc.H2_TEXTURE)).astype(float)[..., 3] / 255
        self.assertEqual(img.size, (512, 512))
        np.testing.assert_allclose(a[h2a < 0.02][:, 3], 0.0, atol=0.03)                 # the bands: clear
        np.testing.assert_allclose(a[..., 3], h2a * hc.C2_FLESH_ALPHA, atol=0.01)       # alpha = Halo 2 alpha x 0.55 everywhere
        np.testing.assert_allclose(a[h2a > 0.98][:, 3], hc.C2_FLESH_ALPHA, atol=0.03)   # the flesh: translucent
        flesh = a[h2a > 0.98][:, :3].mean(0)
        self.assertGreater(flesh[2], flesh[0])
        self.assertGreater(flesh[0], flesh[1])     # violet-blue: blue, then red, then green
        h2rgb = np.asarray(mp.bitmap(hc.H2_TEXTURE)).astype(float)[..., :3] / 255
        np.testing.assert_allclose(a[h2a < 0.02][:, :3], h2rgb[h2a < 0.02], atol=0.03)   # the bands: Halo 2's own colour, no baked code strokes
        self.assertEqual(cu.encode_image(img)["fmt"], cbm.FMT_4444)

    def test_face_feather_constants_and_the_package_uses_it(self):
        """FACE FEATHER (the user 2026-10-27): the face front near-opaque (ARGB4444 14/15), feathered to the flesh alpha; main() bakes with it."""
        self.assertAlmostEqual(hc.FACE_ALPHA, 0.93)
        self.assertEqual(round(hc.FACE_ALPHA * 15), 14)
        self.assertEqual(hc.FACE_FEATHER, (0.25, 0.60))
        self.assertGreater(hc.FACE_ALPHA, hc.C2_FLESH_ALPHA)
        src = (ROOT / "tools" / "assets" / "h2_cortana.py").read_text(encoding="utf-8")
        self.assertIn('tex = texture(h2["map"], h2)', src)

    @unittest.skipUnless(HAVE_H2, "needs export/h2/maps (Halo 2 disc)")
    def test_face_feather_lifts_only_the_head_eyes_and_teeth(self):
        """With the mesh: the face front, eyes and teeth at FACE_ALPHA x Halo 2 alpha, the head's sides feathered between; the body, arms and
        hair texels and every band (alpha 0) unchanged, so her body's see-through circuit bands stay as they were."""
        from PIL import Image, ImageDraw
        h2 = hc.load_h2(hc.H2_SOURCE, hc.LOD)
        mp = h2["map"]
        old = np.asarray(hc.texture(mp)).astype(float) / 255
        new = np.asarray(hc.texture(mp, h2)).astype(float) / 255
        h2a = np.asarray(mp.bitmap(hc.H2_TEXTURE)).astype(float)[..., 3] / 255
        names = [s.split("\\")[-1] for s in h2["shaders"]]

        def mask(*mats):
            im = Image.new("L", (512, 512))
            d = ImageDraw.Draw(im)
            for t in h2["triangles"][np.isin(h2["materials"], [names.index(m) for m in mats])]:
                d.polygon([tuple(p) for p in h2["uvs"][t] * 512], fill=255)
            return np.asarray(im) > 0
        np.testing.assert_array_equal(new[..., :3], old[..., :3])                          # colour untouched
        other = mask("cortana_body", "cortana_arms", "cortana_hair")
        np.testing.assert_array_equal(new[other], old[other])                               # body, arms, hair: as before
        np.testing.assert_allclose(new[h2a < 0.02][:, 3], 0.0, atol=0.03)                  # bands still clear
        inner = mask("cortana_eyes", "cortana_teeth") & (h2a > 0.98)
        np.testing.assert_allclose(new[inner][:, 3], hc.FACE_ALPHA, atol=0.01)
        head = mask("cortana_head") & (h2a > 0.98) & ~mask("cortana_eyes", "cortana_teeth")
        ha = new[head][:, 3]
        self.assertGreaterEqual(ha.min(), hc.C2_FLESH_ALPHA - 0.01)
        self.assertLessEqual(ha.max(), hc.FACE_ALPHA + 0.01)
        self.assertGreater((ha > hc.FACE_ALPHA - 0.01).mean(), 0.25)                        # a face front at FACE_ALPHA
        self.assertGreater((ha < hc.C2_FLESH_ALPHA + 0.01).mean(), 0.15)                    # sides, ears, back at the flesh alpha

    @unittest.skipUnless(HAVE_A10, "assets_build/a10 not built")
    def test_glint_tile_is_ces_soft_flare_tinted(self):
        img = hc.glint_texture()
        a = np.asarray(img).astype(float) / 255
        self.assertEqual(img.size, (32, 32))
        self.assertEqual(a[..., 3].min(), 1.0)
        peak = a[..., :3].reshape(-1, 3)[a[..., :3].sum(-1).argmax()]
        np.testing.assert_allclose(peak / peak.max(), np.array(hc.GLINT_TINT) / max(hc.GLINT_TINT), atol=0.03)
        self.assertLess(a[0, 0, :3].sum(), a[16, 16, :3].sum())   # soft: dark corner, bright middle


class CutTriangle(unittest.TestCase):
    def test_keeps_the_outside_part_with_its_winding(self):
        made = []
        def cross(a, b):
            made.append((a, b))
            return 10 + len(made)
        dst = []
        self.assertTrue(hc.cut_tri([0, 1, 2], [True, False, True], cross, dst))
        self.assertEqual(made, [(0, 1), (1, 2)])
        self.assertEqual(dst, [[0, 11, 12], [0, 12, 2]])   # a quad, same turn as 0-1-2
        dst = []
        self.assertTrue(hc.cut_tri([0, 1, 2], [False, True, False], lambda a, b: (a, b), dst))
        self.assertEqual(dst, [[(0, 1), 1, (1, 2)]])
        self.assertFalse(hc.cut_tri([0, 1, 2], [False] * 3, cross, []))


@unittest.skipUnless(HAVE_H2, "needs export/h2/maps (Halo 2 disc)")
class HiddenLayers(unittest.TestCase):
    """hide_layers itself (not used by the package: HIDE_LAYERS off since 2026-10-27)."""
    @classmethod
    def setUpClass(cls):
        cls.raw = hc.load_h2()
        cls.h2 = hc.hide_layers(cls.raw)

    def test_teeth_gone_and_the_eyes_cut_to_the_cap_in_front_of_the_lids(self):
        short = [s.rsplit("\\", 1)[-1] for s in self.h2["shaders"]]
        m, P, T = self.h2["materials"], self.h2["positions"], self.h2["triangles"]
        self.assertEqual((m == short.index("cortana_teeth")).sum(), 0)
        eyes = np.unique(T[m == short.index("cortana_eyes")])
        self.assertGreater(len(eyes), 0)
        rp = self.raw["positions"]   # the whole head shell (hide_layers drops some of its hidden folds)
        head = self.raw["triangles"][self.raw["materials"] == short.index("cortana_head")]
        depth = hc._surface_distance(P[eyes], rp, head)[hc._inside(P[eyes], rp, head)]
        self.assertLess(depth.max(initial=0), 3e-4)   # only cut vertices, placed linearly: within 3 % of the 9 mm wide eye

    def test_mesh_stays_valid_and_skinned(self):
        h, n = self.h2, len(self.h2["positions"])
        self.assertLess(len(h["triangles"]), len(self.raw["triangles"]))
        self.assertEqual(len(np.unique(h["triangles"])), n)   # no orphan vertices
        for k in ("uvs", "normals", "bones", "weights"):
            self.assertEqual(len(h[k]), n)
        np.testing.assert_allclose(h["weights"].sum(1), 1.0, atol=1e-9)
        np.testing.assert_allclose(np.linalg.norm(h["normals"], axis=1), 1.0, atol=1e-6)
        self.assertEqual(len(h["materials"]), len(h["triangles"]))


@unittest.skipUnless(HAVE_A10, "assets_build/a10 not built")
class TieredBlob(unittest.TestCase):
    def test_three_geometries_and_the_tier_table(self):
        import struct
        donor = dict(cu.read_models((ASSETS / "models.pak").read_bytes()))[CORTANA]
        nodes = int(np.frombuffer(donor, "<u2", 1, 4)[0])
        rows = cu.read_skin(skin_text(nodes, [[0, 0, 32767]] * 3), donor)
        g = cu.parse_obj_materials(TRI.format(mat="m"))
        blob, stats = cu.build_blob(donor, g, {"m": {"kind": "additive", "two_sided": True}}, {"m": 1}, skin=rows,
                                    tiers={"performance": (g, rows), "balanced": (g, rows)})
        self.assertEqual(struct.unpack_from("<H", blob, 14)[0], 3)                      # geometries
        off, count = struct.unpack_from("<II", blob, 88)
        self.assertEqual((count, struct.unpack_from("<hh", blob, off)), (1, (1, 2)))  # Balanced 1, Fidelity 2
        perms = struct.unpack_from("<9I", blob, 36)[2]
        self.assertEqual(struct.unpack_from("<hh", blob, perms + 32), (0, 0))           # Performance near and far
        self.assertEqual([t["tier"] for t in stats["tiers"]], ["balanced", "fidelity"])
        plain, plain_stats = cu.build_blob(donor, g, {"m": {}}, {"m": 1}, skin=rows)
        self.assertEqual(struct.unpack_from("<II", plain, 88), (0, 0))
        self.assertNotIn("tiers", plain_stats)


@unittest.skipUnless(HAVE_H2 and HAVE_A10, "needs export/h2/maps (Halo 2 disc) and assets_build/a10")
class RealTiers(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tiers = hc.tier_meshes(hc.load_h1())

    def test_tiers_are_halo_2s_own_sections(self):
        """Halo 2's sections (HIDE_LAYERS off); Balanced + L6 teeth, Fidelity with Balanced's face (F-CORTANA-FACE, #34)."""
        self.assertEqual({t: len(m["triangles"]) for t, m in self.tiers.items()},
                         {"performance": 1162, "balanced": 1844, "fidelity": 2510})
        self.assertEqual({t: len(m["positions"]) for t, m in self.tiers.items()},
                         {"performance": 1569, "balanced": 1838, "fidelity": 1967})

    def test_balanced_and_up_share_one_face(self):
        """Her ruling 2026-11-06 (#34): Balanced keeps its own head skin and eyes, gains the L6 teeth; Fidelity takes that face."""
        bal, fid = hc.tier_section("balanced"), hc.tier_section("fidelity")
        l4 = hc.load_h2(hc.H2_SOURCE, hc.TIER_LODS["balanced"])
        short = [s.rsplit("\\", 1)[-1] for s in bal["shaders"]]
        def face(h):
            m = np.isin(h["materials"], [short.index(n) for n in ("cortana_head", "cortana_eyes", "cortana_teeth")])
            t = h["triangles"][m]
            return np.sort(h["positions"][t].reshape(len(t), -1), axis=0)
        np.testing.assert_array_equal(face(bal), face(fid))
        for h, n in ((bal, 70), (fid, 70)):
            self.assertEqual((h["materials"] == short.index("cortana_eyes")).sum(), n)
            self.assertEqual((h["materials"] == short.index("cortana_teeth")).sum(), 24)
        self.assertEqual((bal["materials"] == short.index("cortana_head")).sum(), (l4["materials"] == short.index("cortana_head")).sum())
        np.testing.assert_array_equal(bal["positions"][:len(l4["positions"])], l4["positions"])   # Balanced's own mesh first, unchanged

    def test_her_teeth_and_eyeballs_are_kept(self):
        """The user, 2026-10-27: her original, unchanged model; no layer is taken out (hide_layers is not used)."""
        self.assertFalse(hc.HIDE_LAYERS)
        raw = hc.load_h2()
        self.assertIs(hc.prepare(raw), raw)
        short = [s.rsplit("\\", 1)[-1] for s in raw["shaders"]]
        self.assertEqual((raw["materials"] == short.index("cortana_teeth")).sum(), 24)
        self.assertEqual((raw["materials"] == short.index("cortana_eyes")).sum(), 110)

    def test_every_tier_is_fitted_and_skinned_to_the_h1_rig(self):
        h1 = hc.load_h1()
        for t in self.tiers.values():
            self.assertLess(t["triangles"].max(), len(t["positions"]))
            self.assertLess(max(t["n0"].max(), t["n1"].max()), len(h1["names"]))
            self.assertAlmostEqual(np.ptp(t["positions"][:, 2]) / np.ptp(h1["positions"][:, 2]), 1.0, delta=0.05)

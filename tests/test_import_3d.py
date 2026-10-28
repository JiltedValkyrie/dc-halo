"""import_3d override manifest, per-map roots, file import validation and the single bitmap patch (convert_bitmaps).

Everything runs in temp roots: EXPORT / IMPORT are patched, the real export/ and import/ trees are never touched."""
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bitmaps as cbm  # noqa: E402
import import_3d as i3  # noqa: E402

TRI = "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nvn 0 0 1\nvn 0 0 1\nvn 0 0 1\nf 1/1/1 2/2/2 3/3/3\n"


class StoredUVRange(unittest.TestCase):
    def test_exported_signed_endpoint_round_trips(self):
        import numpy as np
        uv = np.array([[-32768 / 32767, 1 + 32768 / 32767], [1, 0]], dtype=np.float32)
        fitted, shift = i3.fit_uv(uv, 1, 1, "signed endpoint")
        self.assertEqual(shift, (0, 0))
        np.testing.assert_array_equal(fitted, uv)
        stored = np.rint(np.stack([fitted[:, 0], 1 - fitted[:, 1]], axis=-1) * 32767)
        np.testing.assert_array_equal(stored, [[-32768, -32768], [32767, 32767]])

    def test_truly_unrepresentable_span_still_fails(self):
        with self.assertRaises(i3.ImportMaterialError):
            i3.fit_uv([[-1.01, 0], [1, 1]], 1, 1, "too wide")


class Temp(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        for patch in (mock.patch.object(i3, "EXPORT", self.tmp / "export" / "3d"),
                      mock.patch.object(i3, "IMPORT", self.tmp / "import" / "3d")):
            patch.start()
            self.addCleanup(patch.stop)

    def obj(self, name, body):
        f = self.tmp / "src" / name
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text(body)
        return f

    def png(self, name, mode="RGBA", fmt="PNG"):
        f = self.tmp / "src" / name
        f.parent.mkdir(parents=True, exist_ok=True)
        Image.new(mode, (4, 4), (255, 0, 0, 255) if mode == "RGBA" else (255, 0, 0)).save(f, fmt)
        return f


class Roots(Temp):
    def test_a10_keeps_flat_legacy_roots(self):
        self.assertEqual(i3.export_root("a10"), i3.EXPORT)
        self.assertEqual(i3.import_root("a10"), i3.IMPORT)

    def test_other_maps_get_their_own_folder(self):
        self.assertEqual(i3.export_root("a30"), i3.EXPORT / "a30")
        self.assertEqual(i3.import_root("a30"), i3.IMPORT / "a30")
        self.assertEqual(i3.manifest_path("a30"), i3.IMPORT / "a30" / "overrides.json")


class Manifest(Temp):
    def test_missing_manifest_is_empty(self):
        self.assertEqual(i3.load_manifest("a10"), {"models": {}, "bsp": {}, "textures": {}})

    def test_broken_manifest_is_empty(self):
        i3.manifest_path("a10").parent.mkdir(parents=True)
        i3.manifest_path("a10").write_text("{not json")
        self.assertEqual(i3.load_manifest("a10")["models"], {})

    def test_set_and_read_per_kind_and_map(self):
        i3.set_override("a10", "model", "characters/marine", True)
        i3.set_override("a10", "bsp", "a10a", False)
        i3.set_override("a30", "texture", "panel_12", True)
        m = i3.load_manifest("a10")
        self.assertEqual(m["models"], {"characters/marine": {"enabled": True}})
        self.assertEqual(m["bsp"], {"a10a": {"enabled": False}})
        self.assertTrue(i3.override_enabled("a30", "texture", "panel_12", False))
        self.assertFalse(i3.override_enabled("a10", "texture", "panel_12", False))
        self.assertFalse(list(i3.manifest_path("a10").parent.glob("*.tmp")))

    def test_no_entry_uses_default(self):
        self.assertTrue(i3.override_enabled("a10", "model", "devices/H2_Cortana", True))
        self.assertFalse(i3.override_enabled("a10", "model", "devices/H2_Cortana", False))

    def test_entry_beats_default(self):
        i3.set_override("a10", "model", "x/y", False)
        self.assertFalse(i3.override_enabled("a10", "model", "x/y", True))

    def test_unknown_kind(self):
        with self.assertRaises(ValueError):
            i3.set_override("a10", "mesh", "k", True)


class ImportFiles(Temp):
    def test_model_copy_and_manifest(self):
        src = self.obj("edit.obj", "o G0_P0\n" + TRI)
        dest = i3.import_files("a10", "model", "characters/marine", src)
        self.assertEqual(dest, i3.IMPORT / "characters" / "marine" / "marine.obj")
        self.assertEqual(dest.read_text(), src.read_text())
        self.assertTrue(i3.override_enabled("a10", "model", "characters/marine", False))
        self.assertEqual(i3.parse_obj(dest, i3.MODEL_RE).keys(), {(0, 0)})

    def test_model_other_map_and_disabled(self):
        dest = i3.import_files("a30", "model", "weapons/pistol", self.obj("e.obj", "o G1_P2\n" + TRI), enable=False)
        self.assertEqual(dest, i3.IMPORT / "a30" / "weapons" / "pistol" / "pistol.obj")
        self.assertFalse(i3.override_enabled("a30", "model", "weapons/pistol", True))

    def test_bsp(self):
        dest = i3.import_files("a10", "bsp", "a10a", self.obj("lvl.obj", "o C3_M1\n" + TRI))
        self.assertEqual(dest, i3.IMPORT / "level" / "a10a" / "a10a.obj")
        self.assertEqual(i3.bsp_overrides("a10a").keys(), {(3, 1)})

    def test_obj_without_groups_is_refused_and_nothing_written(self):
        with self.assertRaisesRegex(ValueError, "G<n>_P<n>"):
            i3.import_files("a10", "model", "a/b", self.obj("bad.obj", "o Cube\n" + TRI))
        with self.assertRaisesRegex(ValueError, "C<n>_M<n>"):
            i3.import_files("a10", "bsp", "a10a", self.obj("bad2.obj", "o G0_P0\n" + TRI))
        self.assertFalse(i3.IMPORT.exists())

    def test_missing_file(self):
        with self.assertRaisesRegex(ValueError, "not found"):
            i3.import_files("a10", "model", "a/b", self.tmp / "nope.obj")

    def test_texture_png_copy(self):
        dest = i3.import_files("a10", "texture", "panel_5", self.png("p.png"))
        self.assertEqual(dest, i3.IMPORT / "textures" / "panel_5.png")
        self.assertEqual(i3.texture_override_path("a10", "panel_5"), dest)

    def test_texture_other_format_becomes_png(self):
        dest = i3.import_files("a10", "texture", "t_1", self.png("p.jpg", "RGB", "JPEG"))
        with Image.open(dest) as im:
            self.assertEqual(im.format, "PNG")

    def test_texture_not_an_image(self):
        bad = self.obj("x.png", "hello")
        with self.assertRaisesRegex(ValueError, "not a readable image"):
            i3.import_files("a10", "texture", "t_1", bad)

    def test_texture_toggle(self):
        i3.import_files("a10", "texture", "t_1", self.png("p.png"))
        i3.set_override("a10", "texture", "t_1", False)
        self.assertIsNone(i3.texture_override_path("a10", "t_1"))
        i3.set_override("a10", "texture", "t_1", True)
        self.assertIsNotNone(i3.texture_override_path("a10", "t_1"))

    def test_legacy_texture_without_entry_applies(self):
        f = i3.IMPORT / "textures" / "old_9.png"
        f.parent.mkdir(parents=True)
        Image.new("RGBA", (2, 2)).save(f)
        self.assertEqual(i3.texture_override_path("a10", "old_9"), f)
        self.assertIsNone(i3.texture_override_path("a10", "missing_1"))

    def test_never_writes_into_export(self):
        i3.import_files("a10", "model", "a/b", self.obj("e.obj", "o G0_P0\n" + TRI))
        self.assertFalse(i3.EXPORT.exists())


class Overrides(Temp):
    def fake(self, d="characters/marine"):
        tag = mock.Mock(index=7)
        tag.node = {"base map u scale": 1.0, "base map v scale": 1.0, "shaders": [],
                    "geometries": [{"parts": [{"vertex count": 3, "triangle count": 1, "shader index": -1}]}]}   # one drawn part G0_P0 (import_3d.original_parts)
        return tag, {7: d}

    def test_model_overrides_gate_on_manifest(self):
        tag, names = self.fake()
        i3.import_files("a10", "model", "characters/marine", self.obj("e.obj", "o G0_P0\n" + TRI))
        self.assertEqual(set(i3.model_overrides(None, tag, names)), {(0, 0)})
        i3.set_override("a10", "model", "characters/marine", False)
        self.assertEqual(i3.model_overrides(None, tag, names), {})

    def test_model_overrides_legacy_file_without_entry(self):
        tag, names = self.fake("devices/H2_Cortana")
        f = i3.IMPORT / "devices" / "H2_Cortana" / "H2_Cortana.obj"
        f.parent.mkdir(parents=True)
        f.write_text("o G0_P0\n" + TRI)
        self.assertEqual(set(i3.model_overrides(None, tag, names)), {(0, 0)})

    def test_model_overrides_read_the_map_root(self):
        tag, names = self.fake()
        i3.import_files("a30", "model", "characters/marine", self.obj("e.obj", "o G0_P0\n" + TRI))
        self.assertEqual(i3.model_overrides(None, tag, names), {})
        self.assertEqual(set(i3.model_overrides(None, tag, names, "a30")), {(0, 0)})

    def test_bsp_overrides_disabled(self):
        i3.import_files("a10", "bsp", "a10a", self.obj("l.obj", "o C0_M0\n" + TRI), enable=False)
        self.assertEqual(i3.bsp_overrides("a10a"), {})


class ClearOverride(Temp):
    def test_clear_keeps_file_and_disables(self):
        dest = i3.import_files("a10", "model", "a/b", self.obj("e.obj", "o G0_P0\n" + TRI))
        i3.clear_override("a10", "model", "a/b")
        self.assertTrue(dest.exists())
        self.assertFalse(i3.override_enabled("a10", "model", "a/b", True))

    def test_clear_delete(self):
        dest = i3.import_files("a10", "texture", "t_1", self.png("p.png"))
        i3.clear_override("a10", "texture", "t_1", delete_file=True)
        self.assertFalse(dest.exists())
        self.assertNotIn("t_1", i3.load_manifest("a10")["textures"])
        self.assertIsNone(i3.texture_override_path("a10", "t_1"))


class ApplyCommand(unittest.TestCase):
    def test_commands(self):
        with mock.patch.dict(sys.modules, {"build_map": mock.Mock(has_vehicles=lambda n: n == "a30")}):
            c = i3.apply_command("a10", "model", "x/y", 12)
            self.assertEqual(c[0], sys.executable)
            self.assertEqual(c[2:], ["--map", "a10", "--only-model", "12"])
            self.assertTrue(c[1].endswith("convert_models.py"))
            c = i3.apply_command("a10", "bsp", "a10a")
            self.assertEqual(c[2:], ["--map", "a10", "--bsp", "a10a"])
            c = i3.apply_command("a30", "texture", "t_3", 3)
            self.assertEqual(c[2:], ["--map", "a30", "--only-tag", "3", "--vehicle-lod"])
            self.assertTrue(c[1].endswith("convert_bitmaps.py"))

    def test_tag_required(self):
        with self.assertRaises(ValueError):
            i3.apply_command("a10", "model", "x/y")


class BitmapPatch(unittest.TestCase):
    @staticmethod
    def pak(entries):
        """entries: (tag, bi, blob) -> bitmaps.pak bytes via the converter's own writer."""
        rows, blobs = [], bytearray()
        for tag, bi, blob in entries:
            while len(blobs) % 32:
                blobs.append(0)
            rows.append((tag, bi, len(blobs), len(blob), 8, 8, 8, 0, 1, 5, 1))
            blobs += blob
        return cbm.pack_pak(rows, blobs)

    @staticmethod
    def read(pak):
        count, = struct.unpack_from("<I", pak, 4)
        out = []
        for i in range(count):
            idx, off, size, ow, oh, side, fmt, flags, mips, bi, height = struct.unpack_from("<IIIHHHBBBBH8x", pak, 8 + i * 32)
            out.append((idx, bi, pak[off:off + size], side, fmt))
        return out

    def test_patch_replaces_only_that_tag(self):
        pak = self.pak([(1, 0, b"A" * 40), (2, 0, b"B" * 70), (2, 1, b"C" * 5), (3, 0, b"D" * 33)])
        new = [(0, 16, 16, 16, 0, 2, 5, 1, b"X" * 100)]
        out = self.read(cbm.replace_tag_entries(pak, 2, new))
        self.assertEqual([(e[0], e[1]) for e in out], [(1, 0), (2, 0), (3, 0)])
        self.assertEqual(out[0][2], b"A" * 40)
        self.assertEqual(out[1][2], b"X" * 100)
        self.assertEqual(out[1][3:], (16, 2))
        self.assertEqual(out[2][2], b"D" * 33)

    def test_same_content_is_byte_identical(self):
        pak = self.pak([(1, 0, b"A" * 40), (2, 0, b"B" * 70)])
        same = [(0, 8, 8, 8, 0, 1, 5, 1, b"B" * 70)]
        self.assertEqual(cbm.replace_tag_entries(pak, 2, same), pak)

    def test_new_tag_is_appended(self):
        pak = self.pak([(1, 0, b"A" * 40)])
        out = self.read(cbm.replace_tag_entries(pak, 9, [(0, 8, 8, 8, 0, 1, 5, 1, b"Z" * 8)]))
        self.assertEqual([e[0] for e in out], [1, 9])

    def test_not_a_pak(self):
        with self.assertRaises(ValueError):
            cbm.replace_tag_entries(b"nope" * 4, 1, [])


class TextureOverrideHook(Temp):
    def test_hook_resizes_and_keeps_alpha(self):
        tag = mock.Mock(index=4, path="levels\\a10\\bitmaps\\panel generic")
        name = "panel_generic_4"
        base = Image.new("RGBA", (8, 8), (0, 0, 0, 255))
        with mock.patch.object(cbm, "MAP_ID", "a10"):
            self.assertIs(cbm.apply_texture_override(tag, base), base)
            src = self.tmp / "src.png"
            Image.new("RGBA", (16, 16), (10, 20, 30, 128)).save(src)
            i3.import_files("a10", "texture", name, src)
            out = cbm.apply_texture_override(tag, base)
            self.assertEqual(out.size, (8, 8))
            self.assertEqual(out.getpixel((0, 0))[3], 128)
            i3.set_override("a10", "texture", name, False)
            self.assertIs(cbm.apply_texture_override(tag, base), base)


if __name__ == "__main__":
    unittest.main()

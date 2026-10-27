"""The DREAMCAST MAGIC viewer's FACE toggle data (the user 2026-10-27: "Let me toggle between them in the gallery"): Cortana's 512 px body map WITHOUT the
face feather (h2_cortana.GALLERY_ORIGINAL, actor.json "gallery") rides in her package for the viewer only, and build_gallery.py stores it at texture row data
index 0xB1 (FACE_ORIGINAL_DATA_INDEX) under her body map's id. The game never reads it: apply_preferred_models builds from "materials" and "extras" only."""
import io
import json
import re
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import build_gallery as bg  # noqa: E402
import convert_bitmaps as cbm  # noqa: E402
import custom_models as cmod  # noqa: E402
import h2_cortana as h2c  # noqa: E402

PACKAGE = ROOT / "import" / "prefer" / "characters" / "cortana" / "cortana.dcactor"
BODY = "preferred\\characters\\cortana\\cortana\\cortana"


class IndexTests(unittest.TestCase):
    def test_index_and_docstring(self):
        self.assertEqual(bg.FACE_ORIGINAL_DATA_INDEX, 0xB1)
        self.assertNotIn(bg.FACE_ORIGINAL_DATA_INDEX, (0, bg.HERO512_DATA_INDEX, bg.BUMP_DATA_INDEX))
        self.assertLess(bg.FACE_ORIGINAL_DATA_INDEX, bg.CC_COPY_DATA_INDEX)
        self.assertIn("0xB1", bg.__doc__)

    def test_default_pick_never_takes_it(self):
        """gallery.h: the default pick of (tag, 0) takes index 0 or the 0xB0 twin only, so the 0xB1 map is bound only on the viewer's ask."""
        gh = (ROOT / "src" / "gallery.h").read_text(encoding="utf-8")
        self.assertRegex(gh, r"#define GALLERY_ALT_DATA_INDEX 0xB0\b")
        body = re.search(r"gallery_tex_candidate\([^)]*\)\s*\{(.*?)\n\}", gh, re.S).group(1)
        self.assertNotIn("0xB1", body)


class PackageRowTests(unittest.TestCase):
    def make(self, root, side=512, material="cortana"):
        rng = np.random.default_rng(3)
        px = rng.integers(0, 256, (side, side, 4), dtype=np.uint8)
        png = io.BytesIO()
        Image.fromarray(px, "RGBA").save(png, "PNG")
        meta = {"format": 1, "materials": {"cortana": {"texture": "textures/cortana.png", "kind": "alpha"}},
                "gallery": {"face_original": {"material": material, "texture": h2c.GALLERY_ORIGINAL}}}
        path = root / "import" / "prefer" / "characters" / "cortana" / "cortana.dcactor"
        path.parent.mkdir(parents=True)
        with zipfile.ZipFile(path, "w") as z:
            z.writestr("actor.json", json.dumps(meta))
            z.writestr("model.obj", "")
            z.writestr("textures/cortana.png", png.getvalue())
            z.writestr(h2c.GALLERY_ORIGINAL, png.getvalue())

    def rows(self, root):
        (root / "a10").mkdir(exist_ok=True)
        names = [(b"mtib", BODY if t == 7 else f"x{t}", 1) for t in range(10)]
        (root / "a10" / "tagindex.bin").write_bytes(cmod.write_tagindex(names))
        old = bg.ROOT
        bg.ROOT = root
        try:
            return bg.package_gallery_rows(root, "a10", "characters\\cortana\\cortana", {7: None, 9: None})
        finally:
            bg.ROOT = old

    def test_row_under_the_body_map(self):
        with tempfile.TemporaryDirectory() as d:
            self.make(Path(d))
            rows = self.rows(Path(d))
        self.assertEqual(len(rows), 1)
        src, index, e = rows[0]
        self.assertEqual((src, index), (7, 0xB1))
        self.assertEqual((e[0], e[3], e[5], e[6], e[7]), (7, 512, cbm.FMT_4444, cbm.F_TWIDDLE | cbm.F_MIPS | cbm.F_VQ, 10))
        self.assertGreater(len(e[8]), 2048)

    def test_no_package_no_row(self):
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(self.rows(Path(d)), [])

    def test_unknown_material_stops(self):
        with tempfile.TemporaryDirectory() as d:
            self.make(Path(d), material="nobody")
            with self.assertRaises(ValueError):
                self.rows(Path(d))


@unittest.skipUnless(PACKAGE.is_file(), "no import/prefer Cortana package")
class ShippedPackageTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with zipfile.ZipFile(PACKAGE) as z:
            cls.files = {n: z.read(n) for n in z.namelist()}
        cls.meta = json.loads(cls.files["actor.json"])

    def test_named_for_the_gallery_only(self):
        self.assertEqual(self.meta["gallery"], {"face_original": {"material": "cortana", "texture": h2c.GALLERY_ORIGINAL}})
        self.assertIn(h2c.GALLERY_ORIGINAL, self.files)
        game = {(s or {}).get("texture") for part in ("materials", "extras") for s in (self.meta.get(part) or {}).values()}
        self.assertNotIn(h2c.GALLERY_ORIGINAL, game)   # apply_preferred_models encodes these only

    def test_original_is_the_flat_alpha(self):
        feather = np.asarray(Image.open(io.BytesIO(self.files["textures/cortana.png"])).convert("RGBA")).astype(int)
        original = np.asarray(Image.open(io.BytesIO(self.files[h2c.GALLERY_ORIGINAL])).convert("RGBA")).astype(int)
        self.assertEqual(feather.shape, original.shape)
        self.assertEqual(feather.shape[0], 512)
        self.assertTrue((feather[..., :3] == original[..., :3]).all())      # the feather only lifts alpha
        self.assertLessEqual(int(original[..., 3].max()), round(255 * h2c.C2_FLESH_ALPHA) + 1)   # flat x0.55
        self.assertTrue((original[..., 3] <= feather[..., 3] + 1).all())
        lifted = feather[..., 3] > original[..., 3] + 8
        self.assertGreater(int(lifted.sum()), 1000)                         # the face front
        self.assertLess(lifted.mean(), 0.25)                                # ... and not the body


if __name__ == "__main__":
    unittest.main()

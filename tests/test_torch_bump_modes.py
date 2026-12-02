"""F-TORCH-BUMP-B40 bake modes (tools/assets/torch_bump.py): DCE_TORCH_BUMP unset = nothing, 1 = clean base pictures, layers = baked relief kept, bump on top."""
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "assets"))
import torch_bump  # noqa: E402

BUMP = chr(92).join(["levels", "b40", "bitmaps", "b40_cliff_wall_bump"])


class Modes(unittest.TestCase):
    def setUp(self):
        self.old = os.environ.pop("DCE_TORCH_BUMP", None)

    def tearDown(self):
        os.environ.pop("DCE_TORCH_BUMP", None)
        if self.old is not None:
            os.environ["DCE_TORCH_BUMP"] = self.old

    def test_off(self):
        self.assertEqual(torch_bump.mode(), "0")
        self.assertIsNone(torch_bump.side("b40", BUMP))
        self.assertFalse(torch_bump.keeps_relief())

    def test_one_clean(self):
        os.environ["DCE_TORCH_BUMP"] = "1"
        self.assertEqual(torch_bump.side("b40", BUMP), 64)
        self.assertFalse(torch_bump.keeps_relief())

    def test_layers_keeps_relief(self):
        os.environ["DCE_TORCH_BUMP"] = "layers"
        self.assertEqual(torch_bump.side("b40", BUMP), 64)
        self.assertTrue(torch_bump.keeps_relief())
        self.assertIsNone(torch_bump.side("a10", BUMP))

    def bake_all(self, d):
        for map_id in torch_bump.MAPS:   # the image switch is for every listed map (F-TORCH-BUMP-ROLLOUT: a10, a30, a50, b30, b40, c10, c20, d20, d40)
            m = Path(d) / map_id
            m.mkdir(exist_ok=True)
            for part in torch_bump.PARTS:
                torch_bump.note(map_id, m, part)

    def test_record_and_check(self):
        os.environ["DCE_TORCH_BUMP"] = "1"   # a listed map takes its MODES entry ("layers", the b23 soft relief)
        with tempfile.TemporaryDirectory() as d:
            self.bake_all(d)
            self.assertEqual(torch_bump._read(Path(d) / "b40")["torch_bump"], {"bitmaps": "layers", "bsp": "layers"})
            self.assertEqual(torch_bump.check("1", d), [])
            self.assertTrue(torch_bump.check("0", d))

    def test_check_refuses_a_stale_clean_bake(self):
        os.environ["DCE_TORCH_BUMP"] = "1"   # #490: a bitmaps bake in mode "1" (clean bases, step 1 before the undo) is not the tree's "layers"
        with tempfile.TemporaryDirectory() as d:
            self.bake_all(d)
            for map_id in torch_bump.MAPS:
                rec = torch_bump._read(Path(d) / map_id)
                rec["torch_bump"]["bitmaps"] = "1"
                (Path(d) / map_id / torch_bump.RECORD).write_text(json.dumps(rec), encoding="utf-8")
            bad = torch_bump.check("1", d)
            self.assertEqual(len(torch_bump.MAPS), len(bad), bad)
            self.assertTrue(all("bitmaps were baked in mode 1, this map's mode is layers" in b and "DCE_TORCH_BUMP=1" in b for b in bad), bad)
            self.assertTrue(torch_bump.check("0", d))


if __name__ == "__main__":
    unittest.main()

"""Halo 2 maps in the map editor: textures from the h2bm packs, props from objects.pl."""
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRATCH = Path(r"J:\dev\kosmos-scratch\tmp")     # temp folders never go to the system drive
SCRATCH.mkdir(parents=True, exist_ok=True)
sys.path.insert(0, str(ROOT))

ZANZIBAR = ROOT / "assets_build" / "h2" / "zanzibar" / "zanzibar.dcb"


@unittest.skipUnless(ZANZIBAR.is_file(), "no built Halo 2 zanzibar map")
class Halo2Catalog(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from tools.mapeditor.catalog import Catalog
        cls.catalog = Catalog.open(None, "h2/zanzibar")

    @classmethod
    def tearDownClass(cls):
        cls.catalog.close()

    def test_every_bsp_material_has_its_picture_in_the_h2bm_pack(self):
        bsp = self.catalog.bsp(0)
        for mat in bsp.materials:
            if mat.bitmap is None:
                continue
            with self.subTest(tag=mat.bitmap):
                img = self.catalog.texture(mat.bitmap)
                self.assertIsNotNone(img)
                self.assertEqual(img.shape[2], 4)

    def test_props_come_from_objects_pl_with_their_models(self):
        props = self.catalog.placements()
        self.assertEqual(len(props), 114)      # one per row of zanzibar.objects.pl
        self.assertTrue(all(p.kind == "scenery" for p in props))
        for p in props[:5]:
            with self.subTest(key=p.key):
                self.assertIn(p.model_tag, self.catalog.models)
                self.catalog.model(p.model_tag)  # the prop's mesh reads from objects.props.pak

    def test_a_prop_can_be_shown_as_model_and_deleted_and_put_back(self):
        from tools.mapeditor.state import EditorState
        with tempfile.TemporaryDirectory(dir=SCRATCH) as tmp:
            state = EditorState(self.catalog, autosave=False, project_dir=Path(tmp),
                                recommended=False)
            key = next(e.key for e in state.entities() if e.kind == "scenery")
            self.assertTrue(state.set_representation([key], "mesh").changed)
            card = state.set_representation([key], "card")
            self.assertEqual(card.changed, [])          # no flat picture for a Halo 2 prop yet
            self.assertTrue(state.delete([key]).changed)
            self.assertTrue(state.lookup(key).disabled)
            self.assertTrue(state.restore([key]).changed)
            self.assertFalse(state.lookup(key).disabled)


if __name__ == "__main__":
    unittest.main()

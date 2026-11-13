"""#315 (Lead 2026-11-12): with impostors deprecated, a map build's impostors step bakes only the rows its cutscene cards copy (cutscene_cards.py:
cinematics.bin card actors + .pl card rows), the full bake only with --bake-impostors. A change of the packs, the card tags or the bake scripts
rebakes the card rows (the stale-card check). Proof on the 10 campaign maps (2026-11-12): cutscene_cards.pak byte-identical to the full bake's."""
import contextlib
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tests"))
import build_map as bm   # noqa: E402
from test_cutscene_cards import dcci, dcpl   # noqa: E402


class Scene(unittest.TestCase):
    """A small synthetic map: actor 7 (model 30) becomes a card in its scene, actor 9 (model 32) stays a mesh; .pl rows 40 (card) and 42 (mesh)."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.B = Path(self.tmp.name)
        self.map = self.B / "c40"
        (self.map / "campaign").mkdir(parents=True)
        (self.map / "bsp").mkdir()
        (self.map / "campaign" / "cinematics.bin").write_bytes(dcci([(0, 3, 7, 30), (0, 3, 9, 32), (1, 18, 7, 2), (1, 18, 9, 1)]))
        (self.map / "bsp" / "x.pl").write_bytes(dcpl([(40, 2), (42, 1)]))
        (self.map / "models.pak").write_bytes(b"DCMP models")
        (self.map / "impostors.pak").write_bytes(b"DCIP full bake")
        self.patch = mock.patch.object(bm, "B", self.B)
        self.patch.start()

    def tearDown(self):
        self.patch.stop()
        self.tmp.cleanup()

    def test_only_the_card_tags_are_baked(self):
        self.assertEqual(bm.impostor_card_args("c40"), ["--only-model", "30,40"])

    def test_a_current_record_keeps_them_and_a_change_rebakes_them(self):
        record = self.map / bm.IMPOSTOR_CARD_INPUTS
        record.write_text(json.dumps(bm.impostor_card_record("c40")), encoding="utf-8")
        self.assertIsNone(bm.impostor_card_args("c40"))
        (self.map / "models.pak").write_bytes(b"DCMP models, one changed")   # the stale-card check: a models change rebakes the cards
        self.assertEqual(bm.impostor_card_args("c40"), ["--only-model", "30,40"])
        record.write_text(json.dumps(bm.impostor_card_record("c40")), encoding="utf-8")
        (self.map / "bsp" / "x.pl").write_bytes(dcpl([(40, 2), (42, 2)]))   # a new card row in the editor
        self.assertEqual(bm.impostor_card_args("c40"), ["--only-model", "30,40,42"])
        record.write_text(json.dumps(bm.impostor_card_record("c40")), encoding="utf-8")
        with mock.patch.object(bm, "IMPOSTOR_CARD_SOURCES", ("tools/assets/cutscene_cards.py",)):   # another bake script: rebake
            self.assertEqual(bm.impostor_card_args("c40"), ["--only-model", "30,40,42"])

    def test_the_encoder_and_the_disc_are_in_the_key(self):
        # Parity 315b: convert_bitmaps (decode, tint, VQ encoder) and halotags (tag reader) are bake sources; the map's tags come from the disc
        sources = bm.impostor_card_record("c40")["sources"]
        for s in ("tools/assets/bake_impostors.py", "tools/assets/convert_bitmaps.py", "tools/assets/halotags.py", "tools/assets/cortana_card.py"):
            self.assertIn(s, sources)
        record = self.map / bm.IMPOSTOR_CARD_INPUTS
        record.write_text(json.dumps(bm.impostor_card_record("c40")), encoding="utf-8")
        real = bm.step_stamps.sha16
        with mock.patch.object(bm.step_stamps, "sha16", side_effect=lambda p: "encoder-edit" if Path(p).name == "convert_bitmaps.py" else real(p)):
            self.assertEqual(bm.impostor_card_args("c40"), ["--only-model", "30,40"])   # an encoder change rebakes the cards
        self.assertIsNone(bm.impostor_card_args("c40"))
        disc = self.B / "halo.iso"
        disc.write_bytes(b"one disc")
        with mock.patch.dict(bm.os.environ, {"HALO_XISO": str(disc)}):
            record.write_text(json.dumps(bm.impostor_card_record("c40")), encoding="utf-8")
            self.assertIsNone(bm.impostor_card_args("c40"))
            disc.write_bytes(b"another, updated disc")   # other size and time: another map file
            self.assertEqual(bm.impostor_card_args("c40"), ["--only-model", "30,40"])
            self.assertNotIn(str(disc), record.read_text(encoding="utf-8"))   # the path is never written
        other = self.B / "other.iso"
        other.write_bytes(b"one disc")
        with mock.patch.dict(bm.os.environ, {"HALO_XISO": str(other)}):   # another disc file, even with the same bytes
            self.assertEqual(bm.impostor_card_args("c40"), ["--only-model", "30,40"])

    def test_a_map_with_no_card_row_bakes_nothing(self):
        (self.map / "campaign" / "cinematics.bin").unlink()
        (self.map / "bsp" / "x.pl").write_bytes(dcpl([(42, 1)]))
        self.assertIsNone(bm.impostor_card_args("c40"))

    def build(self, **kw):
        ran = []
        table = {"impostors": ["tools/assets/bake_impostors.py", "--map", "c40"]}
        with mock.patch.object(bm, "steps", return_value=table), mock.patch.object(bm, "check_cs_patch"), \
             mock.patch.object(bm, "record_bake"), mock.patch.object(bm, "run", side_effect=lambda c, env=None: ran.append(c)), \
             contextlib.redirect_stdout(io.StringIO()) as out:
            bm.build("c40", **kw)
        return ran, out.getvalue()

    def test_the_map_build_bakes_the_cards_and_records_them(self):
        ran, _ = self.build()
        self.assertEqual(ran, [["tools/assets/bake_impostors.py", "--map", "c40", "--only-model", "30,40"]])
        self.assertTrue((self.map / bm.IMPOSTOR_CARD_INPUTS).is_file())
        self.assertFalse((self.map / bm.IMPOSTOR_INPUTS).exists())   # the full bake's record is not claimed by a card bake
        ran, out = self.build(only={"impostors"})   # the documented refresh (--only impostors,cutscene-cards): current, nothing to do
        self.assertEqual(ran, [])
        self.assertIn("kept (the cutscene card rows are current", out)

    def test_bake_impostors_is_the_full_bake(self):
        ran, _ = self.build(rebake_impostors=True)
        self.assertEqual(ran, [["tools/assets/bake_impostors.py", "--map", "c40"]])
        self.assertTrue((self.map / bm.IMPOSTOR_INPUTS).is_file())

    def test_a10_bakes_its_cards_the_same_way(self):
        (self.B / "c40").rename(self.B / "a10")
        seen = []
        with mock.patch.object(bm.subprocess, "run", side_effect=lambda command, check: seen.append(command)), mock.patch.object(bm, "record_bake"), \
             contextlib.redirect_stdout(io.StringIO()):
            bm.run_a10_step("impostors")
            bm.run_a10_step("impostors")   # recorded: kept
            bm.run_a10_step("impostors", bake_impostors=True)
        self.assertEqual(len(seen), 2)
        self.assertEqual(seen[0][-2:], ["--only-model", "30,40"])
        self.assertEqual(seen[1][-1], "--preview")   # the full bake with the editor previews


if __name__ == "__main__":
    unittest.main()

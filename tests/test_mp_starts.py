"""Multiplayer start point edits: profile rows, mpgame.bin rows and the editor state."""
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRATCH = Path(r"J:\dev\kosmos-scratch\tmp")     # temp folders never go to the system drive
SCRATCH.mkdir(parents=True, exist_ok=True)
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tools" / "assets"))

import cutscene_profiles as cp  # noqa: E402
import export_netgame as en  # noqa: E402
import mp_starts as ms  # noqa: E402

from tools.mapeditor import mpstarts as MS  # noqa: E402

SOURCE = [
    ((1.0, 2.0, 3.0), 0.5, 0, 0, (12, 0, 0, 0)),
    ((4.0, 5.0, 6.0), 1.5, 1, 0, (1, 0, 0, 0)),
    ((7.0, 8.0, 9.0), 2.5, -1, 0, (2, 0, 0, 0)),
]


class ApplyRowsTests(unittest.TestCase):
    def test_a_move_changes_only_the_named_fields(self):
        rows = [{"index": 1, "pos": [40.0, 50.0, 60.0], "was": [4.0, 5.0, 6.0]}]
        starts, skipped = ms.apply_rows(SOURCE, rows)
        self.assertEqual(skipped, [])
        self.assertEqual(starts[1], ((40.0, 50.0, 60.0), 1.5, 1, 0, (1, 0, 0, 0)))
        self.assertEqual(starts[0], SOURCE[0])
        self.assertEqual(starts[2], SOURCE[2])

    def test_a_removed_start_is_dropped_and_the_rest_keep_their_order(self):
        starts, _ = ms.apply_rows(SOURCE, [{"index": 0, "remove": True}])
        self.assertEqual(starts, SOURCE[1:])

    def test_an_added_start_comes_last_with_defaults(self):
        starts, _ = ms.apply_rows(SOURCE, [{"pos": [9.0, 9.0, 9.0]}])
        self.assertEqual(len(starts), 4)
        self.assertEqual(starts[3], ((9.0, 9.0, 9.0), 0.0, ms.NO_TEAM, 0, ms.DEFAULT_TYPES))

    def test_a_row_whose_source_start_moved_is_skipped(self):
        rows = [{"index": 1, "pos": [0.0, 0.0, 0.0], "was": [99.0, 5.0, 6.0]}]
        starts, skipped = ms.apply_rows(SOURCE, rows)
        self.assertEqual(starts, SOURCE)
        self.assertEqual(skipped, rows)

    def test_a_row_past_the_end_is_skipped(self):
        starts, skipped = ms.apply_rows(SOURCE, [{"index": 7, "remove": True}])
        self.assertEqual(starts, SOURCE)
        self.assertEqual(len(skipped), 1)

    def test_bad_rows_are_ignored_when_a_profile_is_read(self):
        profile = {ms.PROFILE_KEY: [{"index": "x"}, {"pos": [1, 2]},
                                    {"index": 0, "remove": True}, "junk",
                                    {"pos": [1, 2, 3], "types": [1, 2]}]}
        self.assertEqual(ms.rows_of(profile), [{"index": 0, "remove": True}])

    def test_a_profile_without_rows_has_none(self):
        self.assertEqual(ms.rows_of({}), [])
        self.assertEqual(ms.rows_of({ms.PROFILE_KEY: "oops"}), [])


class ProfileFileTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(dir=SCRATCH)
        self.addCleanup(self.tmp.cleanup)
        base = Path(self.tmp.name)
        self.assets = base / "assets_build" / "testmap"
        (self.assets / "campaign").mkdir(parents=True)
        (self.assets / "campaign" / "inventory.json").write_text("{}", encoding="utf-8")
        (self.assets / "campaign" / "scripts.json").write_text("{}", encoding="utf-8")
        self.project = base / "project" / "maps" / "testmap"
        self._project = cp.PROJECT
        cp.PROJECT = base / "project"
        self.addCleanup(setattr, cp, "PROJECT", self._project)

    def _save(self, rows):
        store = cp.ProfileStore(self.assets, project_dir=self.project, use_recommended=False)
        profile = store.load_working()
        profile[ms.PROFILE_KEY] = rows
        saved = store.save_as_version("with starts", profile)
        store.mark_build_version(saved["id"])      # Save pins the version the build reads
        return store

    def test_rows_survive_a_save_and_a_read(self):
        rows = [{"index": 0, "pos": [1.5, 2.5, 3.5], "was": [1.0, 2.0, 3.0]},
                {"pos": [9.0, 9.0, 9.0]}]
        self._save(rows)
        self.assertEqual(ms.profile_rows("testmap", self.assets), rows)

    def test_a_map_without_an_editor_folder_has_no_rows(self):
        self.assertEqual(ms.profile_rows("othermap", self.assets), [])

    def test_the_exporter_rows_carry_the_edits(self):
        self._save([{"index": 2, "remove": True}, {"pos": [9.0, 9.0, 9.0], "team": 1}])
        rows = (list(SOURCE), [], [], [], [])
        starts, *rest = ms.apply_to_rows(rows, "testmap", self.assets, "test")
        self.assertEqual(len(starts), 3)
        self.assertEqual(starts[2][0], (9.0, 9.0, 9.0))
        self.assertEqual(starts[2][2], 1)
        self.assertEqual(rest, [[], [], [], []])


class MpgameFileTests(unittest.TestCase):
    def test_the_packed_file_holds_the_edited_starts(self):
        edits = [{"index": 0, "pos": [10.0, 20.0, 30.0], "facing": 3.0, "was": [1.0, 2.0, 3.0]},
                 {"index": 1, "remove": True},
                 {"pos": [5.0, 5.0, 5.0], "team": 0, "types": [2, 0, 0, 0]}]
        starts, _ = ms.apply_rows(SOURCE, edits)
        data = en.pack(starts, [], [], [], [])
        read = en.unpack(data)[0]
        self.assertEqual(len(read), 3)
        self.assertEqual(tuple(read[0][0]), (10.0, 20.0, 30.0))
        self.assertAlmostEqual(read[0][1], 3.0, places=5)
        self.assertEqual(tuple(read[1][0]), (7.0, 8.0, 9.0))
        self.assertEqual(tuple(read[2][0]), (5.0, 5.0, 5.0))
        self.assertEqual((read[2][2], tuple(read[2][4])), (0, (2, 0, 0, 0)))

    def test_the_source_file_is_written_beside_the_bin(self):
        with tempfile.TemporaryDirectory(dir=SCRATCH) as tmp:
            bin_path = Path(tmp) / "mpgame_midship.bin"
            side = ms.write_source(bin_path, SOURCE)
            self.assertEqual(side.name, "mpgame_midship.starts.json")
            self.assertEqual(ms.read_source(bin_path), SOURCE)
            self.assertIsNone(ms.read_source(Path(tmp) / "none.bin"))


class RowMakerTests(unittest.TestCase):
    def test_a_move_back_to_the_source_leaves_no_row(self):
        rows = MS.with_fields([], SOURCE, "gp:mpstart:1", pos=(40.0, 50.0, 60.0))
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]["was"], [4.0, 5.0, 6.0])
        rows = MS.with_fields(rows, SOURCE, "gp:mpstart:1", pos=(4.0, 5.0, 6.0))
        self.assertEqual(rows, [])

    def test_removing_and_putting_back(self):
        rows = MS.with_removed([], SOURCE, "gp:mpstart:0")
        views = MS.view(SOURCE, rows)
        self.assertTrue(views[0].removed)
        self.assertEqual(MS.count_kept(views), 2)
        self.assertEqual(MS.with_reset(rows, "gp:mpstart:0"), [])

    def test_an_added_start_is_listed_after_the_source_and_can_be_deleted(self):
        rows = MS.with_added([], (1.0, 1.0, 1.0))
        views = MS.view(SOURCE, rows)
        self.assertEqual(views[-1].key, "gp:mpstart:new:0")
        self.assertTrue(views[-1].added)
        self.assertEqual(MS.with_removed(rows, SOURCE, "gp:mpstart:new:0"), [])

    def test_a_row_that_no_longer_fits_the_source_is_not_shown_as_an_edit(self):
        rows = [{"index": 0, "pos": [0.0, 0.0, 0.0], "was": [50.0, 50.0, 50.0]}]
        views = MS.view(SOURCE, rows)
        self.assertEqual(views[0].pos, SOURCE[0][0])
        self.assertFalse(views[0].edited)

    def test_the_map_groups_find_their_start_file(self):
        self.assertEqual(MS.mpgame_path("R", "damnation").as_posix(),
                         "R/assets_build/damnation/mpgame.bin")
        self.assertEqual(MS.mpgame_path("R", "h2/midship").as_posix(),
                         "R/assets_build/hangemhigh/mpgame_midship.bin")


MIDSHIP_DCB = ROOT / "assets_build" / "h2" / "midship" / "midship.dcb"


@unittest.skipUnless(MIDSHIP_DCB.is_file(), "no built Halo 2 maps")
class EditorStateTests(unittest.TestCase):
    def setUp(self):
        from tools.mapeditor.catalog import Catalog
        from tools.mapeditor.state import EditorState
        self.tmp = tempfile.TemporaryDirectory(dir=SCRATCH)
        self.addCleanup(self.tmp.cleanup)
        catalog = Catalog.open(None, "h2/midship")
        self.state = EditorState(catalog, autosave=False, project_dir=Path(self.tmp.name),
                                 recommended=False)
        self.state._mp_source_cache = list(SOURCE)
        self.state._enter_scene(self.state.scene)

    def test_starts_are_listed_as_entities(self):
        keys = [k for k in self.state.all_keys() if k.startswith(MS.KEY_PREFIX)]
        self.assertEqual(keys, ["gp:mpstart:0", "gp:mpstart:1", "gp:mpstart:2"])

    def test_a_move_changes_the_entity_and_undo_puts_it_back(self):
        self.assertTrue(self.state.set_mp_start("gp:mpstart:1", pos=(40.0, 50.0, 60.0)))
        self.assertEqual(self.state.lookup("gp:mpstart:1").position, (40.0, 50.0, 60.0))
        self.assertEqual(self.state.profile[ms.PROFILE_KEY][0]["index"], 1)
        self.assertTrue(self.state.undo())
        self.assertEqual(self.state.lookup("gp:mpstart:1").position, (4.0, 5.0, 6.0))
        self.assertNotIn(ms.PROFILE_KEY, self.state.profile)

    def test_add_and_remove(self):
        key = self.state.add_mp_start((9.0, 9.0, 9.0))
        self.assertEqual(key, "gp:mpstart:new:0")
        self.assertIn(key, self.state.all_keys())
        self.assertTrue(self.state.remove_mp_start("gp:mpstart:0"))
        self.assertTrue(self.state.lookup("gp:mpstart:0").disabled)
        self.assertTrue(self.state.reset_mp_start("gp:mpstart:0"))
        self.assertFalse(self.state.lookup("gp:mpstart:0").disabled)

    def test_an_edit_counts_as_an_unsaved_change(self):
        from tools.mapeditor.state import profile_content
        before = profile_content(self.state.profile)
        self.state.set_mp_start("gp:mpstart:2", facing=1.0)
        self.assertNotEqual(profile_content(self.state.profile), before)


if __name__ == "__main__":
    unittest.main()

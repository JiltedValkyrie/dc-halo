"""#319 B, editor side: tools/mapeditor/camera_edit.py (key views, Scholar's "not the same shot" check), the State camera API (profile rows, undo, Lead's approval), timeline.with_cameras,
and the real d20 x20 sweep. The bake side is tests/test_camera_overrides.py; the editor uses the SAME function (camera_overrides.apply), pinned here."""
import math
import sys
import tempfile
import types
import unittest
from pathlib import Path
from types import SimpleNamespace

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tests"))

from tools.mapeditor import camera_edit as CE  # noqa: E402
from tools.mapeditor import state as S  # noqa: E402
import test_mapeditor_state as TS  # noqa: E402

cp = S.cp
CAMERA, FOCUS = 2, 27


def src(index, tick, eye=(0.0, 0.0, 1.0), yaw=0.0, pitch=0.0, roll=0.0, fov=1.2, duration=0.0, bsp=0, relative=False, cid=1):
    return {"index": index, "tick": tick, "camera_id": cid, "bsp": bsp, "eye": list(eye), "yaw": yaw, "pitch": pitch, "roll": roll, "fov": fov, "duration": duration, "relative": relative}


SOURCE = [src(0, 0), src(1, 0), src(2, 45, (10, 0, 2), yaw=0.5, duration=300.0, cid=2), src(3, 400, (20, 0, 2), duration=60.0, relative=True, cid=3), src(4, 600, (30, 0, 3), yaw=1.0, cid=4)]


def degrees(**kw):
    base = {"tick": 45, "eye": (10.0, 0.0, 2.0), "yaw": 0.0, "pitch": 0.0, "roll": 0.0, "fov": 68.75, "duration": 0.0}
    base.update(kw)
    return base


class Views(unittest.TestCase):
    def test_key_views_show_the_source_with_its_edits(self):
        p = cp.default_profile()
        cp.set_camera_override(p, "x20", 2, 45, {"eye": [11, 0, 2], "fov": 60})
        cp.set_camera_override(p, "x20", 4, 600, {}, deleted=True, needs_lead=True)
        cp.add_camera_insert(p, "x20", 100, 0, dict(eye=[1, 2, 3], yaw=0, pitch=0, roll=0, fov=60, duration=30), needs_lead=True)
        views = CE.key_views(SOURCE, p, "x20")
        self.assertEqual([(v.index, v.tick) for v in views], [(0, 0), (1, 0), (2, 45), (None, 100), (3, 400), (4, 600)])
        edited = views[2]
        self.assertEqual((edited.eye, round(edited.fov, 1), edited.changed), ((11.0, 0.0, 2.0), 60.0, ("eye", "fov")))
        self.assertEqual(edited.source["eye"], (10.0, 0.0, 2.0))                       # the original stays visible
        self.assertTrue(views[5].deleted and views[5].waiting)
        self.assertTrue(views[3].new and views[3].needs_lead and views[3].source is None)
        self.assertTrue(views[4].relative)
        self.assertEqual(CE.key_views(SOURCE, p, "x10")[2].changed, ())               # another scene's rows do not show here

    def test_the_editor_previews_what_waits_for_lead(self):
        p = cp.default_profile()
        cp.set_camera_override(p, "x20", 2, 45, {"yaw": 90}, needs_lead=True)
        rows, report = CE.effective(SOURCE, p, "x20", 700)
        self.assertAlmostEqual(rows[2][4][3], math.pi / 2)                              # she sees and pilots her edit ...
        self.assertEqual(report["refused"], [])                                         # ... the bake (tests/test_camera_overrides) leaves the source key until Lead clears it

    def test_the_editor_uses_the_bakes_function(self):
        p = cp.default_profile()
        cp.set_camera_override(p, "x20", 2, 45, {"yaw": 90})
        rows, report = CE.effective(SOURCE, p, "x20", 700)
        self.assertEqual([r[0] for r in rows], [0, 0, 45, 400, 600])
        self.assertAlmostEqual(rows[2][4][3], math.pi / 2)                              # (v0..v7): yaw is v3, in radians
        self.assertEqual(report["applied"], ["x20 camera #2 (tick 45): changed (yaw)"])
        self.assertEqual([c["index"] for c in report["source_cameras"]], [0, 1, 2, 3, 4])

    def test_source_from_events_is_the_stand_in_without_a_report(self):
        raw = [(0, CAMERA, 1, 0, (0, 0, 1, 0, 0, 0, 1.2, 0)), (400, FOCUS, 9, 0, (0,) * 8), (400, CAMERA, 3, 0, (20, 0, 2, 0, 0, 0, 1.2, 60.0))]
        keys = CE.source_from_events(raw)
        self.assertEqual([(k["index"], k["relative"], k["camera_id"]) for k in keys], [(0, False, 1), (1, True, 3)])


class ShotRule(unittest.TestCase):
    """Scholar's rule: distance, height and move speed may change; who is framed, where the look points and the cut points may not."""

    def test_a_lower_closer_camera_on_the_same_subject_is_the_same_shot(self):
        original = degrees(eye=(10.0, 0.0, 3.0), yaw=0.0, duration=240.0)
        lower = degrees(eye=(8.0, 0.0, 1.0), yaw=0.0, duration=120.0)                    # closer, lower, faster
        check = CE.shot_check(original, lower, [("captain", (20.0, 0.0, 1.0))])
        self.assertTrue(check.same_shot, check.reasons)

    def test_turning_away_moves_the_look_point(self):
        check = CE.shot_check(degrees(), degrees(yaw=20.0), [])
        self.assertFalse(check.same_shot)
        self.assertIn("look direction moves 20 degrees", check.reasons[0])
        self.assertTrue(CE.shot_check(degrees(), degrees(yaw=4.0), []).same_shot)       # inside the 5 degree limit
        self.assertAlmostEqual(CE.look_angle(degrees(), degrees(yaw=20.0)), 20.0, places=4)

    def test_a_subject_leaving_the_frame_is_not_the_same_shot(self):
        subject = ("Keyes", (20.0, 4.0, 2.0))                                            # off to one side of the 0 degree view, inside the picture (21.8 degrees of 30)
        self.assertTrue(CE.in_frame(degrees(), subject[1]))
        check = CE.shot_check(degrees(), degrees(yaw=4.0, eye=(10.0, -6.0, 2.0)), [subject])   # a small turn but the eye slid sideways: Keyes is out
        self.assertFalse(check.same_shot)
        self.assertTrue(any("Keyes leaves the frame" in r for r in check.reasons), check.reasons)

    def test_cut_points_must_stay(self):
        cut = degrees(duration=0.0)
        self.assertFalse(CE.shot_check(cut, degrees(duration=60.0), []).same_shot)                       # a cut becomes a move
        self.assertFalse(CE.shot_check(cut, degrees(tick=50, duration=0.0), []).same_shot)               # a cut is retimed
        self.assertFalse(CE.shot_check(cut, cut, [], deleted=True).same_shot)                            # a cut is deleted
        self.assertTrue(CE.shot_check(degrees(duration=60.0), degrees(duration=60.0), [], deleted=True).same_shot)   # a move may go
        self.assertFalse(CE.shot_check(None, degrees(duration=0.0), [], is_new=True).same_shot)           # a new cut
        self.assertTrue(CE.shot_check(None, degrees(duration=90.0), [("a", (20, 0, 1))], is_new=True).same_shot)   # a new move that frames something

    def test_a_new_key_that_frames_nothing_is_not_the_same_shot(self):
        check = CE.shot_check(None, degrees(duration=90.0), [("a", (-50.0, 0.0, 1.0))], is_new=True)
        self.assertFalse(check.same_shot)
        self.assertIn("none of the shot's subjects", check.reasons[0])

    def test_critical_scenes_always_wait(self):
        check = CE.shot_check(degrees(), degrees(), [], critical=True)
        self.assertFalse(check.same_shot)
        self.assertIn("camera-critical", check.reasons[0])
        self.assertIs(CE.CAMERA_CRITICAL, CE.CO.CAMERA_CRITICAL)                                        # Scholar's CRITICAL table, the bake's list (camera_overrides)
        self.assertTrue(CE.is_critical("d20", "x20") and CE.is_critical("c40", "x10") and CE.is_critical("d40", "x30") and CE.is_critical("a10", "x10") and CE.is_critical("a50", "x20"))
        self.assertFalse(CE.is_critical("d20", "x30") or CE.is_critical("c40", "x20") or CE.is_critical("a50", "x10") or CE.is_critical("b30", "x10") or CE.is_critical(None, "x20"))


class CamTimeline(TS.FakeTimeline):
    """The state test's fake timeline with the camera hooks the State needs."""
    RAW = [(0, CAMERA, 1, 0, (0, 0, 1, 0, 0, 0, 1.2, 0)), (0, CAMERA, 1, 0, (0, 0, 1, 0, 0, 0, 1.2, 0)), (45, CAMERA, 2, 0, (10, 0, 2, 0.5, 0, 0, 1.2, 300.0)),
           (400, FOCUS, 9, 0, (0,) * 8), (400, CAMERA, 3, 0, (20, 0, 2, 0, 0, 0, 1.2, 60.0)), (600, CAMERA, 4, 0, (30, 0, 3, 1.0, 0, 0, 1.2, 0))]

    @property
    def raw_events(self):
        return self.RAW

    def with_cameras(self, cameras):
        other = types.SimpleNamespace(**self.__dict__)
        other.camera_events = [SimpleNamespace(tick=c[0], row=c) for c in cameras]
        other.ticks = self.ticks
        other.entities_at = self.entities_at
        other.bsp_at = self.bsp_at
        other.bsp_events = self.bsp_events
        other.camera_at = lambda tick: None
        return other


class CamCatalog(TS.FakeCatalog):
    def timeline(self, scene):
        if scene not in self._tl:
            self._tl[scene] = CamTimeline(scene, self.inv)
        return self._tl[scene]


class StateApi(TS.StateCase):
    def setUp(self):
        super().setUp()
        self.catalog = CamCatalog(self.assets, self.project)
        ctx = cp.ProfileContext.from_assets(self.assets, object_models=TS.OBJECT_MODELS)
        self.state = S.EditorState(self.catalog, ctx=ctx, clock=lambda: self.clock[0])
        self.state.set_scene("cutscene:x10")
        self.state.camera_subjects = lambda tick: []          # the shot has no framed subject unless a test says so
        self.state.camera_map_id = lambda: "fake"             # the fake x10 is on no map's camera-critical list (a10 x10 is, Scholar's table); the real maps are tested below

    def rows(self):
        return self.state.profile.get("cameras", [])

    def test_edit_stores_a_row_and_the_effective_timeline_follows(self):
        s = self.state
        self.assertEqual(len(s.camera_views()), 5)
        self.assertIs(s.timeline, s._timeline)                                        # no edits: the source timeline itself
        check = s.edit_camera_key(2, {"eye": [9.0, 0.0, 1.0], "duration": 150.0})
        self.assertTrue(check.same_shot, check.reasons)
        self.assertEqual(self.rows()[0]["eye"], [9.0, 0.0, 1.0])
        self.assertEqual(self.rows()[0]["tick0"], 45)
        self.assertNotIn("needs_lead", self.rows()[0])
        cams = s.timeline.camera_events
        self.assertEqual([c.tick for c in cams], [0, 0, 45, 400, 600])
        self.assertEqual(cams[2].row[4][:3], (9.0, 0.0, 1.0))                           # the timeline got the edited key
        self.assertEqual(cams[2].row[4][7], 150.0)
        self.assertFalse(s.saved_for_build)                                           # a camera edit is unsaved work like any other

    def test_a_not_the_same_shot_edit_waits_for_lead_and_approval_is_cleared_by_the_next_edit(self):
        s = self.state
        check = s.edit_camera_key(2, {"yaw": 90.0})
        self.assertFalse(check.same_shot)
        self.assertTrue(self.rows()[0]["needs_lead"])
        self.assertTrue(s.camera_views()[2].waiting)
        self.assertTrue(s.approve_camera_key(index=2, on=True))
        self.assertTrue(self.rows()[0]["lead_ok"])
        self.assertFalse(s.camera_views()[2].waiting)
        s.edit_camera_key(2, {"yaw": 95.0})                                             # a further edit: the approval no longer covers it
        self.assertNotIn("lead_ok", self.rows()[0])
        self.assertTrue(s.camera_views()[2].waiting)
        self.assertFalse(s.approve_camera_key(index=4, on=True))                        # nothing to approve on an untouched key

    def test_324_apply_values_with_the_same_numbers_keeps_leads_approval(self):
        """#324: Set from this view, tick 'Lead has approved', Apply values: the form sends back the numbers the key already has, which is no edit, so the approval stays."""
        s = self.state
        s.edit_camera_key(2, {"yaw": 90.0})
        s.approve_camera_key(index=2, on=True)
        v = s.camera_views()[2]
        form = {"eye": list(v.eye), "yaw": v.yaw, "pitch": v.pitch, "roll": v.roll, "fov": v.fov, "duration": v.duration, "tick": v.tick}
        self.assertIsNone(s.edit_camera_key(2, form))                                   # nothing changed: no new undo step
        self.assertTrue(self.rows()[0]["lead_ok"])
        self.assertFalse(s.camera_views()[2].waiting)

    def test_324_looking_through_a_key_shows_the_keys_own_pose(self):
        """#324: the Pilot camera sampled the timeline at the key's arrive tick: a sweep that the next key cuts short (x20: tick 195 + 180 > the key at 295) never reaches its own pose there,
        so after an edit the pilot still showed (nearly) the old view. The key's own numbers are the pose to look through."""
        s = self.state
        s.edit_camera_key(2, {"eye": [9.0, 0.0, 1.0], "yaw": 90.0})
        pose = s.camera_key_state(2)
        self.assertEqual(tuple(pose.eye), (9.0, 0.0, 1.0))
        self.assertAlmostEqual(math.degrees(pose.yaw), 90.0, places=3)
        self.assertEqual((pose.bsp, pose.tick), (0, 45.0))
        self.assertIsNone(s.camera_key_state(3))                                        # a relative (focus) camera: no own pose
        s.edit_camera_key(2, None, deleted=True, label="Delete camera key")
        self.assertIsNone(s.camera_key_state(2))                                        # a deleted key has none

    def test_325_a_key_has_a_first_and_a_last_frame(self):
        """#325: Start frame = where the shot begins (tick), End frame = where it arrives (tick + move length, the key's own pose)."""
        s = self.state
        s.edit_camera_key(2, {"eye": [9.0, 0.0, 1.0], "yaw": 90.0})
        f = s.camera_key_frames(2)
        self.assertEqual((f.start_tick, f.end_tick, f.cut_short_by), (45, 345, None))                 # source key 2: tick 45, 300 ticks of move; the next key starts at 400
        self.assertEqual(tuple(f.end.eye), (9.0, 0.0, 1.0))
        far = s.camera_key_frames(3)                                                                  # a relative camera: no frames of its own
        self.assertIsNone(far)
        self.assertEqual(s.camera_key_frames(1).end_tick, s.camera_key_frames(1).start_tick)    # a cut: first frame and last frame are the same tick
        s.edit_camera_key(2, {"duration": 700.0})                                                    # a move that the key at 400 cuts short
        self.assertEqual(s.camera_key_frames(2).cut_short_by, 400)
        self.assertEqual(s.camera_key_frames(2).end_tick, min(45 + 700, s.ticks))

    def test_326_the_same_edit_waits_for_lead_on_a_critical_scene_of_the_real_map(self):
        """The camera-critical table reaches the state: a10 x10 (the Autumn reveal) is on Scholar's CRITICAL list, so even a harmless edit there waits for Lead."""
        s = self.state
        s.camera_map_id = lambda: "b30"                        # b30 is on the SAFE list: the harmless edit does not wait
        s.edit_camera_key(2, {"yaw": 29.0})
        self.assertFalse(self.rows()[0].get("needs_lead"))
        s.camera_map_id = lambda: "a10"                        # a10 x10: the same kind of edit waits
        s.edit_camera_key(2, {"yaw": 29.5})
        self.assertTrue(self.rows()[0]["needs_lead"])

    def test_a_subject_leaving_the_frame_comes_from_the_alive_actors(self):
        s = self.state
        s.camera_subjects = lambda tick: [("grunt", (20.0, 0.0, 1.3))]                 # source key 2: eye (10, 0, 2), yaw 28.65 degrees: the grunt is inside its picture
        check = s.edit_camera_key(2, {"eye": [10.0, 40.0, 2.0]})                       # the eye slides 40 wu sideways, the look stays: the grunt is behind it now
        self.assertFalse(check.same_shot)
        self.assertTrue(any("grunt leaves the frame" in r for r in check.reasons), check.reasons)
        self.assertTrue(self.rows()[0]["needs_lead"])

    def test_relative_cameras_are_not_editable_and_deleting_a_move_is_allowed(self):
        s = self.state
        self.assertIsNone(s.edit_camera_key(3, {"yaw": 5.0}))                          # follows a focus object
        self.assertEqual(self.rows(), [])
        check = s.edit_camera_key(2, None, deleted=True, label="Delete camera key")
        self.assertTrue(check.same_shot)                                                # a move may go; a cut may not
        self.assertTrue(s.camera_views()[2].deleted)
        self.assertEqual([c.tick for c in s.timeline.camera_events], [0, 0, 400, 600])
        s.edit_camera_key(2, None, deleted=False)                                       # Restore
        self.assertEqual(self.rows(), [])

    def test_undo_redo_reset_and_scene_reset(self):
        s = self.state
        s.edit_camera_key(2, {"fov": 60.0})
        s.edit_camera_key(4, {"eye": [31.0, 0.0, 3.0]})
        self.assertEqual(len(self.rows()), 2)
        s.undo()
        self.assertEqual(len(self.rows()), 1)
        s.redo()
        self.assertEqual(len(self.rows()), 2)
        self.assertTrue(s.reset_camera_key(2))
        self.assertEqual([r["index"] for r in self.rows()], [4])
        self.assertFalse(s.reset_camera_key(2))                                          # nothing left to reset
        self.assertTrue(s.reset_scene_cameras())
        self.assertNotIn("cameras", s.profile)
        s.undo()
        self.assertEqual([r["index"] for r in self.rows()], [4])

    def test_inserts_judge_a_new_cut_and_can_be_edited_and_removed(self):
        s = self.state
        fields = dict(eye=[5.0, 6.0, 7.0], yaw=10.0, pitch=0.0, roll=0.0, fov=60.0, duration=0.0)
        check = s.insert_camera_key(100, 0, fields)
        self.assertFalse(check.same_shot)                                                # a new cut: the cut points change
        row = s.profile["camera_inserts"][0]
        self.assertTrue(row["needs_lead"] and row["id"])
        self.assertEqual(s.camera_views()[3].new, True)
        check = s.edit_inserted_camera(row["id"], {"duration": 90.0})                    # turned into a move: framed nothing here (no subjects set), so judged only by the cut rule
        self.assertTrue(check is not None)
        self.assertTrue(s.remove_inserted_camera(row["id"]))
        self.assertNotIn("camera_inserts", s.profile)

    def test_the_profile_content_counts_camera_rows(self):
        a = S.profile_content(self.state.profile)
        self.state.edit_camera_key(2, {"fov": 60.0})
        self.assertNotEqual(S.profile_content(self.state.profile), a)
        self.assertEqual(len(a), 6)


class RealTimeline(unittest.TestCase):
    """CutsceneTimeline.with_cameras on a real timeline when d20 is built (skips otherwise)."""

    ASSETS = ROOT / "assets_build" / "d20"
    HAVE = (ASSETS / "campaign" / "cinematics.bin").is_file() and (ASSETS / "models.pak").is_file()

    @unittest.skipUnless(HAVE, "assets_build/d20 not built here")
    def test_a_replaced_camera_list_rebuilds_the_keys_and_the_bsp_switches(self):
        from tools.mapeditor import catalog as K
        cat = K.Catalog.open(ROOT, "d20")
        tl = cat.timeline("x20")
        rows = list(tl.raw_events)
        cams = [r for r in rows if r[1] == CAMERA]
        self.assertEqual(len(tl.camera_events), len(cams))
        same = tl.with_cameras(cams)                                                      # unchanged cameras: the same keys
        self.assertEqual([(c.tick, c.eye, c.duration) for c in same.camera_events], [(c.tick, c.eye, c.duration) for c in tl.camera_events])
        a, b = same.camera_at(300), tl.camera_at(300)
        np.testing.assert_allclose([*a.eye, a.yaw, a.pitch, a.fov], [*b.eye, b.yaw, b.pitch, b.fov])
        moved = [(t, o, ar, ax, (v[0] + 5.0, *v[1:])) if i == 3 else (t, o, ar, ax, v) for i, (t, o, ar, ax, v) in enumerate(cams)]   # the third key's eye 5 wu further along x
        edited = tl.with_cameras(moved)
        self.assertAlmostEqual(edited.camera_events[3].eye[0], tl.camera_events[3].eye[0] + 5.0)
        self.assertEqual(len(edited.camera_events), len(tl.camera_events))
        self.assertEqual(edited.ticks, tl.ticks)                                           # the actors and everything else are shared
        self.assertEqual(len(edited.entities_at(100)), len(tl.entities_at(100)))


@unittest.skipUnless(RealTimeline.HAVE, "assets_build/d20 not built here")
class RealEdit(unittest.TestCase):
    """The whole path on the real d20 x10 sweep (tick 530, the dear key of the table): a lower, closer camera on the same look is the same shot, falls in cost, and the timeline follows;
    in d20 x20 (camera-critical) the same edit waits for Lead."""

    @staticmethod
    def real_profile_hash(profiles):
        """sha256 of every file under her real profile folder (assets_editable): the tests must leave it exactly as it was."""
        import hashlib
        digest = hashlib.sha256()
        for path in sorted(Path(profiles).rglob("*")) if Path(profiles).is_dir() else []:
            if path.is_file():
                digest.update(path.relative_to(profiles).as_posix().encode() + b"\0" + path.read_bytes())
        return digest.hexdigest()

    @classmethod
    def setUpClass(cls):
        from tools.mapeditor import catalog as K
        cls.cat = K.Catalog.open(ROOT, "d20")
        cls.ctx = cp.ProfileContext.from_assets(ROOT / "assets_build" / "d20")
        cls.real_before = cls.real_profile_hash(cls.cat.paths.profiles)
        cls.tmp = tempfile.TemporaryDirectory()          # every state here saves into this folder, never into assets_editable (her working.json)

    @classmethod
    def tearDownClass(cls):
        after = cls.real_profile_hash(cls.cat.paths.profiles)
        cls.tmp.cleanup()
        if after != cls.real_before:     # not a bare assert: python -O strips it
            raise AssertionError("a RealEdit test changed her real profile folder (assets_editable)")

    def state(self, scene):
        folder = Path(tempfile.mkdtemp(dir=self.tmp.name))       # its own folder: no state sees another one's saved profile
        st = S.EditorState(self.cat, ctx=self.ctx, autosave=False, project_dir=folder)
        self.assertNotEqual(Path(st.project_dir).resolve(), Path(self.cat.paths.profiles).resolve())
        st.set_scene("cutscene:" + scene)
        return st

    def test_zz_her_real_profile_folder_is_untouched(self):
        self.assertEqual(self.real_profile_hash(self.cat.paths.profiles), self.real_before)

    def cost(self, st, v):
        from tools.mapeditor import viewstats as VS
        from tools.mapeditor.camera import EditorCamera
        from tools.mapeditor.timeline import CameraState

        def model_of(e, lod):
            try:
                return self.cat.model(int(e.model_tag), int(e.variant or 0), lod, e.source == "cutscene")
            except (KeyError, ValueError):
                return None
        cam = EditorCamera(aspect=4.0 / 3.0)
        cam.apply_camera_state(CameraState(tuple(v.eye), math.radians(v.yaw), math.radians(v.pitch), math.radians(v.roll), math.radians(v.fov), v.bsp, float(v.tick)), "port")
        return VS.stats_at(st.timeline, self.cat, cam, v.bsp, v.arrive, model_of)

    def lowered(self, v):
        f = np.array([math.cos(math.radians(v.pitch)) * math.cos(math.radians(v.yaw)), math.cos(math.radians(v.pitch)) * math.sin(math.radians(v.yaw)), math.sin(math.radians(v.pitch))])
        return [v.eye[0] + f[0] * 3.0, v.eye[1] + f[1] * 3.0, v.eye[2] - 1.5]

    def test_x10_a_lower_closer_sweep_is_the_same_shot_and_cheaper(self):
        st = self.state("x10")
        v = next(x for x in st.camera_views() if x.tick == 530)
        before = self.cost(st, v)
        waits = st.edit_camera_key(v.index, {"eye": self.lowered(v)})
        self.assertFalse(waits.same_shot)                                                   # d20 x10 (the insertion) is on Scholar's CRITICAL table (#326): even this edit waits for Lead
        self.assertIn("camera-critical", waits.reasons[0])
        st.undo()
        st.camera_map_id = lambda: "b40"                                                  # the shot rule and the cost below are measured as if the scene were not on the list
        check = st.edit_camera_key(v.index, {"eye": self.lowered(v)})
        self.assertTrue(check.same_shot, check.reasons)
        after_view = next(x for x in st.camera_views() if x.index == v.index)
        self.assertEqual(after_view.changed, ("eye",))
        self.assertFalse(after_view.waiting)
        self.assertLess(self.cost(st, after_view).tris, before.tris)                      # the count falls (18,807 -> 17,949 measured)
        eye = next(c.eye for c in st.timeline.camera_events if c.tick == 530)
        np.testing.assert_allclose(eye, self.lowered(v), atol=0.01)                        # and the shot camera the viewport pilots follows
        st.undo()
        self.assertEqual(st.profile.get("cameras"), None)
        np.testing.assert_allclose(next(c.eye for c in st.timeline.camera_events if c.tick == 530), v.eye, atol=0.01)

    def test_324_x20_the_edited_key_is_looked_through_at_its_own_pose(self):
        st = self.state("x20")
        v = next(x for x in st.camera_views() if x.tick == 195)                            # a 180 tick sweep, cut short by the key at 295
        new_eye = [v.eye[0] + 3.0, v.eye[1], v.eye[2] + 1.0]
        st.edit_camera_key(v.index, {"eye": new_eye, "yaw": v.yaw + 20.0})
        st.approve_camera_key(v.index, None, True)
        v2 = next(x for x in st.camera_views() if x.index == v.index)
        form = {"eye": list(v2.eye), "yaw": v2.yaw, "pitch": v2.pitch, "roll": v2.roll, "fov": v2.fov, "duration": v2.duration, "tick": v2.tick}
        self.assertIsNone(st.edit_camera_key(v.index, form))                               # Apply values: the same numbers
        self.assertTrue(next(x for x in st.camera_views() if x.index == v.index).lead_ok)
        pose = st.camera_key_state(v.index)
        np.testing.assert_allclose(pose.eye, new_eye, atol=0.01)
        for k in st.camera_views():                                                         # every key of the scene (cut and move keys): its own numbers
            if not k.relative and not k.deleted:
                own = st.camera_key_state(k.index)
                np.testing.assert_allclose([*own.eye, math.degrees(own.yaw), math.degrees(own.pitch), own.fov], [*k.eye, k.yaw, k.pitch, math.radians(k.fov)], atol=1e-6)
        sampled = st.timeline.camera_at(v.arrive)
        self.assertGreater(float(np.linalg.norm(np.asarray(sampled.eye) - np.asarray(new_eye))), 1.0)   # the timeline sample at the arrive tick is NOT the key (the cause)

    def test_325_x20_start_and_end_frames_differ_for_a_sweep_and_match_for_a_cut(self):
        st = self.state("x20")
        sweep = next(x for x in st.camera_views() if x.tick == 195)
        f = st.camera_key_frames(sweep.index)
        self.assertEqual((f.start_tick, f.cut_short_by), (195, 295))                                    # the sweep is cut by the key at 295
        self.assertGreater(float(np.linalg.norm(np.asarray(f.start.eye) - np.asarray(f.end.eye))), 0.5)   # it starts from the previous camera's pose, not the key's
        np.testing.assert_allclose(f.end.eye, sweep.eye, atol=1e-6)
        cut = next(x for x in st.camera_views() if x.tick == 475 and x.duration == 0)
        g = st.camera_key_frames(cut.index)
        self.assertEqual(g.start_tick, g.end_tick)
        np.testing.assert_allclose(g.start.eye, g.end.eye, atol=1e-6)                                   # a cut: the first frame IS the key

    def test_x20_is_camera_critical_so_the_same_edit_waits_for_lead(self):
        st = self.state("x20")
        v = next(x for x in st.camera_views() if x.tick == 195)
        check = st.edit_camera_key(v.index, {"eye": self.lowered(v)})
        self.assertFalse(check.same_shot)
        self.assertIn("camera-critical scene: keep as framed", check.reasons)
        self.assertTrue(st.profile["cameras"][0]["needs_lead"])


class Wiring(unittest.TestCase):
    def test_325_buttons_columns_and_actions(self):
        app = (ROOT / "tools" / "mapeditor" / "app.py").read_text(encoding="utf-8")
        for text in ('("start", "Start frame"', '("end", "End frame"', '"Start tris / verts", "End tris / verts"', "def _look_at_camera_frame(self, which):", '"start": '):
            self.assertIn(text, app)

    def test_325_the_cell_text_is_tris_over_verts(self):
        from tools.mapeditor import viewstats as VS
        self.assertEqual(VS.ViewStats(world_tris=1200, model_tris=34, world_verts=700, model_verts=21).cell(), "1,234 / 721")
        self.assertEqual(VS.cell(None), "-")

    def test_324_the_window_looks_through_the_key_not_the_timeline_sample(self):
        app = (ROOT / "tools" / "mapeditor" / "app.py").read_text(encoding="utf-8")
        self.assertIn("camera_key_state(", app)
        self.assertIn("self._pilot_key", app)

    def test_the_dock_the_window_and_the_state_use_it(self):
        app = (ROOT / "tools/mapeditor/app.py").read_text(encoding="utf-8", errors="replace")
        for text in ("cameraAction = Signal(str, dict)", "def _camera_action(self, name, payload):", "self.issues.cameraAction.connect(self.slot_arg(self._camera_action))",
                     "s.edit_camera_key(view.index, fields)", "def _camera_from_view(self):", "F.rotation_to_angles(", "NOT the same shot"):
            self.assertIn(text, app)
        st = (ROOT / "tools/mapeditor/state.py").read_text(encoding="utf-8", errors="replace")
        self.assertIn("return self._effective_timeline()", st)
        self.assertIn('CONTENT_PARTS = ("actors", "placements", "spawns", "cameras", "camera_inserts")', st)


if __name__ == "__main__":
    unittest.main()

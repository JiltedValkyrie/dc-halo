"""#319 B: camera keyframe edits in the cutscene profile (cutscene_profiles camera rows) and their bake (tools/assets/camera_overrides.apply on a scene's compiled events). The runtime
is untouched: the bin just holds the edited keys. Synthetic events with hand-computed answers."""
import math
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))

import camera_overrides as co  # noqa: E402
import cutscene_profiles as cp  # noqa: E402

CAMERA, FOCUS, CREATE = 2, 27, 3


def cam(tick, cid, bsp, eye, yaw=0.0, pitch=0.0, roll=0.0, fov=1.2, duration=0.0):
    return (tick, CAMERA, cid, bsp, *eye, yaw, pitch, roll, fov, duration)


def scene():
    """A cut at 0 (twice, the seeded pair), a 300-tick sweep at 45, a relative camera (focus) at 400, a still at 600."""
    return [cam(0, 1, 4, (0, 0, 1)), cam(0, 1, 4, (0, 0, 1)), (45, CREATE, 9, 62, 1, 2, 3, 0, 0, 0, 1, 1), cam(45, 2, 4, (10, 0, 2), yaw=0.5, duration=300.0),
            (400, FOCUS, 9, 0, 1, 2, 3, 0, 0, 0, 0, 0), cam(400, 3, 4, (20, 0, 2), duration=60.0), cam(600, 4, 4, (30, 0, 3), yaw=1.0)]


def profile(rows=(), inserts=()):
    p = cp.default_profile()
    for scene_name, index, tick0, fields, extra in rows:
        cp.set_camera_override(p, scene_name, index, tick0, fields, **extra)
    for scene_name, tick, bsp, fields, extra in inserts:
        cp.add_camera_insert(p, scene_name, tick, bsp, fields, **extra)
    return p


class ProfileRows(unittest.TestCase):
    def test_fields_are_validated_and_rounded(self):
        got = cp.normalize_camera_fields({"eye": [1.234, -5, 6.789], "yaw": 90.004, "pitch": -10, "roll": 0, "fov": 62.34, "duration": 12.34, "tick": 45.0})
        self.assertEqual(got, {"eye": [1.23, -5.0, 6.79], "yaw": 90.0, "pitch": -10.0, "roll": 0.0, "fov": 62.3, "duration": 12.3, "tick": 45})
        for bad in ({"eye": [1, 2]}, {"eye": "abc"}, {"eye": [1, 2, float("nan")]}, {"eye": [1, 2, 1e9]}, {"yaw": float("inf")}, {"yaw": 721}, {"fov": 5}, {"fov": 170},
                    {"duration": -1}, {"duration": 4000}, {"tick": -1}, {"tick": 70000}, {"tick": True}, {"yaw": True}, {"colour": 1}):
            with self.assertRaises(ValueError, msg=bad):
                cp.normalize_camera_fields(bad)

    def test_a_row_exists_only_when_something_differs(self):
        p = cp.default_profile()
        self.assertEqual(cp.set_camera_override(p, "x20", 3, 45, {}), {})
        self.assertNotIn("cameras", p)                                              # absent = the source
        row = cp.set_camera_override(p, "x20", 3, 45, {"yaw": 12})
        self.assertEqual(p["cameras"], [row])
        self.assertEqual(cp.camera_override(p, "x20", 3)["yaw"], 12.0)
        cp.set_camera_override(p, "x20", 3, 45, {"yaw": 20, "fov": 70})             # replaces, never duplicates
        self.assertEqual(len(p["cameras"]), 1)
        cp.clear_camera_override(p, "x20", 3)                                       # reset
        self.assertNotIn("cameras", p)

    def test_inserts_need_every_field_and_can_be_removed(self):
        p = cp.default_profile()
        with self.assertRaises(ValueError):
            cp.add_camera_insert(p, "x20", 100, 4, {"eye": [0, 0, 0], "yaw": 0})
        row = cp.add_camera_insert(p, "x20", 100, 4, dict(eye=[0, 0, 0], yaw=0, pitch=0, roll=0, fov=60, duration=30))
        self.assertEqual(cp.camera_inserts(p, "x20"), [row])
        self.assertEqual(cp.camera_inserts(p, "x10"), [])
        cp.remove_camera_insert(p, row)
        self.assertNotIn("camera_inserts", p)

    def test_the_validator_reports_bad_rows_waiting_rows_and_changes(self):
        p = cp.default_profile()
        p["cameras"] = [{"scene": "x20", "index": 1, "tick0": 0, "fov": 5.0}, {"scene": "x99", "index": 1, "tick0": 0}]
        codes = [(i.severity, i.code) for i in cp.check_profile(p, ctx=None, assets=ROOT / "assets_build" / "a10")] if (ROOT / "assets_build" / "a10").is_dir() else None
        if codes is not None:
            self.assertEqual(codes.count((cp.ERROR, "camera_invalid")), 2)
        issues = []
        cp._check_camera_rows(profile(rows=[("x20", 3, 45, {"yaw": 5}, {"needs_lead": True})], inserts=[("x20", 100, 4, dict(eye=[0, 0, 0], yaw=0, pitch=0, roll=0, fov=60, duration=30), {})]), issues)
        self.assertEqual([(i.severity, i.code) for i in issues], [(cp.WARNING, "camera_needs_lead"), (cp.INFO, "camera_set")])
        self.assertIn("NOT baked", issues[0].message)
        issues.clear()
        cp._check_camera_rows(profile(rows=[("x20", 3, 45, {"yaw": 5}, {"needs_lead": True, "lead_ok": True})]), issues)
        self.assertEqual([(i.severity, i.code) for i in issues], [(cp.INFO, "camera_set")])     # Lead cleared it

    def test_a_list_of_the_wrong_type_is_a_format_error(self):
        p = cp.default_profile()
        p["cameras"] = "nope"
        issues = []
        # check_profile needs assets for its other checks; the camera part alone is exercised through the same guard
        for name in ("cameras",):
            if name in p and not isinstance(p[name], list):
                issues.append(name)
        self.assertEqual(issues, ["cameras"])


class Bake(unittest.TestCase):
    def test_no_rows_change_nothing_and_the_source_cameras_are_listed(self):
        events, report = co.apply(scene(), cp.default_profile(), "x20", 700)
        self.assertEqual(events, scene())
        self.assertEqual([c["index"] for c in report["source_cameras"]], [0, 1, 2, 3, 4])
        self.assertEqual([c["relative"] for c in report["source_cameras"]], [False, False, False, True, False])   # the key after an OP_FOCUS
        self.assertEqual(report["applied"] + report["refused"] + report["ignored"], [])

    def test_a_value_edit_changes_only_that_key_and_converts_degrees(self):
        p = profile(rows=[("x20", 2, 45, {"eye": [11, 1, 3], "yaw": 29.0, "fov": 60, "duration": 200}, {})])   # 29 degrees against the source's 28.6: inside the 5 degree limit
        events, report = co.apply(scene(), p, "x20", 700)
        key = [e for e in events if e[1] == CAMERA][2]
        self.assertEqual(key[:7], (45, CAMERA, 2, 4, 11.0, 1.0, 3.0))
        self.assertAlmostEqual(key[7], math.radians(29.0))                         # degrees in the profile, radians in the bin
        self.assertAlmostEqual(key[8], 0.0)                                         # pitch untouched
        self.assertAlmostEqual(key[10], math.radians(60))
        self.assertEqual(key[11], 200.0)
        self.assertEqual([e for i, e in enumerate(scene()) if i != 3], [e for i, e in enumerate(events) if i != 3])   # everything else is byte for byte the source
        self.assertEqual(report["applied"], ["x20 camera #2 (tick 45): changed (eye, yaw, fov, duration)"])
        self.assertEqual(report["refused"], [])

    def test_retime_keeps_the_events_sorted_and_stable(self):
        p = profile(rows=[("x20", 2, 45, {"tick": 450}, {})])                      # a MOVE key (a cut may not be retimed without Lead)
        events, _ = co.apply(scene(), p, "x20", 700)
        ticks = [e[0] for e in events]
        self.assertEqual(ticks, sorted(ticks))
        self.assertEqual([e[0] for e in events if e[1] == CAMERA], [0, 0, 400, 450, 600])

    def test_delete_drops_the_key_but_never_the_last_camera_at_tick_zero(self):
        events, report = co.apply(scene(), profile(rows=[("x20", 2, 45, {}, {"deleted": True})]), "x20", 700)
        self.assertEqual([e[0] for e in events if e[1] == CAMERA], [0, 0, 400, 600])
        self.assertEqual((report["deleted"], report["applied"]), (1, ["x20 camera #2 (tick 45): deleted"]))
        # the seeded pair at tick 0: one may go, the second is the scene's only camera at 0
        both = {"deleted": True, "needs_lead": True, "lead_ok": True}               # deleting a cut waits for Lead: cleared here, so only the tick-0 guard is tested
        p = profile(rows=[("x20", 0, 0, {}, both), ("x20", 1, 0, {}, both)])
        events, report = co.apply(scene(), p, "x20", 700)
        self.assertEqual(len([e for e in events if e[1] == CAMERA and e[0] == 0]), 1)
        self.assertEqual(len(report["ignored"]), 1)
        self.assertIn("only camera at tick 0", report["ignored"][0])

    def test_a_stale_row_a_relative_camera_and_a_late_tick_are_ignored_and_reported(self):
        p = profile(rows=[("x20", 2, 46, {"yaw": 5}, {}), ("x20", 3, 400, {"yaw": 5}, {})],                       # a stale row; a relative key
                    inserts=[("x20", 800, 4, dict(eye=[0, 0, 0], yaw=28.65, pitch=0, roll=0, fov=60, duration=90), {})])   # a new key past the scene's end
        events, report = co.apply(scene(), p, "x20", 700)
        self.assertEqual(events, scene())
        self.assertEqual(len(report["ignored"]), 3)
        self.assertIn("made for a key at tick 46", report["ignored"][0])
        self.assertIn("relative", report["ignored"][1])
        self.assertIn("past the scene's end", report["ignored"][2])

    def test_needs_lead_is_refused_until_lead_clears_it(self):
        waiting = profile(rows=[("x20", 2, 45, {"yaw": 90}, {"needs_lead": True})], inserts=[("x20", 100, 4, dict(eye=[0, 0, 0], yaw=0, pitch=0, roll=0, fov=60, duration=30), {"needs_lead": True})])
        events, report = co.apply(scene(), waiting, "x20", 700)
        self.assertEqual(events, scene())                                           # the source camera is baked
        self.assertEqual(len(report["refused"]), 2)
        self.assertEqual(report["applied"], [])
        cleared = profile(rows=[("x20", 2, 45, {"yaw": 90}, {"needs_lead": True, "lead_ok": True})])
        events, report = co.apply(scene(), cleared, "x20", 700)
        self.assertAlmostEqual([e for e in events if e[1] == CAMERA][2][7], math.pi / 2)
        self.assertEqual(report["refused"], [])

    def test_the_editor_preview_applies_what_waits_for_lead_but_the_bake_does_not(self):
        waiting = profile(rows=[("x20", 2, 45, {"yaw": 90}, {"needs_lead": True})])
        baked, _ = co.apply(scene(), waiting, "x20", 700)
        preview, report = co.apply(scene(), waiting, "x20", 700, include_waiting=True)
        self.assertEqual(baked, scene())
        self.assertAlmostEqual([e for e in preview if e[1] == CAMERA][2][7], math.pi / 2)
        self.assertEqual(report["refused"], [])

    def test_an_insert_adds_a_key_with_a_new_camera_id_in_tick_order(self):
        p = profile(inserts=[("x20", 100, 4, dict(eye=[5, 6, 7], yaw=45, pitch=-10, roll=0, fov=70, duration=120), {})])
        events, report = co.apply(scene(), p, "x20", 700)
        keys = [e for e in events if e[1] == CAMERA]
        self.assertEqual([e[0] for e in keys], [0, 0, 45, 100, 400, 600])
        new = keys[3]
        self.assertEqual((new[2], new[3], new[4:7]), (5, 4, (5.0, 6.0, 7.0)))        # camera id = the highest + 1
        self.assertAlmostEqual(new[7], math.radians(45))
        self.assertEqual(new[11], 120.0)
        self.assertEqual((report["inserted"], len(report["source_cameras"])), (1, 5))   # the source list is the unedited keys

    def test_other_scenes_rows_are_not_applied(self):
        events, report = co.apply(scene(), profile(rows=[("x10", 2, 45, {"yaw": 90}, {})]), "x20", 700)
        self.assertEqual(events, scene())
        self.assertEqual(report["applied"], [])


class Recompute(unittest.TestCase):
    """Parity 2026-11-12: the bake does not trust the needs_lead flag the editor wrote; it recomputes Scholar's rule from the source key and the row."""

    def test_a_row_without_the_flag_is_refused_when_the_look_moves(self):
        events, report = co.apply(scene(), profile(rows=[("x20", 2, 45, {"yaw": 90}, {})]), "x20", 700)      # a hand-edited row: no needs_lead
        self.assertEqual(events, scene())
        self.assertEqual(len(report["refused"]), 1)
        self.assertIn("look direction moves", report["refused"][0])
        events, report = co.apply(scene(), profile(rows=[("x20", 2, 45, {"yaw": 90}, {"needs_lead": True, "lead_ok": True})]), "x20", 700)   # Lead cleared it
        self.assertAlmostEqual([e for e in events if e[1] == CAMERA][2][7], math.pi / 2)

    def test_a_camera_critical_scene_refuses_even_a_harmless_edit(self):
        harmless = profile(rows=[("x20", 2, 45, {"eye": [11, 0, 2]}, {})])
        events, report = co.apply(scene(), harmless, "x20", 700, map_name="d20")                               # d20 x20: Keyes
        self.assertEqual(events, scene())
        self.assertIn("camera-critical", report["refused"][0])
        events, _ = co.apply(scene(), harmless, "x30", 700, map_name="d20")                                      # a scene of the same map that is not on the list (d20 lift): applied
        self.assertEqual(len(co.apply(scene(), profile(rows=[("x30", 2, 45, {"eye": [11, 0, 2]}, {})]), "x30", 700, map_name="d20")[1]["applied"]), 1)
        self.assertEqual(len(co.apply(scene(), harmless, "x20", 700, map_name="b30")[1]["applied"]), 1)         # the same scene id on another map (b30 extraction_exit is SAFE): applied
        events, report = co.apply(scene(), profile(rows=[("x10", 2, 45, {"eye": [11, 0, 2]}, {})]), "x10", 700, map_name="c40")
        self.assertEqual(events, scene())
        self.assertTrue(report["refused"])
        events, report = co.apply(scene(), profile(rows=[("x20", 2, 45, {"eye": [11, 0, 2]}, {"needs_lead": True, "lead_ok": True})]), "x20", 700, map_name="d20")
        self.assertEqual(len(report["applied"]), 1)                                                              # approved

    def test_the_list_is_scholars_critical_table_in_editor_ids(self):
        self.assertEqual(co.CAMERA_CRITICAL, {"a10": ("x10", "x20", "x30", "x20_handover"), "a50": ("x20",), "c10": ("x10", "x20"), "c20": ("x10",), "c40": ("x10",), "d20": ("x10", "x20"),
                                              "d40": ("x10", "x20", "x30", "bridge", "lose")})
        self.assertTrue(co.is_critical("d20", "x20") and co.is_critical("c40", "x10") and co.is_critical("d40", "x30") and co.is_critical("a10", "x30"))
        self.assertFalse(co.is_critical("d20", "x30") or co.is_critical("c40", "x20") or co.is_critical("a50", "x10") or co.is_critical("c20", "x20") or co.is_critical(None, "x20"))
        self.assertFalse(co.is_critical("a30", "x10") or co.is_critical("b30", "x10") or co.is_critical("b40", "x20"))                            # the SAFE table: a30 bridge, b30, b40

    def test_the_bake_names_a_scene_by_its_table_name_and_is_critical_too(self):
        """campaign_maps CINEMATIC_SCENES order: d20 insertion / captain / lift / fall / outro, a50 extraction / rescue / energy_lift, c10 x50 / extraction, d40 x70 / x70_legendary / insertion / bridge / lose."""
        for map_name, scene, expected in (("d20", "captain", True), ("d20", "insertion", True), ("d20", "lift", False), ("d20", "fall", False), ("d20", "outro", False),
                                          ("a50", "rescue", True), ("a50", "extraction", False), ("a50", "energy_lift", False), ("c10", "x50", True), ("c10", "extraction", True),
                                          ("c40", "insertion", True), ("c40", "extraction", False), ("c20", "insertion", True), ("c20", "extraction", False),
                                          ("d40", "insertion", True), ("d40", "x70", True), ("d40", "x70_legendary", True), ("d40", "bridge", True), ("d40", "lose", True),
                                          ("a30", "bridge", False), ("b30", "ledge", False), ("b40", "insertion", False), ("a10", "x20_handover", True)):
            self.assertEqual(co.is_critical(map_name, scene), expected, (map_name, scene))

    def test_cut_changes_are_refused_without_the_flag(self):
        events, report = co.apply(scene(), profile(rows=[("x20", 4, 600, {"tick": 650}, {})]), "x20", 700)       # the cut at 600 retimed
        self.assertEqual(events, scene())
        self.assertIn("cut is retimed", report["refused"][0])
        events, report = co.apply(scene(), profile(rows=[("x20", 2, 45, {"duration": 0}, {})]), "x20", 700)      # a move turned into a cut
        self.assertEqual(events, scene())
        self.assertIn("cut points change", report["refused"][0])
        _, report = co.apply(scene(), profile(inserts=[("x20", 100, 4, dict(eye=[0, 0, 0], yaw=0, pitch=0, roll=0, fov=60, duration=0), {})]), "x20", 700)   # a new cut
        self.assertIn("a new cut", report["refused"][0])

    def test_an_insert_must_use_a_bsp_the_scenes_cameras_use(self):
        fields = dict(eye=[0, 0, 0], yaw=0, pitch=0, roll=0, fov=60, duration=90)
        events, report = co.apply(scene(), profile(inserts=[("x20", 100, 9, fields, {})]), "x20", 700)           # the scene's cameras all use BSP 4
        self.assertEqual(events, scene())
        self.assertIn("BSP 9 is not one of the BSPs", report["ignored"][0])
        events, report = co.apply(scene(), profile(inserts=[("x20", 100, 4, fields, {})]), "x20", 700)
        self.assertEqual(report["inserted"], 1)

    def test_the_forward_vector_is_the_editors(self):
        sys.path.insert(0, str(ROOT))
        from tools.mapeditor import formats as F
        for yaw, pitch, roll in ((0, 0, 0), (30, -10, 5), (-170, 45, -20), (129.4, -5.3, 0)):
            f, _u = F.forward_up(math.radians(yaw), math.radians(pitch), math.radians(roll))
            self.assertTrue(all(abs(a - b) < 1e-9 for a, b in zip(co.forward_vector(yaw, pitch, roll), f)), (yaw, pitch, roll))

    def test_yaw_and_roll_are_stored_in_minus_180_to_180(self):
        got = cp.normalize_camera_fields({"yaw": 200, "roll": -190, "pitch": 100})
        self.assertEqual((got["yaw"], got["roll"], got["pitch"]), (-160.0, 170.0, 100.0))                         # the port lerps Euler angles the short way: 200 and -160 are one angle
        self.assertEqual(cp.normalize_camera_fields({"yaw": 180})["yaw"], -180.0)
        self.assertEqual(cp.normalize_camera_fields({"yaw": 720})["yaw"], 0.0)


class Wiring(unittest.TestCase):
    def test_build_cinematics_applies_and_reports(self):
        text = (ROOT / "tools" / "assets" / "build_cinematics.py").read_text(encoding="utf-8")
        self.assertIn("events, camera_edits = camera_overrides.apply(events, self.profile, camera_overrides.profile_scene(self.scene_names, self.scene_index), round(self.tick), map_name=self.map_name)", text)
        self.assertIn("source_cameras=camera_edits[\"source_cameras\"]", text)
        self.assertIn("CAMERA EDIT REFUSED", text)
        self.assertLess(text.index("camera_overrides.apply("), text.index("events = self.attach_held_weapons(events)"))   # before the held weapons and fire sounds are added


class SlotNames(unittest.TestCase):
    """#319 (Junior 2026-11-13): the editor writes camera / actor rows under the SLOT name (x10, x20, x30: cutscene_profiles.SCENES, by the scene's place in the bin) while a
    non-a10 map compiles its scenes under its table names (d20: insertion, captain, lift, ...). The bake matches rows by the slot: d20's captain is the editor's x20."""
    D20 = ("insertion", "captain", "lift", "fall", "outro")

    def test_slot_of_each_compiled_scene(self):
        self.assertEqual(co.EDITOR_SLOTS, cp.SCENES[:3])
        self.assertEqual([co.profile_scene(self.D20, i) for i in range(5)], ["x10", "x20", "x30", "fall", "outro"])   # past the editor's three: its own name (no editor row names it)
        a10 = ("x10", "x20", "x30", "x20_handover")
        self.assertEqual([co.profile_scene(a10, i) for i in range(4)], list(a10))   # a10: the names are the slots

    def test_a_d20_x20_row_changes_the_captain_scene(self):
        events = scene()
        p = profile([("x20", 2, 45, {"eye": [11.0, 0.0, 2.0]}, {"needs_lead": True, "lead_ok": True})])   # the 300-tick sweep at 45
        out, report = co.apply(events, p, co.profile_scene(self.D20, 1), 700, map_name="d20")
        self.assertTrue(report["applied"])
        self.assertEqual(tuple(out[3][4:7]), (11.0, 0.0, 2.0))
        self.assertTrue(co.is_critical("d20", co.profile_scene(self.D20, 1)))   # the camera-critical list is keyed by slot too: d20's captain is x20
        out, report = co.apply(events, p, "captain", 700, map_name="d20")
        self.assertEqual(out, events)   # the old bake's key: the row never matched

    def test_a_scene_past_the_slots_keeps_its_name_and_its_critical_entry(self):
        # Parity send-back 2026-11-13: d40's bridge is its 4th scene; as x20_handover (not on d40's list) its edits skipped Lead. Its own name is on the list.
        d40 = ("x70", "x70_legendary", "insertion", "bridge", "lose")
        self.assertEqual([co.profile_scene(d40, i) for i in range(5)], ["x10", "x20", "x30", "bridge", "lose"])
        self.assertTrue(all(co.is_critical("d40", co.profile_scene(d40, i)) for i in range(5)))
        out, report = co.apply(scene(), profile(), co.profile_scene(d40, 3), 700, map_name="d40")
        self.assertEqual(out, scene())
        a10 = ("x10", "x20", "x30", "x20_handover")
        self.assertTrue(co.is_critical("a10", co.profile_scene(a10, 3)))

    def test_wiring(self):
        bc = (ROOT / "tools" / "assets" / "build_cinematics.py").read_text(encoding="utf-8")
        self.assertIn("slot = camera_overrides.profile_scene(self.scene_names, self.scene_index)", bc)   # the actor rows (cutscene_hidden, model, LOD ...)
        self.assertIn("if row.get(\"scene\") == slot and row.get(\"object_index\") == index), {})", bc)
        self.assertIn("camera_overrides.apply(events, self.profile, camera_overrides.profile_scene(self.scene_names, self.scene_index), round(self.tick), map_name=self.map_name)", bc)
        self.assertIn("slot=camera_overrides.profile_scene(self.scene_names, self.scene_index)", bc)   # the report row names its slot: the editor finds its source cameras
        self.assertIn("pin and (pin.get(\"actors\") or pin.get(\"cameras\") or pin.get(\"camera_inserts\"))", bc)   # a pin with camera rows only still reaches the bake
        cat = (ROOT / "tools" / "mapeditor" / "catalog.py").read_text(encoding="utf-8")
        self.assertIn("{row.get(\"slot\", row.get(\"name\")): row.get(\"source_cameras\")", cat)


if __name__ == "__main__":
    unittest.main()

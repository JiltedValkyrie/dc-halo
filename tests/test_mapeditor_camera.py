"""UE5 navigation of tools/mapeditor/camera.py: every sign and direction, headless (numpy only)."""
import math
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.mapeditor import camera as C  # noqa: E402
from tools.mapeditor import formats as F  # noqa: E402


def cam(**kw):
    return C.EditorCamera(position=kw.pop("position", (0.0, 0.0, 2.0)), **kw)


class Basis(unittest.TestCase):
    def test_halo_axes(self):
        c = cam()
        np.testing.assert_allclose(c.forward(), (1, 0, 0), atol=1e-12)
        np.testing.assert_allclose(c.right(), (0, -1, 0), atol=1e-12)   # Halo +Y is LEFT, so right is -Y
        np.testing.assert_allclose(c.up(), (0, 0, 1), atol=1e-12)
        c.yaw = math.pi / 2
        np.testing.assert_allclose(c.forward(), (0, 1, 0), atol=1e-12)
        c.pitch = math.pi / 4
        self.assertGreater(c.forward()[2], 0.7)

    def test_view_matrix_maps_world_to_eye(self):
        c = cam(position=(10, 5, 3), yaw=0.7, pitch=-0.2)
        v = c.view_matrix().astype(np.float64)
        eye = v @ np.array([*c.position, 1.0])
        np.testing.assert_allclose(eye[:3], 0, atol=1e-5)
        ahead = v @ np.array([*(c.position + c.forward() * 4), 1.0])
        np.testing.assert_allclose(ahead[:3], (0, 0, -4), atol=1e-5)               # -Z is forward in GL eye space
        right = v @ np.array([*(c.position + c.right() * 2), 1.0])
        np.testing.assert_allclose(right[:3], (2, 0, 0), atol=1e-5)                 # +X is right on screen
        up = v @ np.array([*(c.position + c.up() * 2), 1.0])
        np.testing.assert_allclose(up[:3], (0, 2, 0), atol=1e-5)
        self.assertEqual(c.view_matrix().dtype, np.float32)

    def test_view_is_right_handed(self):
        c = cam(yaw=1.0, pitch=0.3)
        f, r, u = c.forward(), c.right(), c.up()
        np.testing.assert_allclose(np.cross(r, u), -f, atol=1e-9)                   # x_eye cross y_eye = z_eye = -forward


class Projection(unittest.TestCase):
    def project(self, c, p, **kw):
        clip = c.view_projection(**kw).astype(np.float64) @ np.array([*p, 1.0])
        return clip[:3] / clip[3]

    def test_default_fov_is_90_horizontal(self):
        c = cam(aspect=16 / 9)
        self.assertAlmostEqual(math.degrees(c.fov), 90.0)
        # a point at 45 degrees to the right (-Y) lands on the right edge, regardless of depth
        n = self.project(c, c.position + np.array([5.0, -5.0, 0.0]))
        self.assertAlmostEqual(n[0], 1.0, places=5)
        n = self.project(c, c.position + np.array([5.0, 5.0, 0.0]))
        self.assertAlmostEqual(n[0], -1.0, places=5)
        # vertical half-extent follows the aspect: tan(v/2) = tan(h/2) / aspect
        n = self.project(c, c.position + np.array([5.0, 0.0, 5.0 / (16 / 9)]))
        self.assertAlmostEqual(n[1], 1.0, places=5)

    def test_depth_range_standard_and_reverse(self):
        c = cam()
        near = self.project(c, c.position + c.forward() * c.near)
        far = self.project(c, c.position + c.forward() * c.far)
        self.assertAlmostEqual(near[2], -1.0, places=4)
        self.assertAlmostEqual(far[2], 1.0, places=3)
        rn = self.project(c, c.position + c.forward() * c.near, reverse_z=True)
        rf = self.project(c, c.position + c.forward() * c.far, reverse_z=True)
        self.assertAlmostEqual(rn[2], 1.0, places=4)
        self.assertAlmostEqual(rf[2], 0.0, places=4)
        mid = self.project(c, c.position + c.forward() * 10.0, reverse_z=True)
        self.assertTrue(0.0 < mid[2] < 1.0)
        self.assertEqual(c.projection_matrix().dtype, np.float32)

    def test_screen_ray_through_centre_and_corner(self):
        c = cam(position=(1, 2, 3), yaw=0.4, pitch=-0.1)
        o, d = c.screen_ray(400, 300, 800, 600)
        np.testing.assert_allclose(d, c.forward(), atol=1e-9)
        np.testing.assert_allclose(o, c.position)
        # a world point projected to a pixel, then back through screen_ray, lies on the ray
        w, h = 1280, 720
        c.set_viewport(w, h)
        p = c.position + c.forward() * 7 + c.right() * 1.3 - c.up() * 0.8
        n = self.project(c, p)
        px, py = (n[0] + 1) * 0.5 * w, (1 - n[1]) * 0.5 * h
        o, d = c.screen_ray(px, py, w, h)
        t = float(np.dot(p - o, d))
        np.testing.assert_allclose(o + d * t, p, atol=1e-5)
        # top-left pixel looks up and to the left
        _, d = c.screen_ray(0, 0, w, h)
        self.assertGreater(np.dot(d, c.up()), 0)
        self.assertLess(np.dot(d, c.right()), 0)


class Look(unittest.TestCase):
    def test_drag_right_turns_right(self):
        c = cam()
        c.look(100, 0)
        self.assertLess(c.yaw, 0)                         # clockwise from above = toward -Y = the right-hand side
        self.assertGreater(np.dot(c.forward(), (0, -1, 0)), 0.1)
        self.assertGreater(c.forward()[0], 0.5)

    def test_drag_left_turns_left(self):
        c = cam()
        c.look(-100, 0)
        self.assertGreater(c.yaw, 0)
        self.assertGreater(c.forward()[1], 0.1)

    def test_drag_up_looks_up(self):
        c = cam()
        c.look(0, -100)                                   # screen y is down: up is negative
        self.assertGreater(c.pitch, 0)
        self.assertGreater(c.forward()[2], 0.1)
        c2 = cam()
        c2.look(0, 100)
        self.assertLess(c2.pitch, 0)

    def test_pitch_clamped_below_the_pole(self):
        c = cam()
        c.look(0, -1e6)
        self.assertLess(c.pitch, math.pi / 2)
        self.assertGreater(c.forward()[2], 0.999)
        self.assertTrue(np.isfinite(c.view_matrix()).all())
        c.look(0, 2e6)
        self.assertGreater(c.pitch, -math.pi / 2)

    def test_yaw_wraps(self):
        c = cam()
        for _ in range(1000):
            c.look(10, 0)
        self.assertTrue(-math.pi <= c.yaw <= math.pi)


class Fly(unittest.TestCase):
    def fly(self, keys, dt=0.2, **kw):
        c = cam(**kw)
        c.begin_fly()
        moved = c.update(dt, keys)
        return c, moved

    def test_not_flying_does_not_move(self):
        c = cam()
        self.assertFalse(c.update(1.0, {"w"}))
        np.testing.assert_allclose(c.position, (0, 0, 2))

    def test_wasd_directions(self):
        speed = cam().speed * 0.2
        c, moved = self.fly({"w"})
        self.assertTrue(moved)
        np.testing.assert_allclose(c.position - (0, 0, 2), (speed, 0, 0), atol=1e-9)
        c, _ = self.fly({"s"})
        np.testing.assert_allclose(c.position - (0, 0, 2), (-speed, 0, 0), atol=1e-9)
        c, _ = self.fly({"d"})        # strafe right = -Y when looking along +X
        np.testing.assert_allclose(c.position - (0, 0, 2), (0, -speed, 0), atol=1e-9)
        c, _ = self.fly({"a"})
        np.testing.assert_allclose(c.position - (0, 0, 2), (0, speed, 0), atol=1e-9)

    def test_q_down_e_up_in_world_z(self):
        speed = cam().speed * 0.2
        c, _ = self.fly({"e"})
        np.testing.assert_allclose(c.position - (0, 0, 2), (0, 0, speed), atol=1e-9)
        c, _ = self.fly({"q"})
        np.testing.assert_allclose(c.position - (0, 0, 2), (0, 0, -speed), atol=1e-9)
        c, _ = self.fly({"space"})
        self.assertGreater(c.position[2], 2)
        c, _ = self.fly({"c"})
        self.assertLess(c.position[2], 2)
        # vertical keys stay vertical even when looking down
        c = cam(pitch=-1.0)
        c.begin_fly()
        c.update(0.2, {"e"})
        np.testing.assert_allclose(c.position[:2], 0, atol=1e-12)

    def test_forward_follows_pitch(self):
        c = cam(pitch=math.radians(45))
        c.begin_fly()
        c.update(0.2, {"w"})
        self.assertGreater(c.position[2], 2.0)

    def test_diagonal_is_not_faster(self):
        speed = cam().speed * 0.2
        c, _ = self.fly({"w", "d"})
        self.assertAlmostEqual(float(np.linalg.norm(c.position - (0, 0, 2))), speed, places=9)

    def test_shift_boost(self):
        a, _ = self.fly({"w"})
        b, _ = self.fly({"w", "shift"})
        self.assertAlmostEqual((b.position[0]) / (a.position[0]), C.BOOST)

    def test_dt_scales_and_is_bounded(self):
        a, _ = self.fly({"w"}, dt=0.1)
        b, _ = self.fly({"w"}, dt=0.2)
        self.assertAlmostEqual(b.position[0] / a.position[0], 2.0)
        c, _ = self.fly({"w"}, dt=30.0)                     # a stall must not teleport the camera
        self.assertLessEqual(c.position[0], cam().speed * 0.25 + 1e-9)

    def test_keys_are_case_insensitive_and_idle_is_no_move(self):
        c, moved = self.fly({"W"})
        self.assertTrue(moved)
        c, moved = self.fly(set())
        self.assertFalse(moved)

    def test_cancel_restores_pose_and_end_stops(self):
        c = cam(yaw=0.3, pitch=0.1)
        c.begin_fly()
        c.update(0.2, {"w"})
        c.look(40, 10)
        c.cancel_fly()
        np.testing.assert_allclose(c.position, (0, 0, 2))
        self.assertAlmostEqual(c.yaw, 0.3)
        self.assertAlmostEqual(c.pitch, 0.1)
        self.assertFalse(c.flying)
        c.begin_fly()
        c.update(0.2, {"w"})
        c.end_fly()
        pos = c.position.copy()
        c.update(0.2, {"w"})
        np.testing.assert_allclose(c.position, pos)


class Speed(unittest.TestCase):
    def test_levels_clamp_1_to_8(self):
        c = cam(speed_level=4)
        for _ in range(20):
            c.wheel(1, flying=True)
        self.assertEqual(c.speed_level, 8)
        for _ in range(20):
            c.wheel(-1, flying=True)
        self.assertEqual(c.speed_level, 1)
        self.assertEqual(cam(speed_level=99).speed_level, 8)
        self.assertEqual(cam(speed_level=-3).speed_level, 1)

    def test_speed_doubles_per_level_and_scalar_multiplies(self):
        c = cam(speed_level=3)
        s3 = c.speed
        c.step_speed(1)
        self.assertAlmostEqual(c.speed / s3, 2.0)
        c.speed_scalar = 2.0
        self.assertAlmostEqual(c.speed / (s3 * 2), 2.0)

    def test_wheel_while_flying_changes_speed_not_position(self):
        c = cam()
        c.begin_fly()
        pos = c.position.copy()
        level = c.speed_level
        self.assertEqual(c.wheel(1), level + 1)
        np.testing.assert_allclose(c.position, pos)

    def test_faster_level_moves_farther(self):
        a, b = cam(speed_level=2), cam(speed_level=6)
        for c in (a, b):
            c.begin_fly()
            c.update(0.1, {"w"})
        self.assertGreater(b.position[0], a.position[0])


class Dolly(unittest.TestCase):
    def test_wheel_without_rmb_dollies_along_view(self):
        c = cam(yaw=0.8, pitch=0.2)
        before = c.position.copy()
        step = c.wheel(1)
        np.testing.assert_allclose(c.position - before, c.forward() * step, atol=1e-9)
        self.assertGreater(step, 0)

    def test_scroll_down_moves_back(self):
        c = cam()
        c.wheel(-1)
        self.assertLess(c.position[0], 0)

    def test_dolly_step_follows_speed_level_and_scalar_not_the_pivot(self):
        near = cam()
        near.set_pivot(near.position + (3, 0, 0))
        far = cam()
        far.set_pivot(far.position + (300, 0, 0))
        self.assertEqual(near.dolly_step(), far.dolly_step())           # a stale pivot cannot change the wheel
        slow, fast = cam(speed_level=1), cam(speed_level=8)
        self.assertGreater(fast.dolly_step(), slow.dolly_step())
        self.assertAlmostEqual(fast.dolly_step() / slow.dolly_step(), 2.0 ** 7)
        scaled = cam(speed_scalar=2.0)
        self.assertAlmostEqual(scaled.dolly_step(), 2.0 * cam().dolly_step())
        self.assertAlmostEqual(cam().dolly_step(), cam().speed * C.WHEEL_SECONDS)   # about half a second of flight per notch

    def test_wheel_travels_linearly_and_far_enough(self):
        # finding: with the old 12%-of-pivot-distance step, 100 wu forward took 619 notches at level 4 (0.12 wu per notch once the
        # pivot was passed). A fixed step crosses a level in a handful of notches and every notch moves the same distance.
        c = cam(speed_level=6)
        c.set_pivot(c.position + (30, 0, 0))
        notches = 0
        steps = []
        while c.position[0] < 100.0:
            before = c.position[0]
            c.wheel(1)
            steps.append(c.position[0] - before)
            notches += 1
        self.assertLessEqual(notches, 20)
        np.testing.assert_allclose(steps, steps[0])
        d4 = cam()
        for _ in range(100):
            d4.wheel(1)
        self.assertGreater(d4.position[0], 100.0)                       # level 4: 100 notches go a long way, never 0.12 wu each

    def test_wheel_past_the_pivot_keeps_a_pivot_in_front(self):
        c = cam()
        c.set_pivot(c.position + (2, 0, 0))
        for _ in range(5):
            c.wheel(1)
        self.assertTrue(c.pivot_valid())
        self.assertGreater(np.dot(c.pivot - c.position, c.forward()), 0.0)


class Pan(unittest.TestCase):
    def test_scene_follows_cursor(self):
        c = cam()
        c.set_pivot(c.position + (10, 0, 0))
        before = c.view_matrix().astype(np.float64) @ np.array([*c.pivot, 1.0])
        c.pan(100, 0, 720)                                   # drag right: the camera slides left
        self.assertGreater(c.position[1], 0)                 # +Y is left
        c.pan(0, 100, 720)                                   # drag down: the camera rises
        self.assertGreater(c.position[2], 2)
        # orientation unchanged, pivot distance unchanged, pivot appears at the same eye-space point
        after = c.view_matrix().astype(np.float64) @ np.array([*c.pivot, 1.0])
        np.testing.assert_allclose(after, before, atol=1e-5)
        self.assertAlmostEqual(c.yaw, 0.0)

    def test_pan_is_one_to_one_at_the_pivot_depth(self):
        c = cam(aspect=16 / 9)
        c.set_pivot(c.position + (10, 0, 0))
        h = 720.0
        p = c.view_projection().astype(np.float64)
        pre = p @ np.array([*c.pivot, 1.0])
        pre = pre[:3] / pre[3]
        before = c.position.copy()
        delta = c.pan(0, 72.0, h)
        # 72 px down on a 720 px viewport = 10% of the screen height = 0.1 * 2 * tan(v/2) * 10 wu
        expected = 0.1 * 2.0 * math.tan(c.vertical_fov / 2) * 10.0
        self.assertAlmostEqual(float(np.linalg.norm(delta)), expected, places=6)
        np.testing.assert_allclose(c.position, before + delta)
        # the pivot travelled with the camera so it stays put; a fixed world point moves on screen
        fixed = p @ np.array([*(before + (10, 0, 0)), 1.0])
        post = c.view_projection().astype(np.float64) @ np.array([*(before + (10, 0, 0)), 1.0])
        # camera rose, so the fixed world point moved DOWN on screen (the scene follows the cursor down)
        self.assertLess(post[1] / post[3], fixed[1] / fixed[3])
        self.assertAlmostEqual((fixed[1] / fixed[3] - post[1] / post[3]) * h / 2.0, 72.0, delta=1.0)

    def test_pan_moves_with_the_view_axes_when_rotated(self):
        c = cam(yaw=math.pi / 2)                             # looking along +Y
        c.pan(100, 0, 720)
        self.assertLess(c.position[0], 0)                    # right is +X here; dragging right moves the camera -X


class LmbDrag(unittest.TestCase):
    def test_horizontal_turns_vertical_moves_on_the_ground_plane(self):
        c = cam(pitch=0.5)
        c.lmb_drag(100, 0)
        self.assertLess(c.yaw, 0)                            # drag right turns right
        np.testing.assert_allclose(c.position, (0, 0, 2))     # no translation from horizontal motion
        self.assertAlmostEqual(c.pitch, 0.5)                  # pitch untouched
        c = cam(pitch=0.5)
        c.lmb_drag(0, -100)                                  # drag up = forward
        self.assertGreater(c.position[0], 0)
        self.assertAlmostEqual(c.position[2], 2.0)            # stays at the same height even when looking up
        c.lmb_drag(0, 200)                                    # drag down = back
        self.assertLess(c.position[0], 0)


class Orbit(unittest.TestCase):
    def setUp(self):
        self.c = cam(position=(-8.0, 3.0, 4.0), yaw=0.3, pitch=-0.2)
        self.c.set_pivot((2.0, 1.0, 1.0))

    def test_distance_is_constant(self):
        d = self.c.pivot_distance()
        for dx, dy in ((50, 0), (0, 40), (-120, 75), (333, -222), (0, 5000), (0, -5000)):
            self.c.orbit(dx, dy)
            self.assertAlmostEqual(self.c.pivot_distance(), d, places=9)

    def test_pivot_keeps_its_place_on_screen(self):
        before = self.c.view_matrix().astype(np.float64) @ np.array([*self.c.pivot, 1.0])
        self.c.orbit(90, -60)
        after = self.c.view_matrix().astype(np.float64) @ np.array([*self.c.pivot, 1.0])
        np.testing.assert_allclose(after, before, atol=1e-4)

    def test_drag_right_turns_view_right_and_swings_camera_left(self):
        c = cam(position=(-10, 0, 0), yaw=0.0)
        c.set_pivot((0, 0, 0))
        c.orbit(100, 0)
        self.assertLess(c.yaw, 0)                            # looks to the right
        # camera moved to the LEFT of the pivot (+Y) while looking back at it
        self.assertGreater(c.position[1], 0)
        fwd = c.forward()
        to_pivot = -c.position / np.linalg.norm(c.position)
        np.testing.assert_allclose(fwd, to_pivot, atol=1e-6)

    def test_drag_up_looks_up_and_camera_drops(self):
        c = cam(position=(-10, 0, 0), yaw=0.0)
        c.set_pivot((0, 0, 0))
        c.orbit(0, -80)
        self.assertGreater(c.pitch, 0)
        self.assertLess(c.position[2], 0)                    # the camera dips below while looking up at the pivot

    def test_pitch_stays_clamped(self):
        self.c.orbit(0, -1e7)
        self.assertLessEqual(self.c.pitch, C.MAX_PITCH + 1e-9)
        self.assertTrue(np.isfinite(self.c.position).all())


class AltDolly(unittest.TestCase):
    def test_toward_and_away_keep_orientation(self):
        c = cam(position=(-10, 0, 0))
        c.set_pivot((0, 0, 0))
        c.alt_dolly(-100)
        self.assertLess(c.pivot_distance(), 10)
        self.assertAlmostEqual(c.yaw, 0.0)
        c.alt_dolly(300)
        self.assertGreater(c.pivot_distance(), 10)

    def test_never_reaches_zero(self):
        c = cam(position=(-10, 0, 0))
        c.set_pivot((0, 0, 0))
        for _ in range(200):
            c.alt_dolly(-500)
        self.assertGreaterEqual(c.pivot_distance(), c.min_pivot_distance - 1e-12)


class StalePivot(unittest.TestCase):
    """Pan, Alt+LMB orbit and Alt+RMB dolly work about the pivot; a pivot left behind by a fly must not leak into them."""

    def behind(self):
        c = cam(position=(0, 0, 2))
        c.set_pivot((-2.8, 0, 2))                                       # the finding: 2.8 wu behind the camera
        return c

    def test_pivot_behind_is_invalid_and_in_front_is_valid(self):
        c = self.behind()
        self.assertFalse(c.pivot_valid())
        c.set_pivot((5, 0, 2))
        self.assertTrue(c.pivot_valid())

    def test_reseed_puts_the_pivot_ahead_at_the_clamped_old_distance(self):
        c = self.behind()
        c.pivot_limit = 50.0
        d = c.reseed_pivot()
        self.assertAlmostEqual(d, 2.8)
        np.testing.assert_allclose(c.pivot, c.position + c.forward() * 2.8)
        c.set_pivot((0, 900, 2))
        self.assertAlmostEqual(c.reseed_pivot(), 50.0)                  # never farther than the scene is wide
        c.set_pivot(c.position + (0.1, 0, 0))
        self.assertAlmostEqual(c.reseed_pivot(), 1.0)                   # and never a hair in front of the eye

    def test_pan_after_fly_is_scaled_by_a_sane_distance(self):
        c = self.behind()
        c.pivot_limit = 100.0
        delta = c.pan(100, 0, 720)
        self.assertGreater(np.linalg.norm(delta), 0.1)                  # was 0.003 wu per pixel with the pivot behind
        self.assertTrue(c.pivot_valid())

    def test_orbit_with_the_pivot_behind_turns_about_a_point_in_front(self):
        c = self.behind()
        c.orbit(100, 0)
        self.assertTrue(c.pivot_valid() or c.pivot_distance() > 0)
        # the camera moved around the (re-seeded) pivot, which sits ahead of where the camera looked before
        self.assertGreater(np.dot(c.pivot - c.position, c.forward()), 0.0)

    def test_alt_dolly_with_the_pivot_behind_moves_toward_what_is_in_front(self):
        c = self.behind()
        c.alt_dolly(-100)                                               # drag up = toward the pivot
        self.assertGreater(c.position[0], 0.0)

    def test_pan_distance_after_a_far_fly_is_not_the_old_pivot_distance(self):
        # the pivot is where the camera used to look; reseeding on fly end (viewport._end_fly) makes pan use the new view
        c = cam(position=(0, 0, 2))
        c.set_pivot((30, 0, 2))
        c.position = np.array([-150.0, 0, 2])                           # flew 150 wu away: pivot 180 wu ahead, stale
        c.reseed_pivot(8.0)                                             # what the viewport does with the depth under the cursor
        self.assertAlmostEqual(c.pivot_distance(), 8.0)
        self.assertTrue(c.pivot_valid())


class Frame(unittest.TestCase):
    def test_sphere_fits_the_narrow_fov(self):
        for aspect in (16 / 9, 1.0, 0.6):
            c = cam(aspect=aspect, yaw=0.5, pitch=-0.3)
            center, radius = np.array([40.0, -20.0, 5.0]), 7.5
            d = c.frame_bounds(center, radius)
            np.testing.assert_allclose(c.pivot, center)
            self.assertAlmostEqual(c.pivot_distance(), d)
            # the whole sphere is inside the frustum: angular radius <= the smaller half fov
            angular = math.asin(radius / d)
            self.assertLessEqual(angular, min(c.fov, c.vertical_fov) / 2 + 1e-9)
            self.assertGreater(angular, min(c.fov, c.vertical_fov) / 2 * 0.8)    # ...and not wastefully far
            # the centre projects to the middle of the screen
            clip = c.view_projection().astype(np.float64) @ np.array([*center, 1.0])
            np.testing.assert_allclose(clip[:2] / clip[3], 0, atol=1e-5)
            # extreme sphere points stay inside NDC
            for axis in (c.right(), -c.right(), c.up(), -c.up()):
                p = center + axis * radius
                clip = c.view_projection().astype(np.float64) @ np.array([*p, 1.0])
                self.assertLessEqual(max(abs(clip[0]), abs(clip[1])) / clip[3], 1.0 + 1e-6)

    def test_view_direction_preserved_and_tiny_radius_safe(self):
        c = cam(yaw=1.1, pitch=0.2)
        f = c.forward().copy()
        c.frame_bounds((1, 2, 3), 0.0)
        np.testing.assert_allclose(c.forward(), f)
        self.assertGreater(c.pivot_distance(), c.near)

    def test_distance_scales_with_radius(self):
        c = cam()
        a = c.frame_bounds((0, 0, 0), 1.0)
        b = c.frame_bounds((0, 0, 0), 10.0)
        self.assertAlmostEqual(b / a, 10.0, places=6)


class Bookmarks(unittest.TestCase):
    def test_store_and_jump(self):
        c = cam(position=(1, 2, 3), yaw=0.4, pitch=0.1, speed_level=6)
        c.store_bookmark(3)
        c.position = np.array([9.0, 9.0, 9.0])
        c.yaw = -1.0
        c.speed_level = 1
        self.assertTrue(c.jump_bookmark(3))
        np.testing.assert_allclose(c.position, (1, 2, 3))
        self.assertAlmostEqual(c.yaw, 0.4)
        self.assertEqual(c.speed_level, 6)
        self.assertFalse(c.jump_bookmark(7))

    def test_state_round_trips_through_json(self):
        import json
        c = cam(position=(1, 2, 3), yaw=0.4, pitch=0.1)
        c.set_pivot((5, 5, 5))
        s = json.loads(json.dumps(c.state()))
        d = cam()
        d.set_state(s)
        np.testing.assert_allclose(d.view_matrix(), c.view_matrix())
        np.testing.assert_allclose(d.pivot, c.pivot)


class PilotCamera(unittest.TestCase):
    def test_apply_camera_state_matches_opence_forward_and_up(self):
        from tools.mapeditor.timeline import CameraState
        for yaw, pitch, roll in ((0.0, 0.0, 0.0), (1.2, 0.3, 0.0), (-2.0, -0.4, 0.25), (3.0, 0.1, -0.5)):
            state = CameraState((10.0, -4.0, 2.0), yaw, pitch, roll, 1.1)
            f, u = state.forward_up()
            c = cam()
            c.apply_camera_state(state)
            cf, cu = c.forward_up()
            np.testing.assert_allclose(cf, f, atol=1e-9)
            np.testing.assert_allclose(cu, u, atol=1e-9)
            np.testing.assert_allclose(c.position, (10, -4, 2))
            self.assertAlmostEqual(c.fov, 2.0 * math.atan(0.85 * math.tan(0.55)))   # level.c cutscene_focal: OpenCE's 0.85 at 4:3

    def test_fov_conventions(self):
        from tools.mapeditor.timeline import CameraState
        state = CameraState((0.0, 0.0, 0.0), 0.0, 0.0, 0.0, 1.2217304706573486)      # 70 degrees
        c = cam(aspect=4 / 3)
        c.apply_camera_state(state)                                    # the port: horizontal 2 atan(0.85 tan(fov / 2)) (level.c cutscene_focal)
        self.assertLess(c.fov, state.fov)
        self.assertAlmostEqual(c.fov, state.opence_horizontal_fov(4 / 3))
        self.assertAlmostEqual(c.vertical_fov, state.opence_vertical_fov)   # at 4:3 the port is OpenCE
        c.apply_camera_state(state, "opence")                          # OpenCE: vertical = 2 atan(0.75 * 0.85 * tan(fov / 2))
        self.assertAlmostEqual(c.vertical_fov, state.opence_vertical_fov)
        self.assertLess(c.fov, state.fov)
        self.assertAlmostEqual(c.fov, state.opence_horizontal_fov(4 / 3))
        wide = cam(aspect=16 / 9)
        wide.apply_camera_state(state)                                 # 'port' keeps the horizontal angle whatever the editor viewport
        self.assertAlmostEqual(wide.fov, state.opence_horizontal_fov(4 / 3))


if __name__ == "__main__":
    unittest.main()

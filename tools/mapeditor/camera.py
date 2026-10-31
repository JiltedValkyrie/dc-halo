"""Unreal Engine 5 viewport navigation as a pure-numpy controller (no Qt, no GL), so every sign is unit-testable.

World: Halo, right-handed, +Z up, +X is yaw 0, +Y is to the left (OpenCE: forward / left / up). Camera angles here are the
usual editor ones: yaw about +Z (counter-clockwise from above, so a yaw of +90 degrees looks along +Y), pitch up positive,
roll about the view axis (positive tips the up vector toward the right, like Halo's). They are NOT Halo's Euler
convention (matrix4x3_rotation_from_angles); cinematic cameras are converted by apply_camera_state().

Mouse deltas are screen pixels, x right, y DOWN, so 'drag right' is dx > 0 and 'drag up' is dy < 0.

UE5 behaviour implemented (the table in docs/archive/build/DCE_MAP_EDITOR.md):
  RMB held (fly)      look(dx, dy): drag right turns the view right, drag up looks up
                      update(dt, keys): W/S forward-back along the view, A/D strafe, E or Space up, Q or C down (world Z),
                      Shift = boost x4; wheel changes the speed level 1..8 (wheel(notches, flying=True)); end_fly(); cancel_fly()
                      restores the pose the fly began at (Esc)
  no RMB              wheel = dolly along the view: a fixed step per notch (0.4 s of flight at the speed level and scalar),
                      independent of the pivot, so travelling across a level takes a handful of notches
                      pan(dx, dy, viewport_h)  MMB / Alt+MMB: the scene follows the cursor, 1:1 at the pivot's depth
                      lmb_drag(dx, dy)         LMB drag: horizontal yaw, vertical moves forward/back along the heading
                      orbit(dx, dy)            Alt+LMB: rigid orbit about the pivot (the pivot keeps its screen position)
                      alt_dolly(dy)            Alt+RMB: dolly toward (drag up) / away from (drag down) the pivot
  frame_bounds(center, radius) = F / double click (fits the sphere in the narrower fov, sets the pivot); bookmarks Ctrl+1..9 / 1..9.
Default FOV 90 degrees horizontal, near 0.02 wu, far 20000 wu.
"""
import math

import numpy as np

WORLD_UP = np.array([0.0, 0.0, 1.0])
SPEED_LEVELS = 8
# world units per second at speed level 1..8 (Halo scale: 1 wu = 10 ft; a marine is ~0.6 wu, a hangar bay ~100 wu)
BASE_SPEEDS = tuple(0.5 * 2.0 ** i for i in range(SPEED_LEVELS))
MAX_PITCH = math.radians(89.9)
DEFAULT_FOV = math.pi / 2
BOOST = 4.0
WHEEL_SECONDS = 0.4     # one wheel notch moves the camera as far as 0.4 s of flight at the current speed level and scalar


def _unit(v):
    n = float(np.linalg.norm(v))
    return v / n if n > 1e-12 else v


def _rodrigues(v, axis, angle):
    axis = _unit(np.asarray(axis, np.float64))
    c, s = math.cos(angle), math.sin(angle)
    return v * c + np.cross(axis, v) * s + axis * float(np.dot(axis, v)) * (1.0 - c)


class EditorCamera:
    def __init__(self, position=(0.0, 0.0, 2.0), yaw=0.0, pitch=0.0, fov=DEFAULT_FOV, speed_level=4, speed_scalar=1.0,
                 near=0.02, far=20000.0, aspect=16.0 / 9.0):
        self.position = np.array(position, np.float64)
        self.yaw = float(yaw)
        self.pitch = float(pitch)
        self.roll = 0.0
        self.fov = float(fov)                 # horizontal, radians
        self.speed_level = int(speed_level)
        self.speed_scalar = float(speed_scalar)
        self.near = float(near)
        self.far = float(far)
        self.aspect = float(aspect)
        self.look_sensitivity = math.radians(0.2)   # radians per pixel
        self.dolly_drag_rate = 0.005                # Alt+RMB: distance factor exp(dy * rate)
        self.min_pivot_distance = 0.05
        self.pivot_limit = 100.0                    # reseed_pivot() never puts the pivot farther than this (the viewport sets it to the scene size)
        self.bookmarks = {}
        self.flying = False
        self._fly_start = None
        self.pivot = self.position + self.forward() * 10.0
        self.clamp_speed()

    # -- basis ---------------------------------------------------------------------------------------------------
    def forward(self):
        cp = math.cos(self.pitch)
        return np.array([cp * math.cos(self.yaw), cp * math.sin(self.yaw), math.sin(self.pitch)])

    def right(self):
        """Unit vector to the right of the view (forward x up): -Y when looking along +X."""
        return self._basis()[1]

    def up(self):
        return self._basis()[2]

    def _basis(self):
        f = self.forward()
        r = _unit(np.cross(f, WORLD_UP))
        u = np.cross(r, f)
        if self.roll:
            r = _rodrigues(r, f, self.roll)
            u = _rodrigues(u, f, self.roll)
        return f, r, u

    def forward_up(self):
        f, _, u = self._basis()
        return f, u

    @property
    def vertical_fov(self):
        return 2.0 * math.atan(math.tan(self.fov * 0.5) / self.aspect)

    # -- speed ---------------------------------------------------------------------------------------------------
    @property
    def speed(self):
        """Fly speed in world units per second at the current level and scalar."""
        return BASE_SPEEDS[self.speed_level - 1] * self.speed_scalar

    def clamp_speed(self):
        self.speed_level = max(1, min(SPEED_LEVELS, int(self.speed_level)))
        self.speed_scalar = max(0.05, min(20.0, float(self.speed_scalar)))

    def set_speed_level(self, level):
        self.speed_level = int(level)
        self.clamp_speed()
        return self.speed_level

    def step_speed(self, steps):
        """Move the speed level by whole steps (clamped 1..8); returns the new level."""
        return self.set_speed_level(self.speed_level + int(steps))

    # -- fly (RMB held) ------------------------------------------------------------------------------------------
    def begin_fly(self):
        self.flying = True
        self._fly_start = (self.position.copy(), self.yaw, self.pitch, self.roll)

    def end_fly(self):
        self.flying = False
        self._fly_start = None

    def cancel_fly(self):
        """Esc while flying: back to the pose the fly began at."""
        if self._fly_start is not None:
            self.position, self.yaw, self.pitch, self.roll = (self._fly_start[0].copy(), *self._fly_start[1:])
        self.end_fly()

    def update(self, dt, keys):
        """Advance a fly by dt seconds with the held keys (lowercase names: w a s d q e c space shift). -> True if moved."""
        if not self.flying or dt <= 0:
            return False
        keys = {k.lower() for k in keys}
        f = self.forward()
        r = _unit(np.cross(f, WORLD_UP))
        move = np.zeros(3)
        if "w" in keys:
            move += f
        if "s" in keys:
            move -= f
        if "d" in keys:
            move += r
        if "a" in keys:
            move -= r
        if "e" in keys or "space" in keys:
            move += WORLD_UP
        if "q" in keys or "c" in keys:
            move -= WORLD_UP
        if not move.any():
            return False
        speed = self.speed * (BOOST if "shift" in keys else 1.0)
        self.position = self.position + _unit(move) * speed * min(float(dt), 0.25)
        return True

    def look(self, dx, dy):
        """Mouse look: drag right (dx > 0) turns right, drag up (dy < 0) looks up."""
        self.yaw = self._wrap(self.yaw - dx * self.look_sensitivity)
        self.pitch = max(-MAX_PITCH, min(MAX_PITCH, self.pitch - dy * self.look_sensitivity))

    @staticmethod
    def _wrap(a):
        return (a + math.pi) % (2 * math.pi) - math.pi

    # -- wheel ---------------------------------------------------------------------------------------------------
    def wheel(self, notches, flying=None):
        """Wheel notches (+1 = scroll up). While flying (RMB held) it steps the speed level; otherwise it dollies along the view.
        -> the new speed level while flying, else the distance moved."""
        flying = self.flying if flying is None else flying
        if flying:
            return self.step_speed(int(round(notches)))
        return self.dolly(notches)

    def dolly_step(self):
        """Distance of one wheel notch: what a fly covers in WHEEL_SECONDS at the current speed level and scalar. It does not
        depend on the pivot, which goes stale after every fly or pan."""
        return self.speed * WHEEL_SECONDS

    def dolly(self, notches):
        step = notches * self.dolly_step()
        f = self.forward()
        self.position = self.position + f * step
        if not self.pivot_valid():                            # went through the pivot: keep it in front
            self.reseed_pivot(max(abs(step), 1.0))
        return step

    # -- pivot and the mouse-driven moves ------------------------------------------------------------------------------
    def set_pivot(self, point):
        self.pivot = np.array(point, np.float64)

    def pivot_distance(self):
        return float(np.linalg.norm(self.pivot - self.position))

    def pivot_valid(self):
        """True while the pivot is in front of the camera (a pivot behind it makes pan, orbit and Alt+RMB turn about an off-screen point)."""
        return float(np.dot(self.pivot - self.position, self.forward())) >= self.min_pivot_distance * 0.5

    def reseed_pivot(self, distance=None):
        """Put the pivot straight ahead of the camera. Default distance: the old pivot distance, clamped to 1..pivot_limit."""
        if distance is None:
            distance = min(max(self.pivot_distance(), 1.0), max(self.pivot_limit, 1.0))
        self.pivot = self.position + self.forward() * max(float(distance), self.min_pivot_distance)
        return self.pivot_distance()

    def pan(self, dx, dy, viewport_h=None):
        """MMB drag (truck/pedestal): the point under the cursor at the pivot's depth stays under the cursor. dx > 0 moves
        the camera left, dy > 0 (drag down) moves it up. The pivot travels with the camera."""
        h = float(viewport_h) if viewport_h else 1080.0
        if not self.pivot_valid():
            self.reseed_pivot()
        per_pixel = 2.0 * math.tan(self.vertical_fov * 0.5) * max(self.pivot_distance(), 0.5) / h
        _, r, u = self._basis()
        delta = (-r * dx + u * dy) * per_pixel
        self.position = self.position + delta
        self.pivot = self.pivot + delta
        return delta

    def lmb_drag(self, dx, dy):
        """LMB drag: horizontal turns (right = right), vertical moves along the HORIZONTAL heading (drag up = forward)."""
        self.yaw = self._wrap(self.yaw - dx * self.look_sensitivity)
        heading = np.array([math.cos(self.yaw), math.sin(self.yaw), 0.0])
        delta = heading * (-dy) * self.speed * 0.005
        self.position = self.position + delta
        self.pivot = self.pivot + delta
        return delta

    def orbit(self, dx, dy):
        """Alt+LMB: rotate the camera rigidly about the pivot. Distance to the pivot is constant, the pivot stays at the same
        place on screen, drag right turns the view right (the camera swings left around it)."""
        if not self.pivot_valid():
            self.reseed_pivot()
        dyaw = -dx * self.look_sensitivity
        dpitch = -dy * self.look_sensitivity
        new_pitch = max(-MAX_PITCH, min(MAX_PITCH, self.pitch + dpitch))
        dpitch = new_pitch - self.pitch
        offset = self.position - self.pivot
        f = self.forward()
        f = _rodrigues(f, WORLD_UP, dyaw)
        offset = _rodrigues(offset, WORLD_UP, dyaw)
        right = _unit(np.cross(f, WORLD_UP))
        f = _rodrigues(f, right, dpitch)
        offset = _rodrigues(offset, right, dpitch)
        self.yaw = self._wrap(math.atan2(f[1], f[0]))
        self.pitch = max(-MAX_PITCH, min(MAX_PITCH, math.asin(max(-1.0, min(1.0, f[2])))))
        self.position = self.pivot + offset
        return self.pivot_distance()

    def alt_dolly(self, dy):
        """Alt+RMB drag: toward the pivot when dragging up (dy < 0), away when dragging down; the view direction is kept."""
        if not self.pivot_valid():
            self.reseed_pivot()
        offset = self.pivot - self.position
        distance = float(np.linalg.norm(offset))
        if distance < 1e-9:
            offset, distance = self.forward(), self.min_pivot_distance
        new = max(self.min_pivot_distance, distance * math.exp(dy * self.dolly_drag_rate))
        self.position = self.pivot - _unit(offset) * new
        return new

    def frame_bounds(self, center, radius, margin=1.1):
        """Place the camera on its current view axis so the sphere fits the narrower of the two fields of view, make the
        sphere centre the pivot. -> the distance."""
        radius = max(float(radius), 0.05)
        half = min(self.fov, self.vertical_fov) * 0.5
        distance = max(radius / math.sin(half) * margin, radius + self.near * 2.0)
        center = np.array(center, np.float64)
        self.position = center - self.forward() * distance
        self.pivot = center
        return distance

    def look_at(self, point):
        d = np.asarray(point, np.float64) - self.position
        if np.linalg.norm(d) < 1e-9:
            return
        self.yaw = math.atan2(d[1], d[0])
        self.pitch = math.asin(max(-1.0, min(1.0, d[2] / np.linalg.norm(d))))

    # -- bookmarks (Ctrl+n store, n jump) --------------------------------------------------------------------------
    def store_bookmark(self, slot):
        self.bookmarks[int(slot)] = self.state()

    def jump_bookmark(self, slot):
        s = self.bookmarks.get(int(slot))
        if s is None:
            return False
        self.set_state(s)
        return True

    # -- persistence -----------------------------------------------------------------------------------------------------
    def state(self):
        return {"position": [float(x) for x in self.position], "yaw": self.yaw, "pitch": self.pitch, "roll": self.roll,
                "fov": self.fov, "pivot": [float(x) for x in self.pivot], "speed_level": self.speed_level,
                "speed_scalar": self.speed_scalar}

    def set_state(self, s):
        self.position = np.array(s["position"], np.float64)
        self.yaw, self.pitch, self.roll = float(s["yaw"]), float(s["pitch"]), float(s.get("roll", 0.0))
        self.fov = float(s.get("fov", self.fov))
        self.pivot = np.array(s.get("pivot", self.position + self.forward() * 10.0), np.float64)
        self.speed_level = int(s.get("speed_level", self.speed_level))
        self.speed_scalar = float(s.get("speed_scalar", self.speed_scalar))
        self.clamp_speed()

    def apply_camera_state(self, cam, convention="port"):
        """Take the pose of a timeline.CameraState (OpenCE Euler convention: forward/up from vectors3d_from_euler_angles3d).

        convention 'port' (default) is what src/level.c draws: the horizontal angle 2 atan(0.85 tan(fov / 2)) whatever the viewport aspect
        (level.c cutscene_focal = 320 / (0.85 tan(fov / 2)) on the 640 wide reference; OpenCE render_cameras.c:298 at 4:3);
        'opence' keeps OpenCE's vertical angle for the current aspect (CameraState.opence_vertical_fov). At 4:3 they are equal."""
        from . import formats as F
        f, u = F.forward_up(cam.yaw, cam.pitch, cam.roll)
        self.position = np.array(cam.eye, np.float64)
        self.yaw = math.atan2(f[1], f[0])
        self.pitch = max(-MAX_PITCH, min(MAX_PITCH, math.asin(max(-1.0, min(1.0, f[2])))))
        self.roll = 0.0
        _, r0, u0 = self._basis()
        # signed angle (right-hand about forward) from the roll-free up to the camera's up
        self.roll = math.atan2(float(np.dot(np.cross(u0, u), f)), float(np.dot(u0, u)))
        self.fov = cam.opence_horizontal_fov() if convention == "port" else 2.0 * math.atan(
            self.aspect * math.tan(cam.opence_vertical_fov * 0.5))
        self.pivot = self.position + self.forward() * 10.0

    # -- matrices ------------------------------------------------------------------------------------------------------
    def view_matrix(self):
        """World -> eye (float32 4x4, column vectors, OpenGL eye space: +X right, +Y up, -Z forward)."""
        f, r, u = self._basis()
        m = np.eye(4)
        m[0, :3], m[1, :3], m[2, :3] = r, u, -f
        m[:3, 3] = -m[:3, :3] @ self.position
        return m.astype(np.float32)

    def projection_matrix(self, aspect=None, reverse_z=False):
        """Perspective projection (float32). Standard OpenGL clip space (depth -1..1) or, with reverse_z, depth 1 at the near
        plane and 0 at the far plane (needs glClipControl(..., GL_ZERO_TO_ONE), glClearDepth(0), glDepthFunc(GL_GREATER))."""
        aspect = float(aspect or self.aspect)
        n, f = self.near, self.far
        t = 1.0 / math.tan(self.fov * 0.5)           # = 1 / tan(h / 2)
        m = np.zeros((4, 4))
        m[0, 0] = t
        m[1, 1] = t * aspect
        m[3, 2] = -1.0
        if reverse_z:
            m[2, 2] = n / (f - n)
            m[2, 3] = n * f / (f - n)
        else:
            m[2, 2] = -(f + n) / (f - n)
            m[2, 3] = -2.0 * f * n / (f - n)
        return m.astype(np.float32)

    def view_projection(self, aspect=None, reverse_z=False):
        return self.projection_matrix(aspect, reverse_z) @ self.view_matrix()

    def set_viewport(self, width, height):
        self.aspect = float(width) / max(float(height), 1.0)

    def screen_ray(self, x, y, width, height):
        """Pixel (x right, y down, window coordinates) -> (origin, unit direction) in world space."""
        nx = 2.0 * x / float(width) - 1.0
        ny = 1.0 - 2.0 * y / float(height)
        aspect = float(width) / float(height)
        th = math.tan(self.fov * 0.5)
        f, r, u = self._basis()
        d = f + r * (nx * th) + u * (ny * th / aspect)
        return self.position.copy(), _unit(d)

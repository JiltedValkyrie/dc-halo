"""Cutscene camera points are OpenCE (yaw, pitch, roll): camera_scripting.c:288 scripted_camera_set -> vectors3d_from_euler_angles3d ->
matrix4x3_rotation_from_angles (matrix_math.c:656-686). level.c set_camera uses a plain yaw / pitch / roll, so the port looked 25 to 35
degrees too low in the x10 cryo room (the Chief out of frame), at the ceiling in the technicians' booth and into faces in the close-ups.
cinematic_camera_angles converts once at load; the editor keeps reading the raw angles."""
import math
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CAMERAS = ROOT / "assets_build/a10/campaign/cameras.bin"
OPENCE_TANGENT = 0.85   # render_cameras.c:298 render_camera_get_adjusted_field_of_view_tangent: level.c cutscene_focal = 320 / (0.85 tan(fov / 2))


def tan_h(fov):
    """The horizontal half tangent a cutscene camera point of this fov is drawn with (OpenCE at 4:3, the port since cutscene_focal)."""
    return OPENCE_TANGENT * math.tan(fov * 0.5)


def compiler():
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc and os.name == "nt" and Path("C:/msys64/mingw64/bin/gcc.exe").exists():
        cc = "C:/msys64/mingw64/bin/gcc.exe"
    return cc


def read_points():
    data = CAMERAS.read_bytes()
    count = struct.unpack_from("<I", data, 4)[0]
    out = {}
    for i in range(count):
        row = struct.unpack_from("<32s7f", data, 8 + i * 60)
        out[row[0].rstrip(b"\0").decode()] = row[1:]
    return out


def opence_axes(yaw, pitch, roll):
    cy, sy, cp, sp, cr, sr = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch), math.cos(roll), math.sin(roll)
    f = (cy * cp, sy * cr - cy * sp * sr, cy * sp * cr + sy * sr)
    u = (-sp, -cp * sr, cp * cr)
    left = (-sy * cp, sy * sp * sr + cy * cr, cy * sr - sy * sp * cr)
    return f, u, tuple(-c for c in left)   # right = -left


def port_axes(yaw, pitch, roll):
    cy, sy, cp, sp = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch)
    f = (cp * cy, cp * sy, sp)
    r0 = (sy, -cy, 0.0)
    u0 = (-sp * cy, -sp * sy, cp)
    cr, sr = math.cos(roll), math.sin(roll)
    r = tuple(r0[k] * cr + u0[k] * sr for k in range(3))
    u = tuple(u0[k] * cr - r0[k] * sr for k in range(3))
    return f, u, r


def project(axes, eye, target, fov=1.2217304706573486):
    f, u, r = axes
    d = tuple(target[k] - eye[k] for k in range(3))
    z = sum(d[k] * f[k] for k in range(3))
    if z <= 0:
        return None
    x = sum(d[k] * r[k] for k in range(3)) / (z * tan_h(fov))
    y = sum(d[k] * u[k] for k in range(3)) / (z * tan_h(fov) * 0.75)
    return x, y


class ConversionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = compiler()
        if not cc:
            raise unittest.SkipTest("host C compiler missing")
        cls.temp = tempfile.TemporaryDirectory()
        cls.binary = Path(cls.temp.name) / "camera_angles.exe"
        env = os.environ.copy()
        env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Ithird_party/SH4DER-PVR/third_party/sh4zam/include",
                        "-Dmemalign(a,n)=malloc(n)", "tests/camera_angles_test.c", "src/cinematic.c", "src/map.c", "-lm", "-o", str(cls.binary)],
                       cwd=ROOT, env=env, check=True)
        cls.env = env

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def test_converted_angles_give_opences_forward_and_up(self):
        out = subprocess.run([str(self.binary)], cwd=ROOT, env=self.env, check=True, capture_output=True, text=True).stdout
        self.assertIn("camera angles ok", out)

    def test_every_real_a10_camera_point(self):
        if not CAMERAS.exists():
            self.skipTest("a10 cameras.bin not built")
        out = subprocess.run([str(self.binary), str(CAMERAS)], cwd=ROOT, env=self.env, check=True, capture_output=True, text=True).stdout
        self.assertIn("292 points", out)


FOCAL_HARNESS = r'''
#include <math.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>
@FUNC@
int main(void) {
    static const float fovs[] = {0.35f, 0.9f, 1.2217305f, 1.6f, 2.4f};
    for (unsigned i = 0; i < sizeof(fovs) / sizeof(fovs[0]); ++i) {
        float focal = cutscene_focal(fovs[i]);
        /* level.c set_camera: frustum_x = 320 / (focal * xsq), frustum_y = 240 / focal (xsq 1 at 4:3) */
        printf("%.7f %.7f %.7f\n", fovs[i], 320.0f / focal, 240.0f / focal);
    }
    return 0;
}
'''


class CutsceneFocalTests(unittest.TestCase):
    """OpenCE main.c:1170-1174 + render_cameras.c:298-302 / :1165-1170: at 4:3 a camera point of fov f is drawn with the horizontal half tangent
    0.85 tan(f / 2) and the vertical 0.75 of it. level.c cutscene_focal must give exactly that frustum, and be what the cutscene and the in-level
    scripted camera use (the player's own view keeps BASE_HALF_FOV)."""
    def level(self):
        return (ROOT / "src/level.c").read_text(encoding="utf-8")

    def function(self, source, head):
        start = source.index(head)
        depth, i = 0, source.index("{", start)
        while True:
            depth += {"{": 1, "}": -1}.get(source[i], 0)
            i += 1
            if depth == 0:
                return source[start:i]

    def test_wiring(self):
        src = self.level()
        self.assertIn("#define OPENCE_FOV_TANGENT_SCALE 0.85f", src)
        scene = self.function(src, "static int play_campaign_scene(")
        self.assertIn("focal=cutscene_focal(fov);", scene)
        render = self.function(src, "static void render(void) {")
        self.assertIn("focal=cutscene_focal(scam.cur[6]);", render)
        self.assertIn("shz_sincosf(gameplay_half_fov())", render)   # the seated chase camera keeps the player's field (gameplay_half_fov: BASE_HALF_FOV, or the campaign slider)
        self.assertEqual(src.count("cutscene_focal("), 3)   # the definition and the two cutscene cameras, nothing else

    def test_frustum_is_opences(self):
        cc = compiler()
        if not cc:
            self.skipTest("host C compiler missing")
        with tempfile.TemporaryDirectory() as tmp:
            source, exe = Path(tmp) / "focal.c", Path(tmp) / "focal.exe"
            func = "#define OPENCE_FOV_TANGENT_SCALE 0.85f\n" + self.function(self.level(), "static float cutscene_focal(float fov) {")
            source.write_text(FOCAL_HARNESS.replace("@FUNC@", func), encoding="utf-8")
            env = os.environ.copy()
            env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Ithird_party/SH4DER-PVR/third_party/sh4zam/include", str(source), "-lm", "-o", str(exe)],
                           cwd=ROOT, env=env, check=True)
            out = subprocess.run([str(exe)], env=env, check=True, capture_output=True, text=True).stdout
        for line in out.split("\n"):
            if not line.strip():
                continue
            fov, fx, fy = map(float, line.split())
            want = 0.85 * math.tan(fov * 0.5)
            self.assertAlmostEqual(fx / want, 1.0, delta=2e-3)
            self.assertAlmostEqual(fy / (0.75 * want), 1.0, delta=2e-3)
            vertical = 2.0 * math.atan(fy)                          # main.c:1172: 2 atan(0.75 * adjusted tangent)
            self.assertAlmostEqual(vertical, 2.0 * math.atan(0.75 * 0.85 * math.tan(fov * 0.5)), delta=2e-3)


class RealShotTests(unittest.TestCase):
    """The shots the user could not see, projected through OpenCE's orientation with the port's frustum: the target must be inside |x|, |y| <= 1.
    Target positions are the investigation's estimates (the Chief is attached to x10_tube, so his head is at about z 0.45 in the tube; the
    technicians' heads from the clip FK), not animated node positions."""
    def setUp(self):
        if not CAMERAS.exists():
            self.skipTest("a10 cameras.bin not built")
        self.points = read_points()

    def frame(self, name, target):
        p = self.points[name]
        return (project(opence_axes(p[3], p[4], p[5]), p[:3], target, p[6]), project(port_axes(p[3], p[4], p[5]), p[:3], target, p[6]))

    def test_the_cryo_shots_frame_the_chief(self):
        for name in ("tube_1a", "tube_1b"):
            right, wrong = self.frame(name, (-56.35, 0.4, 0.45))
            self.assertIsNotNone(right, name)
            self.assertLessEqual(abs(right[0]), 1.0, name)
            self.assertLessEqual(abs(right[1]), 1.0, name)
            self.assertTrue(wrong is None or abs(wrong[1]) > 0.4, f"{name}: the old reading put the Chief at {wrong}")

    def test_the_technician_booth_shot_sees_the_technicians(self):
        right, wrong = self.frame("booth_hi_2", (-51.45, -0.2, 1.83))
        self.assertTrue(abs(right[0]) <= 1.0 and abs(right[1]) <= 1.0, right)
        self.assertTrue(wrong is None or abs(wrong[1]) > 3.0, wrong)   # -8: it looked at the ceiling

    def test_the_tutorial_exit_shots_see_the_chief(self):
        for name, chest in (("tutorial_action_1", (-55.43, 0.80, 0.35)), ("tutorial_action_2", (-55.43, 0.80, 0.35))):
            right, wrong = self.frame(name, chest)
            self.assertIsNotNone(right, name)
            self.assertLessEqual(abs(right[1]), 1.0, name)
            self.assertTrue(wrong is None or abs(wrong[1]) > abs(right[1]), name)


if __name__ == "__main__":
    unittest.main()

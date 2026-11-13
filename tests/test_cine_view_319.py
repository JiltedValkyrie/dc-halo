"""#319 CINE VIEW (Junior's calibration of the map editor's tris overlay): one PARITYTEST serial row per CAMERA event of a baked scene, the game's own
frame_triangles / frame_vertices of the first frame drawn with that camera. level.c cine_view_note (play_campaign_scene, before render) and cine_view_frame
(frame_counters_reset, before the counts are cleared), both SERIAL_VERBOSE only: a release image carries 0 B. Run from tests/."""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which("gcc") or shutil.which("cc")


def level():
    return (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")


HARNESS = r"""
#include <stdint.h>
#include <stdio.h>
typedef struct { float elapsed; uint32_t camera_serial; } cinematic_frame_t;
static uint32_t frame_triangles, frame_vertices;
%s
/* play_campaign_scene's order: the scene step (cine_view_note), then render(): frame_counters_reset (cine_view_frame), then the draw counts */
static void frame(float tick, uint32_t serial, uint32_t tris) {
    cinematic_frame_t f = { tick / 30.0f, serial };
    cine_view_note(&f);
    cine_view_frame(); frame_triangles = frame_vertices = 0;
    frame_triangles = tris; frame_vertices = tris + 2;
}
int main(void) {
    frame(0, 0, 5);      /* no camera yet: no row */
    frame(1, 1, 100);    /* camera 1 at tick 1: its first frame draws 100 */
    frame(2, 1, 110);
    frame(3, 2, 200);    /* camera 2 */
    frame(4, 3, 300);    /* camera 3 on the next frame: both rows */
    frame(5, 3, 310);
    frame(0, 1, 400);    /* a new scene: tick back, serial 1 again */
    frame(1, 1, 410);
    return 0;
}
"""


class CineViewTests(unittest.TestCase):
    def body(self):
        src = level()
        start = src.index("static uint32_t cine_view_serial;")
        return src, src[start:src.index("#endif", start)]

    @unittest.skipUnless(CC, "no C compiler")
    def test_one_row_per_camera_with_its_first_frame(self):
        _, body = self.body()
        with tempfile.TemporaryDirectory() as t:
            c = Path(t) / "cv.c"
            c.write_text(HARNESS % body, encoding="utf-8")
            exe = Path(t) / "cv.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout
        self.assertEqual(out.splitlines(), ["CINE VIEW tick 1 Tris 100 Verts 102", "CINE VIEW tick 3 Tris 200 Verts 202",
                                            "CINE VIEW tick 4 Tris 300 Verts 302", "CINE VIEW tick 0 Tris 400 Verts 402"])

    def test_release_images_carry_none_of_it(self):
        src, _ = self.body()
        for needle in ("static uint32_t cine_view_serial;", "    cine_view_frame();   /* #319", "        cine_view_note(frame);   /* #319"):
            at = src.index(needle)
            opened = src.rfind("#if SERIAL_VERBOSE", 0, at)
            self.assertGreater(opened, src.rfind("#endif", 0, at), needle)   # inside an open SERIAL_VERBOSE block
        self.assertEqual(len(re.findall(r"CINE VIEW tick", src)), 1)


if __name__ == "__main__":
    unittest.main()

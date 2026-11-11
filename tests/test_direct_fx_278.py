"""#278 KOS direct-render prototype (Lead's GO 2026-11-11): draw_fx's particle cards (up to 256 a frame, 4 vertices each) can write their vertices straight into the
store queue (pvr_dr_target / pvr_dr_commit) instead of pvr_prim. A dev-image-only DEBUG > TOOLS DIRECT RENDER row, OFF / ON, never saved; a release image keeps
pvr_prim (today's path). The FX row of the frame profile gives the ms OFF vs ON. Source pins: level.c cannot be built on the host."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(p):
    return (ROOT / p).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


LEVEL = read("src/level.c")


def body(head):
    i = LEVEL.index(head)
    return LEVEL[i:LEVEL.index("\n}\n", i)]


class DirectFx(unittest.TestCase):
    def test_draw_fx_both_paths(self):
        fx = body("static void draw_fx(void) {")
        self.assertIn("if (fx_direct) {", fx)
        self.assertIn("pvr_vertex_t *d = pvr_dr_target();", fx)
        self.assertIn("pvr_dr_commit(d);", fx)
        self.assertIn("} else\n                pvr_prim(&v, sizeof(v));", fx)   # OFF: today's path
        self.assertIn("pvr_prim(hdr, sizeof(*hdr));", fx)   # the header stays pvr_prim

    def test_dev_image_only_never_saved(self):
        self.assertIn("fx_direct = video && menu_dev_image && !mp_mode && video->direct_fx;", LEVEL)
        self.assertIn("uint8_t direct_fx;", read("src/menu.h"))
        menu_c = read("src/menu.c")
        self.assertIn("m->video.direct_fx = menu_dev_image && m->video.direct_fx != 0;", menu_c)   # a release image: OFF
        self.assertIn("VROW_TOOL_LOOK_DIAG, VROW_TOOL_DIRECT_FX },", menu_c)
        self.assertNotIn("direct_fx", read("src/settings.c"))   # never saved
        note = "Particle draw path, for a speed test. Same picture. Not saved."
        self.assertIn(note, read("src/menu_draw.c"))
        self.assertLessEqual(len(note), 100)


if __name__ == "__main__":
    unittest.main()

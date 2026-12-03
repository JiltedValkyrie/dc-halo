"""F-MP-CAM-SKY and F-MP-TEX-READ: source pins. The behaviour was seen on a hidden Flycast pair; these keep its shape.

A camera in no leaf keeps its sky in a match. A guest's first SNAP without a body is no death. A lost read is its own failure, not "no VRAM":
it never shrinks the world and is asked again, a bounded number of times, whatever VRAM says. All of it inside DCE_MULTIPLAYER: the campaign text stays as it was.
"""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf8", errors="surrogateescape")


def body(start, length=6000):
    at = LEVEL.index(start)
    return LEVEL[at:at + length]


class CameraSky(unittest.TestCase):
    def test_no_leaf_keeps_the_last_cluster_in_a_match(self):
        text = body("    int sky_cluster = cluster_at(cam);\n", 700)
        self.assertRegex(text, r"#if DCE_MULTIPLAYER[\s\S]*if \(mp_mode && sky_cluster < 0\) sky_cluster = vis_home_f;[\s\S]*#endif[\s\S]*sky_index = sky_cluster >= 0")

    def test_first_snap_without_a_body_is_not_a_death(self):
        text = body("    } else if (!r->online.guest_valid) {\n", 500)
        first = text.index("gameplay.player.dead = 1;")
        died = text.index("player_died(gameplay.player_pos);")
        self.assertIn("} else if (!gameplay.player.dead) {", text[first:died])


class LostRead(unittest.TestCase):
    def test_failure_named_in_the_upload(self):
        text = body("static pvr_ptr_t upload_texture(const pak_texture *e) {", 3600)   # #405 PAL8 palette block moved the line past 1500 chars; the upload-once and 16 bit skull blocks (5db13719) past 2500
        self.assertIn("upload_result = read_ok ? UPLOAD_NO_VRAM : UPLOAD_NO_READ;", text)

    def test_lost_read_skips_the_fit_ladder(self):
        text = body("        PROFILE_JOB(FP_UPLOAD, t->mem = upload_texture(&entries[entry]));", 1800)
        gate = text.index("if (t->mem || upload_result == UPLOAD_NO_VRAM) {")
        self.assertLess(gate, text.index("fit_room("))
        self.assertLess(text.index("fit_shrink_one()"), text.index("#if DCE_MULTIPLAYER\n        }\n#endif"))

    def test_retry_is_bounded_and_timed(self):
        text = body("static gpu_texture *texture_for_scope(int entry, int scope) {", 3000)
        self.assertRegex(text, r"t->read_fails < TEX_READ_TRIES && \(uint32_t\)timer_ms_gettime64\(\) - t->fail_free < UINT32_C\(0x80000000\)")
        self.assertRegex(LEVEL, r"#define TEX_READ_TRIES \d+u")

    def test_no_struct_growth_from_the_counter(self):
        end = LEVEL.index("} gpu_texture;")
        text = LEVEL[LEVEL.rfind("typedef struct {", 0, end):]
        text = text[:text.index("} gpu_texture;")]
        self.assertRegex(text, r"uint16_t hslot;[^\n]*\n#if DCE_MULTIPLAYER\n    uint8_t read_fails;")
        self.assertTrue(re.search(r"uint32_t fail_free;", text))

    def test_console_row_only_in_test_images(self):
        at = LEVEL.index("static void mp_tex_row(void) {")
        before = LEVEL.rfind("#if", 0, at)
        self.assertTrue(LEVEL[before:].startswith("#if defined(MP_UPLOAD_LOG) && MP_UPLOAD_LOG"))


if __name__ == "__main__":
    unittest.main()

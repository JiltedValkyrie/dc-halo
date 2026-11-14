"""#352: the SH4DER rays' sun share. The sun's occlusion read where draw_sun traces it, a no-collision cutscene's blocked test where draw_sun uses that,
and 0 where nothing is traced (gallery, fly mode, no collision outside a cutscene): never a full 1.0 through the walls. Multiplayer maps (MAP_MP_FIRST and on)
and skies without an OpenCE lens have no sun row (sun_glow.c suns, SUN_GLOW_UNFLARED_ROWS 0), so no rays there at all."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


def body(text, head):
    at = text[text.index(head):]
    return at[:at.index("\n}\n")]


class SunShare(unittest.TestCase):
    def setUp(self):
        self.level = read("src/level.c")

    def test_fx_share_has_no_full_fallback(self):
        hook = body(self.level, "static void sh4der_fx_hook(void) {")
        self.assertIn("share = occl ? (float)sun_occ.visibility * (1.0f / 255.0f) : sun_cine_here(occl) ? cine_sun_vis : 0.0f;", hook)
        self.assertNotRegex(hook, r"share = [^;]*: 1\.0f;")

    def test_draw_sun_and_fx_share_one_cutscene_gate(self):
        self.assertIn("const int cine = sun_cine_here(occl);", body(self.level, "static void draw_sun(void) {"))
        gate = body(self.level, "static int sun_cine_here(int occl) {")
        self.assertIn("int cine = !occl && sun_flare_tag(map_current()) && (cinema_mode || cinematic_on) && !gallery_on;", gate)
        self.assertIn("if (cine && map_current() == 9u && cinematic_x70_cockpit()) cine = 0;", gate)

    def test_no_sun_row_past_the_campaign_maps(self):
        self.assertIn("#define SUN_GLOW_UNFLARED_ROWS 0", read("src/sun_glow.h"))
        count = int(re.search(r"#define MAP_COUNT (\d+)", read("src/map.h")).group(1))
        self.assertIn("#define MAP_MP_FIRST MAP_COUNT", read("src/map_mp.h"))
        table = read("src/sun_glow.c")
        table = table[table.index("static const sun_glow_light_t suns[] = {"):]
        table = table[:table.index("};")]
        maps = [int(m) for m in re.findall(r"^\s*\{\s*(\d+),", table, re.M)]
        self.assertTrue(maps)
        self.assertLess(max(maps), count)


if __name__ == "__main__":
    unittest.main()

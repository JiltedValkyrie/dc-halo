"""#152 (her b8, d40 x70; her scope: every sky with this nebula; Gouache's board A): a halo on the galaxy core and a thin streak along the band, a quarter of the band each
side, no ghosts (DEPARTURE F-NEBULA-FLARE, level.c draw_nebula_flare). Every sky model with sky\sky_x10\shaders\galaxy: sky_x10 (a10 sky 1, d40 sky 4, carousel) and
sky\space\space (a10 sky 0, boardingaction), the same band turned +90 degrees. Corners are unit world directions baked from sky_x10's galaxy region."""
import math
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"


def table(src, name, rows):
    i = src.index("static const float %s[%d][3] = {" % (name, rows))
    body = src[i:src.index("};", i)]
    nums = [float(x) for x in re.findall(r"-?\d+\.\d+(?=f)", body)]
    return [nums[k:k + 3] for k in range(0, len(nums), 3)]


def angle(a, b):
    la, lb = math.sqrt(sum(x * x for x in a)), math.sqrt(sum(x * x for x in b))
    return math.degrees(math.acos(max(-1.0, min(1.0, sum(x * y for x, y in zip(a, b)) / (la * lb)))))


class NebulaFlare(unittest.TestCase):
    def setUp(self):
        self.level = (SRC / "level.c").read_text(encoding="utf-8")

    def test_only_the_galaxy_skies(self):
        i = self.level.index("static void draw_nebula_flare(void) {")
        body = self.level[i:i + 1600]
        rows = self.level[self.level.index("nebula_skies[] = {"):self.level.index("static int nebula_sky(void) {")]
        self.assertEqual(re.findall(r'\{ "(\w+)", (\d), (\d), (\d+) \}', rows),
                         [("a10", "0", "1", "13"), ("a10", "1", "0", "13"), ("d40", "4", "0", "20"), ("boardingaction", "0", "1", "13"), ("carousel", "0", "0", "14")])
        self.assertIn("const char *folder = map_root() + 4;", self.level)   # "/cd/<folder>": the same in the campaign and the MP ELF
        self.assertIn("const int row = gallery_on ? -1 : nebula_sky();", body)
        self.assertIn("turn ? shz_vec3_init(-s[1], s[0], s[2]) : shz_vec3_init(s[0], s[1], s[2])", body)   # sky\space\space = sky_x10 turned +90 (draw_space_planets)
        self.assertIn("SUN_GLOW_DEPTH", body)   # depth tested at the corona's depth: the world, the planets and the ships cover it
        self.assertIn("c.depth.comparison = PVR_DEPTHCMP_GEQUAL;", self.level[self.level.index("static int nebula_ready(int row) {"):i])
        main = self.level.index("    draw_space_detail();\n    draw_nebula_flare();\n    draw_sun();")
        self.assertGreater(main, i)
        self.assertNotIn("#if !DCE_MULTIPLAYER", self.level[self.level.index("nebula_skies[] = {") - 400:i])   # MP skies are in scope

    def test_flare_tags_are_flares_generic(self):   # the baked bitmaps.json of each folder, when present
        rows = {("a10", 13), ("d40", 20), ("boardingaction", 13), ("carousel", 14)}
        import json
        for folder, tag in rows:
            j = ROOT / "assets_build" / folder / "bitmaps.json"
            if not j.exists():
                continue
            names = {r["tag"]: r["name"] for r in json.loads(j.read_text(encoding="utf-8"))}
            self.assertTrue(names.get(tag, "").endswith("flares_generic"), (folder, tag, names.get(tag)))

    def test_header_rebuilds_on_a_moved_texture(self):   # F-FLARE-HEADERS
        i = self.level.index("static int nebula_ready(int row) {")
        self.assertIn("textures[nebula_entry].mem == nebula_mem && entries[nebula_entry].side == nebula_side", self.level[i:i + 400])   # a re-upload at the same address
        self.assertIn("find_entry(nebula_skies[row].tag, 0)", self.level[i:i + 900])
        self.assertIn("c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;", self.level[i:i + 1600])   # flares_generic: VQ with mips
        self.assertIn("nebula_mem = t->mem; nebula_side = e->side;", self.level[i:i + 1700])

    def test_half_strength(self):
        self.assertIn("#define NEBULA_HALO_ARGB 0x80c0dfffu", self.level)
        self.assertIn("#define NEBULA_STREAK_ARGB 0x80c0dfffu", self.level)

    def test_baked_corners(self):
        halo, streak = table(self.level, "nebula_halo", 4), table(self.level, "nebula_streak", 6)
        core = [(streak[2][k] + streak[3][k]) * 0.5 for k in range(3)]
        centre = [sum(p[k] for p in halo) / 4 for k in range(3)]
        self.assertLess(angle(core, centre), 0.5)   # the streak passes through the halo's centre
        a = [(streak[0][k] + streak[1][k]) * 0.5 for k in range(3)]
        b = [(streak[4][k] + streak[5][k]) * 0.5 for k in range(3)]
        self.assertAlmostEqual(angle(a, core), 36.0, delta=1.0)   # a quarter of the 143 degree band each side
        self.assertAlmostEqual(angle(core, b), 36.0, delta=1.0)
        self.assertLess(angle(streak[2], streak[3]), 1.0)   # thin
        self.assertAlmostEqual(angle(halo[0], halo[3]), 2 * math.degrees(math.atan(0.08 * math.sqrt(2))), delta=1.0)
        for p in halo + streak:
            self.assertAlmostEqual(math.sqrt(sum(x * x for x in p)), 1.0, delta=0.01)

    def test_streak_follows_the_band_not_the_screen(self):
        """Gouache's rule: the streak lies along the galaxy band (it turns with the sky), never the screen horizontal. Its ends are the band's own points (sky_x10
        galaxy region at v 0.465, u 0.224 and 0.724: scratch bake), and every corner goes through the camera rotation and the sky's turn, as the halo does."""
        streak = table(self.level, "nebula_streak", 6)
        a = [(streak[0][k] + streak[1][k]) * 0.5 for k in range(3)]
        b = [(streak[4][k] + streak[5][k]) * 0.5 for k in range(3)]
        self.assertLess(angle(a, (0.13069, -0.92950, 0.34490)), 0.5)
        self.assertLess(angle(b, (-0.87204, -0.31189, 0.37720)), 0.5)
        i = self.level.index("static void draw_nebula_flare(void) {")
        body = self.level[i:self.level.index("\n}\n", i)]
        self.assertIn("const float *s = pass ? nebula_streak[i] : nebula_halo[i];", body)   # one path for both: world corners, camera axes, sky turn
        for screen in ("scr_mid", "rscale", "focal", "640", "480"):
            self.assertNotIn(screen, body)   # nothing laid out in screen space


if __name__ == "__main__":
    unittest.main()

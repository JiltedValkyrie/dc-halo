"""#364 (the skip census, 2026-11-14): the screen filter in play. hs cinematic_screen_effect_start / _stop / _set_filter / _set_filter_desaturation_tint of a gameplay
script (OpenCE rasterizer/rasterizer_cinematics.c :193, :463, :246, :402; drawn while the script has control, :286-385) were an "Omitted staging" note: drawn in a baked
scene only. Now they are CAMP_SCREEN aux CAMP_SCREEN_FX | op << 8 (src/campaign.h); src/cinematic.c keeps play's state on the game tick (a scene's end hands its state
over, OpenCE's one game state global) and src/level.c draws the same one additive quad under the HUD. The convolution stays a note (F-X1-CONVOLUTION).
Real maps: a10 tutorial_setup (the wake-up: white, 1 -> 0 over 5 s), a50 mission_gravity_room (purple, 1 -> 0 over 1 s), a30 mission_a30 (start only: nothing drawn)."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))
import campaign_maps  # noqa: E402
import convert_campaign as cc  # noqa: E402
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import test_vehicle_scripts as tvs   # noqa: E402
else:
    tvs = None

INVENTORY = {"globals": [], "trigger volumes": [], "scripts": [], "command lists": [], "object names": [], "vehicles": [], "vehicle palette": []}
FX = cc.SCREEN_FX


def screen(c):
    return [(r[2], r[3], r[4]) for r in c.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["screen"]]


@unittest.skipUnless(INVADER, invader_defs.REASON)
class Compile(unittest.TestCase):
    def compiler(self, *statements):
        nodes, data = tvs.hs_nodes(*statements)
        c = cc.Compiler(INVENTORY, {"nodes": nodes, "expressions": []}, strict=False)
        c.owner = "t"
        for d in data: c.statement(d)
        return c

    def test_the_four_calls(self):
        c = self.compiler(["cinematic_screen_effect_start", True], ["cinematic_screen_effect_set_filter_desaturation_tint", 0.8, 0.0, 1.0],
                          ["cinematic_screen_effect_set_filter", 1.0, 0.0, 1.0, 0.0, True, 5.0], ["cinematic_screen_effect_stop"])
        self.assertEqual(screen(c), [(1, FX, 0.0), (204 << 16 | 255, FX | 3 << 8, 0.0), (255 | 255 << 16, FX | 2 << 8, 5.0), (0, FX | 1 << 8, 0.0)])
        self.assertEqual([], c.audit)

    def test_out_of_range_and_the_convolution_stay_notes(self):
        c = self.compiler(["cinematic_screen_effect_set_filter", 2.0, 0.0, 1.0, 0.0, True, 1.0], ["cinematic_screen_effect_set_convolution", 1, 2, 0.0, 10.0, 1.0])
        self.assertEqual(screen(c), [])
        self.assertEqual(2, len(c.audit))

    def test_the_runtime_numbers(self):
        self.assertEqual(6, FX)   # src/campaign.h CAMP_SCREEN_FX, after CAMP_SCREEN_FLASH 5
        h = (ROOT / "src/campaign.h").read_text(encoding="utf-8")
        self.assertIn("CAMP_SCREEN_FLASH,", h)
        self.assertIn("CAMP_SCREEN_FX };", h)
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("if (cinematic_play_screen_fx_frame(gameplay.tick, &light, &desat, tint)) screen_fx_draw(light, desat, tint);", level)
        self.assertIn("cinematic_play_screen_fx_reset();   /* #364 ADAPT", level)
        self.assertLess(level.index("cinematic_play_screen_fx_frame(gameplay.tick"), level.index("    hud_game_frame(&f);"))   # under the HUD


@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealMaps(unittest.TestCase):
    def package(self, name):
        d = ROOT / "assets_build" / name
        if not (d / "campaign/inventory.json").is_file(): self.skipTest(f"assets_build/{name} not built")
        report = {}
        cc.package(d, None, campaign_maps.load(name), dry_run=True, report=report)
        return report["compiler"]

    def fx(self, comp):
        return [(r[2], r[3], round(r[4], 3)) for r in comp.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["screen"] and r[3] & 0xff == FX]

    def notes(self, comp):
        return sorted({a["operation"] for a in comp.audit if str(a.get("operation")).startswith("cinematic_screen_effect")})

    def test_a50_gravity_room(self):
        comp = self.package("a50")
        self.assertEqual(self.fx(comp), [(204 << 16 | 255, FX | 3 << 8, 0.0), (255 | 255 << 16, FX | 2 << 8, 1.0), (0, FX | 1 << 8, 0.0)])
        self.assertEqual(self.notes(comp), ["cinematic_screen_effect_set_convolution"])

    def test_a30_start_only(self):
        comp = self.package("a30")
        self.assertEqual(self.fx(comp), [(1, FX, 0.0)])

    def test_a10_wake_up(self):
        comp = self.package("a10")
        self.assertEqual(self.fx(comp), [(1, FX, 0.0), (0xffffff, FX | 3 << 8, 0.0), (255 | 255 << 16, FX | 2 << 8, 5.0), (0, FX | 1 << 8, 0.0)])


@unittest.skipUnless(INVADER, invader_defs.REASON)
class HeaderCompiled(unittest.TestCase):
    LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")

    def test_baked_scene_compiles_screen_fx_header(self):
        """#439: the x10 bridge filter (1:51.1) drew with a zeroed screen_fx_header on the real DC (TA parameter type 0 = end of list: hard lock); every path that draws a scene frame compiles it."""
        scene = self.LEVEL[self.LEVEL.index("static int play_campaign_scene("):]
        self.assertIn("pvr_poly_compile(&screen_fx_header,&ctx)", scene)
        self.assertIn("ctx.blend.src=PVR_BLEND_ONE;ctx.blend.dst=PVR_BLEND_ONE;pvr_poly_compile(&screen_fx_header,&ctx)", scene)


if __name__ == "__main__":
    unittest.main()

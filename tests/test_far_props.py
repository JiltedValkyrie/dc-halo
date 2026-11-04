"""FAR PROPS (VIDEO > WORLD, user 2026-10-29, default ON in all four presets): the XFAR far-far trees and rocks are optional in the campaign; OUTPOST / FIREFIGHT always run XFAR
(user ruling 2026-10-28). Source pins for the gate and the stored bit."""
import unittest
from pathlib import Path

SRC = Path(__file__).resolve().parents[1] / "src"


def read(name):
    return (SRC / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


LEVEL = read("level.c")


def body(sig):
    start = LEVEL.index(sig)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class FarPropsTests(unittest.TestCase):
    def test_option_gate(self):
        apply = body("static void video_apply_options(const video_t *video) {")
        # firefight_mode keeps XFAR on whatever the option says; the campaign follows it
        self.assertIn("far_props_on = firefight_mode || (video && video->far_props);", apply)

    def test_nothing_loads_when_off(self):
        for sig in ("static void xfar_load_meshes(void) {", "static void xfar_load_cross_quads(void) {"):
            self.assertIn("if (!far_props_on ||", body(sig))

    def test_xfar_on_requires_it(self):
        rule = body("static int xfar_on(")
        self.assertIn("return far_props_on && (mesh || card)", rule)
        self.assertIn("far_props_on && m->xfar_self", LEVEL)   # the light props' own-mesh reach too

    def test_stored_bit_and_default(self):
        settings = read("settings.c")
        self.assertIn("(m->video.far_props != 0) << 1", settings)
        self.assertIn("m->video.far_props = version >= 40 ? (data[VIDEO_MORE_AT + 15] >> 1) & 1 : 1;", settings)
        self.assertIn("#define VERSION 43", settings)   # v40 (user 2026-10-29): a v39 save, written when every preset was OFF, loads ON once
        menu = read("menu.c")
        self.assertIn("VROW_OBJECT_DISTANCE, VROW_FAR_PROPS", menu)
        self.assertIn("v->far_props == p->far_props", menu)
        self.assertIn("case VROW_FAR_PROPS: m->video.far_props ^= 1; break;", menu)

    def test_menu_note_says_outpost(self):
        draw = read("menu_draw.c")
        self.assertIn('*label = "FAR PROPS"', draw)
        self.assertIn("Trees and rocks stay to 152 m.", draw)   # pass 2 wording (Gouache / Scholar 11-03); OUTPOST / FIREFIGHT always show them: the guide row says so (test_docs below)

    def test_docs_say_on_in_every_preset(self):
        docs = Path(__file__).resolve().parents[1] / "docs"
        controls = (docs / "CONTROLS.md").read_text(encoding="utf-8")
        self.assertIn("| Far props | ON | ON | ON | ON |", controls)
        self.assertNotIn("| Far props | OFF |", controls)
        self.assertIn("ON (default, new installs) / OFF", controls)
        self.assertIn("only a v40 save is read, a v39 or older save takes the default ON", controls)


if __name__ == "__main__":
    unittest.main()

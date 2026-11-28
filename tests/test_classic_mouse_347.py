"""#347 CLASSIC + MOUSE (b8, her order 2026-11-14): the pad is the left hand, the mouse the right, mapping A (OpenCE's mouse buttons, port/linux/README.md "Controls"), no silent scheme switch,
flashlight on the D-pad up only, side button melee; plus the VBL accumulator and the wheel's one switch per scroll. The numbers and the mapping are host tested in tests/controls_test.c
(test_classic_mouse, test_wheel_step), the save in tests/settings_test.c, the REMAP lock in tests/menu_test.c; these pins keep the wiring (controls_dc.c, level.c, menu, docs) together."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


class ClassicMouse(unittest.TestCase):
    def test_the_vbl_handler_adds_the_mouse_up(self):
        c = read("src/controls_dc.c")
        self.assertIn("vblank_handler_add(mouse_vbl, NULL)", c)
        self.assertEqual(c.count("vblank_handler_add("), 1)   # once, hooked on the first mouse poll
        self.assertIn("mouse_acc.dx += ms->dx; mouse_acc.dy += ms->dy; mouse_acc.dz += ms->dz;", c)
        self.assertIn("mouse_acc.buttons |= (uint8_t)ms->buttons;", c)
        self.assertIn("const irq_mask_t old = irq_disable();", c[c.index("static void mouse_take("):])   # the take swaps the sums with interrupts off
        self.assertNotIn("dt * 60.0f", c)   # the old guess (the last delta times the frames) is gone
        self.assertIn("mouse_taken.wheel = controls_wheel_step(&mouse_taken.step, -dz, dt);", c)   # a scroll toward the user is positive on the bus

    def test_two_polls_in_one_frame_see_the_same_movement(self):
        c = read("src/controls_dc.c")
        take = c[c.index("static void mouse_take("):]
        take = take[:take.index("\n}\n")]
        self.assertIn("if (mouse_acc.seq != mouse_taken.seen) {", take)   # a new VBL: take and zero; else the cached result (the gallery's menu poll then its own)
        self.assertIn("in->mouse_dx = mouse_taken.dx;", take)

    def test_level_uses_the_effective_scheme_and_the_overlay(self):
        lv = read("src/level.c")
        self.assertIn("const int scheme_eff=controls_scheme_effective(ctl->scheme,&cin);", lv)
        self.assertIn("controls_eval(scheme_map,controls_overlay_map(ctl->scheme,&cin),&cin,&cstate,dt,&co)", lv)
        self.assertIn("scheme_eff==SCHEME_KEY_MOUSE || scheme_eff==SCHEME_CLASSIC_MOUSE;", lv)
        self.assertNotIn("ctl->scheme==SCHEME_KEY_MOUSE?controls_key_mouse_pad_map()", lv)

    def test_the_save_does_not_grow_and_the_table_does_not_move(self):
        s = read("src/settings.c")
        self.assertNotRegex(s, r"CONTROLS_SCHEMES[^_]")   # every loop of the HALOCFG table is the legacy four
        self.assertIn("#define BINDINGS_END (16 + CONTROLS_SCHEMES_LEGACY * ACT_SAVED", s)
        h = read("src/settings.h")
        self.assertIn("#define SETTINGS_SIZE 371", h)   # one VMU block: 128 + 370 of 512, 14 B free
        self.assertIn("#define CONTROLS_SCHEMES_LEGACY SCHEME_CLASSIC_MOUSE", read("src/controls.h"))

    def test_remap_is_closed_on_the_fixed_layout(self):
        m = read("src/menu.c")
        self.assertIn("if (!accept || m->controls.scheme == SCHEME_CLASSIC_MOUSE) return MENU_SILENT;", m)
        d = read("src/menu_draw.c")
        self.assertIn('m->controls_row == CROW_REMAP && m->controls.scheme == SCHEME_CLASSIC_MOUSE ? "This scheme cannot be remapped."', d)
        self.assertIn('"Move with the pad, look and fire with the mouse."', d)
        self.assertIn("items[CROW_REMAP].dim = LIST_DIM;", d)   # faint, the cursor still rests on it (Gouache)

    def test_docs(self):
        c = read("docs/CONTROLS.md")
        self.assertIn("| Classic + mouse |", c)
        self.assertIn("* **Classic + mouse** (#347", c)
        self.assertIn("picks one of five layouts", c)
        self.assertIn("CLASSIC + MOUSE (the pad moves, the mouse looks and fires)", read("docs/GAME_GUIDE.md"))
        self.assertIn("F-CLASSIC-MOUSE-347", read("docs/plans/FEATURE_GAPS.md"))


if __name__ == "__main__":
    unittest.main()

"""Pop-up cards over the in-game pause (her b13 shot: RESTART CHECKPOINT's card let "KPOINT", RESTART LEVEL, SAVE AND QUIT and the note read through it).

The resident pause draws HUD quads into the PVR's translucent list, which sorts by depth, not by order: page rects at z 1000 (level.c rect_hdr), letters at z 2000 (hud.c
text_draw, menu_sink_hud.c Saira path), so the page's letters always sorted over a later card, solid or not. Every pop-up now opens the sink's layer (mw_layer 1) before its dim
and card and closes it (mw_layer 0) after its last letter: the HUD sink lifts rects and letters by HUD_POP_LIFT. The title menu's CPU frame draws in order (layer NULL)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def text(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


def body(src, head):
    i = src.index(head)
    return src[i:src.index("\n}\n", i)]


class PopupLayer(unittest.TestCase):
    def test_every_popup_opens_and_closes_the_layer(self):
        draw = text("src/menu_draw.c")
        for head in ("static int pop_card(", "static void confirm_card(", "void menu_draw_load_error("):
            b = body(draw, head)
            self.assertEqual(b.count("mw_layer(s, 1);"), 1, head)
            first_rect = b.index("s->rect(")
            self.assertLess(b.index("mw_layer(s, 1);"), first_rect, head)   # the dim and the card are lifted too
            # closed after the last draw, on every way out
            self.assertGreater(b.rindex("mw_layer(s, 0);"), max(b.rindex("s->text("), b.rindex("s->rect(")), head)
            for ret in [m.start() for m in re.finditer(r"\breturn\b", b)][1 if head.startswith("void menu_draw_load_error") else 0:]:
                self.assertIn("mw_layer(s, 0);", b[max(0, ret - 40):ret], head)
        # the MULTIPLAYER failure card is drawn inside the load error's layer
        self.assertIn("mp_fail_popup(s, text, kind); mw_layer(s, 0); return; }", draw)

    def test_sinks(self):
        self.assertIn("void (*layer)(void *user, int up);", text("src/menu_widgets.h"))   # the layer member stays (its own pop-up rule)
        self.assertIn("void (*grad)(void *user, int x, int y, int w, int h, uint32_t argb_left, uint32_t argb_right);\n} mw_sink_t;", text("src/menu_widgets.h"))   # d69c6b34: grad is the LAST member now
        self.assertIn("sink->layer = NULL;", text("src/menu_sink_frame.c"))
        hud_sink = text("src/menu_sink_hud.c")
        self.assertIn("sink->layer = hud_layer;", hud_sink)
        self.assertIn("hud_lift = up ? HUD_POP_LIFT : 0.0f;", hud_sink)
        self.assertIn("v.z = 2000.0f + hud_lift;", hud_sink)

    def test_depths(self):
        hud = text("src/hud.c")
        self.assertEqual(hud.count("d->z=2000.0f+hud_lift;"), 8)   # two quad paths (Halo glyphs 4, the ja pool glyphs 4: src/hud.c F-LANG-JA), every vertex lifted with the pop-up layer
        self.assertNotIn("d->z=2000;", hud)
        self.assertIn("v.z = 1000.0f + hud_lift;", text("src/level.c"))
        lift = float(re.search(r"#define HUD_POP_LIFT ([0-9.]+)f", text("src/hud.h")).group(1))
        crt = float(re.search(r"#define CRT_Z ([0-9.]+)f", text("src/crt_filter.h")).group(1))
        page_rect, page_text = 1000.0, 2000.0
        self.assertGreater(page_rect + lift, page_text)          # the card covers the page's letters
        self.assertGreater(page_text + lift, page_rect + lift)   # its own letters sit on the card
        self.assertLess(page_text + lift, crt)                   # the VIDEO FILTER stays over everything


if __name__ == "__main__":
    unittest.main()

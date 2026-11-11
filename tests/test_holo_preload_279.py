"""#279 / #280 (her b5 a30: the cave's holo panels showed the scrolling stripes until the bridge scene; 'Texture upload failed: tag 1950, 23 KB, 31 KB VRAM free'):
the flipbook was chosen at first sight, after the lazy effect uploads had eaten the pool. Now its 4-frame form is reserved in lazy_reserve_decide (beside the capped
effects reserve), chosen and uploaded right after the load's fit, and a holo display in play never draws the full-surface layers (flipbook, else the still face).
Source pins: level.c cannot be built on the host."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(head):
    i = LEVEL.index(head)
    return LEVEL[i:LEVEL.index("\n}\n", i)]


class HoloPreload(unittest.TestCase):
    def test_reserve_beside_the_cap(self):
        decide = body("static uint32_t lazy_reserve_decide(void) {")
        cap = decide.index("lazy_reserve = sum < FIT_SLACK ? FIT_SLACK : sum > LAZY_RESERVE_MAX ? LAZY_RESERVE_MAX : sum;")
        self.assertLess(cap, decide.index("lazy_reserve += holo_sum;"))   # after the cap: a30's effects already fill LAZY_RESERVE_MAX
        self.assertIn("const uint32_t holo_sum = cinema_mode ? 0 : holo_flip_reserve_bytes();", decide)
        res = body("static uint32_t holo_flip_reserve_bytes(void) {")
        self.assertIn("for (int f = 0; f < HOLO_FLIP_FRAMES; f += 2) {", res)   # the 4-frame form
        self.assertIn("if (e >= 0 && !textures[e].mem) sum += (entries[e].size + 31u) & ~31u;", res)
        self.assertIn("seen |= 1u << (m->holo_flip - 1u);", res)   # once a type

    def test_choice_after_the_fit_on_both_load_ends(self):
        self.assertEqual(LEVEL.count("    loading_textures = 0;\n    if (!cinema_mode) holo_flip_preload();"), 2)
        pre = body("static void holo_flip_preload(void) {")
        self.assertIn("if (s >= 0 && !holo_flip_n[m->holo_flip - 1u]) (void)holo_flip_texture(m, s);", pre)
        self.assertIn("m->holo_flip && holo_flip_wanted(m) ? holo_flip_face_shader(m) : -1", pre)

    def test_no_stripes_without_a_flipbook(self):
        self.assertIn("if (holo_flip_active || holo_flip_wanted(m)) break;", LEVEL)
        self.assertNotIn("                    if (holo_flip_active) break;", LEVEL)


if __name__ == "__main__":
    unittest.main()

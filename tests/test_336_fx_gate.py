"""#336 (her b6 log: "SH4DER FX: BLOOM / RAYS need 17 KB over the 448 KB reserve, 170 KB free: idle"; "Bloom and godrays dont even work"): the player's effects start
when their size + SH4DER_FX_VRAM_MARGIN_KB + the lazy uploads still to come are free, and a refusal asks again once a second. Source pins and the gate's arithmetic."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


def body(src, head):
    i = src.index(head)
    return src[i:src.index("\n}\n", i) + 3]


class Gate(unittest.TestCase):
    def test_the_gate(self):
        h, c = read("src/pvr_fx.h"), read("src/pvr_fx.c")
        self.assertNotIn("SH4DER_FX_VRAM_RESERVE_KB", h + c)
        self.assertNotIn("SH4DER_FX_RETRY_MS", h + c)   # #496 (her order: no retry timer): a wake, not a clock
        self.assertIn("void sh4der_fx_wake(void);", h)
        self.assertIn("uint32_t level_lazy_left(void);", h)
        fits = body(c, "static int vram_fits(unsigned kb) {")
        self.assertIn("return pvr_mem_available() >= (unsigned long)(kb + SH4DER_FX_VRAM_MARGIN_KB) * 1024ul + lazy;", fits)
        self.assertIn("const uint32_t lazy = level_lazy_left();", fits)

    def test_the_lazy_left_is_the_reserve_sum(self):   # the same entries as lazy_reserve_decide, only those not resident yet, capped the same
        lv = read("src/level.c")
        left = body(lv, "uint32_t level_lazy_left(void) {")
        decide = body(lv, "static uint32_t lazy_reserve_decide(void) {")
        for need in ("if (textures[i].mem || textures[i].tried || !entries[i].size) continue;", '(!strncmp(n, "effects\\\\", 8) || !strncmp(n, "weapons\\\\", 8))', "sum += (entries[i].size + 31u) & ~31u;"):
            self.assertIn(need, left)
            self.assertIn(need, decide)
        self.assertIn("env_lazy_bytes()", left)
        self.assertIn("return sum > LAZY_RESERVE_MAX ? LAZY_RESERVE_MAX : sum;", left)
        self.assertIn("if (cinema_mode || !textures) return 0;", left)

    def test_her_b6_numbers(self):   # 170 KB free at the start of play: idle before (17 + 448 > 170); now it waits only for what the lazy loads still need
        margin = int(re.search(r"#define SH4DER_FX_VRAM_MARGIN_KB (\d+)", read("src/pvr_fx.h")).group(1))
        self.assertGreater(17 + 448, 170)
        self.assertLessEqual(17 + margin + 100, 170)   # with up to 100 KB of lazy bitmaps still to come the bloom starts at 170 KB free
        self.assertLessEqual(17 + 16 + 8 + 3 * margin, 448 - 250)   # all three parts together stay far under the old reserve

    def test_margin_holds_the_pause_fonts(self):   # #340: the pause makes the dossier atlases (40 KB) on every open, not counted in level_lazy_left: an effect must leave them room
        margin = int(re.search(r"#define SH4DER_FX_VRAM_MARGIN_KB (\d+)", read("src/pvr_fx.h")).group(1))
        dossier = int(re.search(r"#define DOSSIER_VRAM_MAX \((\d+)u \* 1024u\)", read("src/menu_sink_hud.c")).group(1))
        self.assertGreaterEqual(margin, dossier + 8)   # 40 + 8 KB slack
        self.assertLessEqual(17 + margin, 140)   # her b7 tightest start (156 KB free before BLOOM, nothing lazy left) still passes

    def test_retry_and_rows(self):
        c = read("src/pvr_fx.c")
        for part, kb in (("bloom", 17), ("shafts", 16)):
            self.assertIn("|| !fx_wake) return;", c)
        self.assertIn("if (grain && !lens_ok && fx_wake) {", c)
        self.assertIn("fx_wake = 1;   /* #336: a new load asks at once */", c)
        self.assertNotIn("fx_retry", c)
        self.assertNotIn("timer_ms_gettime64", body(c, "static int vram_fits(unsigned kb) {"))
        for row in ("SH4DER FX: BLOOM / RAYS on, 17 KB, VRAM %lu KB free, lazy %lu KB to come", "SH4DER FX: SH4FTS on, 16 KB, VRAM %lu KB free, lazy %lu KB to come",
                    "SH4DER FX: GRAIN on, 8 KB, VRAM %lu KB free, lazy %lu KB to come"):
            self.assertIn(row, c)   # the boot proof: one row when a part starts
        self.assertEqual(c.count("idle, asks again"), 3)   # one idle row a load each (the _tried flags)
        draw = body(c, "void sh4der_fx_draw(float w, float h, unsigned fb_w, unsigned fb_h, int paused) {")
        self.assertIn("if (paused || !ensure()) return;", draw)   # paused: no part is asked for (the pause menu's fonts keep their VRAM)


if __name__ == "__main__":
    unittest.main()

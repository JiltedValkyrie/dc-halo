"""#496 (her c20 boot, Flycast and console: the screen darkens and brightens a few times at the start of a map, the HUD ghosts, light effects flicker on and off until it settles,
the console drops frames for a few seconds): the pins of the start-of-map calm.
 - src/pvr_fx.c: the frame effects (bloom, rays, SH4FTS, vignette, grain) wait FX_WARM_FRAMES 45 plain frames after a load, then the glow, the rays, the shade map AND the vignette
   ease in together over FX_FADE_S 1.0 s; the grain follows when the fade is done. Per read BRIGHT fx rows (FX_ROWS 40 a load) say what the frame read saw.
 - src/dynfade.h: the lamp scale takes no step in its first DF_LOAD_GRACE_S 8 s (tests/test_dyn_light_fade.py has the controller pins).
 - Every BRIGHT row is PARITYTEST only (SERIAL_VERBOSE; a release image is QUIET and builds none of them); the prefix is in neither src/serial_tier.h list, so a PARITYTEST log shows them without SERIAL LOG FULL."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FX = (ROOT / "src" / "pvr_fx.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
TIER = (ROOT / "src" / "serial_tier.h").read_text(encoding="utf-8", errors="replace")


def const(name):
    return float(re.search(r"#define " + name + r" ([0-9.]+)u?f?\b", FX).group(1))


class FxCalm(unittest.TestCase):
    def test_numbers(self):
        self.assertEqual(const("FX_WARM_FRAMES"), 45)   # 1.5 s at 30 fps, 2.3 s at 20 fps: past the map's first long frames (her c20: 494 ms, then 40-67 ms)
        self.assertEqual(const("FX_FADE_S"), 1.0)
        self.assertEqual(const("FX_ROWS"), 40)

    def test_vignette_eases_in_with_the_glow(self):
        self.assertIn("static void vig_pvr_draw(float fade) {", FX)
        self.assertIn("col[i] = fade < 1.0f ? vig_fade_argb(vig_pvr_argb[i], fade) : vig_pvr_argb[i];", FX)   # fade 1: the stored colours, byte for byte as before
        self.assertIn("if (vig_pvr_set) vig_pvr_draw(fade); }", FX)
        self.assertIn("if (row_grain && lens_ok && fade_f >= 1.0f) sh4der_lens_grain(lens_frame++, w, h);", FX)

    def test_wake_not_timer(self):   # her order 2026-12-03: "get rid of that retry thing": a pending part asks on a wake, never on a clock
        header = (ROOT / "src" / "pvr_fx.h").read_text(encoding="utf-8", errors="replace")
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace(chr(13) + chr(10), chr(10))
        self.assertNotIn("RETRY", header + FX)
        self.assertIn("static uint8_t fx_wake = 1;", FX)
        self.assertIn("void sh4der_fx_wake(void) { fx_wake = 1; }", FX)
        self.assertIn("    fx_wake = 0;   /* every pending part has asked once for this state */", FX)   # after the three want_ calls
        draw = FX[FX.index("void sh4der_fx_draw("):]
        self.assertLess(draw.index("want_lens(row_vig, row_grain);"), draw.index("fx_wake = 0;"))
        for source in ("void sh4der_fx_set(int bloom", "void sh4der_fx_set_lens(", "void sh4der_fx_forget(void) {"):
            at = FX.index(source)
            self.assertIn("fx_wake = 1;", FX[at:FX.index(chr(10) + "}", at) if source.endswith("{") else at + 700])   # a row change, a load
        self.assertIn("#if PVR_FX_SUBSET" + chr(10) + "        if (!loading_textures) sh4der_fx_wake();", level)   # a lazy texture landed or failed in play
        self.assertEqual(level.count("pause_active=0;stats_previous_end=0;stats_valid=0;" + chr(10) + "#if PVR_FX_SUBSET" + chr(10) + "    sh4der_fx_wake();"), 2)   # both pause exits: the pause fonts are freed, a pending part asks once
        self.assertIn("pvr_mem_free(t->mem);" + chr(10) + "#if PVR_FX_SUBSET" + chr(10) + "    sh4der_fx_wake();", level)   # tex_vram_free: any texture's VRAM going wakes a refused part

    def test_fade_argb_maths(self):
        def fade_argb(argb, f):   # the C helper, in Python
            out = argb & 0xff000000
            for s in (0, 8, 16):
                c = argb >> s & 255
                out |= (c + int((255 - c) * (1.0 - f) + 0.5)) << s
            return out
        ring = 0xff808890
        self.assertEqual(fade_argb(ring, 1.0), ring)
        self.assertEqual(fade_argb(ring, 0.0), 0xffffffff)
        mid = fade_argb(ring, 0.5)
        for s in (0, 8, 16):
            self.assertTrue(ring >> s & 255 <= mid >> s & 255 <= 255)

    def test_rows(self):   # Lead 2026-12-03: every evidence row is PARITYTEST only (SERIAL_VERBOSE here, SERIAL_VERBOSE in level.c): a release image keeps its rows byte for byte, campaign +0
        self.assertIn('printf("BRIGHT fx id %u last %u gl %.2f fade %.2f light %u blk %u read %lu us at %lu ms\\n"', FX)
        for gated in ("static uint8_t fx_rows;", "fx_rows = (uint8_t)FX_ROWS;", "if (fx_rows) { fx_rows--;", 'printf("SH4DER FX: VIGNETTE on, at %lu ms\\n"'):
            at = FX.index(gated)
            self.assertIn("#if SERIAL_VERBOSE", FX[max(0, at - 160):at], gated)   # inside the PARITYTEST block
        self.assertIn("#if SERIAL_VERBOSE", FX[:FX.index("#define FX_AT_FMT")])
        self.assertIn('#define FX_AT_FMT ""' + chr(10) + "#define FX_AT_ARG" + chr(10) + "#endif", FX)   # a release image: the old rows' text, no new argument
        for row in ("BLOOM / RAYS on", "SH4FTS on", "GRAIN on", "warm-up over"):
            self.assertRegex(FX, r'"SH4DER FX: ' + row + r'[^"]*" FX_AT_FMT "\\n"')
        self.assertNotIn('"BRIGHT', TIER)   # not a verbose or flood prefix: a PARITYTEST log shows them without SERIAL LOG FULL
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace(chr(13) + chr(10), chr(10))
        self.assertIn('" | t %lu ms", (unsigned long)timer_ms_gettime64());', level[level.index("static void ft_window_row(void) {"):])   # the FRAMESUM row's ms since boot: a gap far over 120 frames = a stall the frame clock did not see
        self.assertIn("#if SERIAL_VERBOSE" + chr(10) + "    { const size_t used = strlen(b);", level)


if __name__ == "__main__":
    unittest.main()

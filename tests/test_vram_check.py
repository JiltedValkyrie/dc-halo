"""#263 VRAM CHECK (her b13 c40 shot: a hard black block on the Chief's visor; the bake's sphere map decodes clean): a verbose-only diagnostic that sums each resident
Chief reflection sphere in VRAM and reports a change with the owners that overlap it. Release images compile it out (byte-same objects, KOS build checked)."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")


def body(src, head):
    i = src.index(head)
    return src[i:src.index("\n}\n", i)]


class VramCheck(unittest.TestCase):
    def test_verbose_only(self):
        i = LEVEL.index("static void vram_check(const char *why, int summary) {")
        self.assertGreater(i, LEVEL.rindex("#if SERIAL_VERBOSE", 0, i))
        self.assertIn("#else\n#define vram_check(why, summary) ((void)0)\n#endif", LEVEL)
        self.assertIn("#else\n#define vram_check_forget() ((void)0)\n#endif", LEVEL)
        for f, fn in (("src/hud.c", "uintptr_t hud_font_atlas("), ("src/loading.c", "uintptr_t loading_held_sheet("), ("src/menu_sink_hud.c", "uintptr_t menu_hud_dossier_atlas(")):
            src = (ROOT / f).read_text(encoding="utf-8")
            at = src.index(fn)
            self.assertGreater(at, src.rindex("#if SERIAL_VERBOSE", 0, at), f)

    def test_rows_once_per_watch_change_or_pause(self):
        b = body(LEVEL, "static void vram_check(const char *why, int summary) {")
        self.assertIn("if (!m->chief || !m->env) continue;", b)   # the Chief's reflection spheres only
        self.assertIn('"VRAM CHECK %s: sphere tag %lu entry %d CHANGED at %08lx %lu B\\n"', b)
        self.assertIn("w->sum = sum;   /* one row a change */", b)
        self.assertIn('"VRAM CHECK %s: watch sphere tag %lu entry %d at %08lx %lu B\\n"', b)
        self.assertIn('if (summary && (ok || changed)) printf("VRAM CHECK %s: %u sphere(s) ok, %u changed\\n", why, ok, changed);', b)
        for owner in ('"texture"', '"card"', '"motion slot"', '"hud font"', '"pause font"', '"loading sheet"'):
            self.assertIn(owner, b)

    def test_hooks(self):
        sync = body(LEVEL, "static void pause_fonts_sync(int open) {")
        self.assertLess(sync.index('vram_check("pause open", 0);'), sync.index("refused = menu_hud_dossier_open(1, pak) != 0;"))
        self.assertGreater(sync.index('if (closing) vram_check("pause close", 1);'), sync.index("menu_hud_dossier_close();"))
        self.assertIn('if(!first_frame && ++vram_frames%VRAM_WATCH_FRAMES==0) vram_check("scene",0);', LEVEL)
        self.assertIn("    vram_check_forget();   /* #263: the watched addresses go with the pool's textures */\n    unload_bsp();", LEVEL)


if __name__ == "__main__":
    unittest.main()

"""F121 (b14 a30: the later loading screens had no text: 'LOADING: text sheet 128/64/32 rows did not fit (VRAM free 125/57/26 KB)'): the 32 row text sheet (32 KB of VRAM) is held
from before the level's texture fill to just before its fit pass, used when the 32 row sheet would not fit, never freed by a screen, and forgotten when the PVR is shut down."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOADING = (ROOT / "src" / "loading.c").read_text(encoding="utf-8", errors="replace")
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


class LoadingTextHold(unittest.TestCase):
    def test_the_screen_uses_the_held_sheet_and_never_frees_it(self):
        self.assertIn("texture=text_rows==LOADING_HELD_ROWS && held_sheet ? held_sheet : pvr_mem_malloc(sheet);", LOADING)
        self.assertIn("if(texture && texture!=held_sheet) pvr_mem_free(texture);", LOADING)
        self.assertIn("if(texture!=held_sheet) pvr_mem_free(texture);", LOADING)
        self.assertNotIn("if(texture) pvr_mem_free(texture);", LOADING)
        self.assertIn("#define LOADING_HELD_ROWS 32", LOADING)

    def test_held_across_the_fill_released_before_each_fit(self):
        for fit in ("fit_short = !cinema_mode && !fit_room(lazy_reserve);", "fit_short = !fit_room(lazy_reserve);"):
            at = LEVEL.index(fit)
            hold = LEVEL.rindex("loading_hold_text_sheet();", 0, at)
            release = LEVEL.rindex("loading_release_text_sheet();", 0, at)
            self.assertLess(hold, release)
            self.assertLess(hold, LEVEL.index("hud_keep_upload();", hold))   # before the first texture of the load
            self.assertEqual(LEVEL.count("loading_hold_text_sheet();", hold, at), 1)
        self.assertEqual(LEVEL.count("loading_hold_text_sheet();"), 2)

    def test_forgotten_with_the_pvr(self):
        for start in ("static void level_pvr_start(const video_t *video) {", "static void menu_pvr_start(void) {"):
            body = LEVEL[LEVEL.index(start):][:200]
            self.assertLess(body.index("pvr_shutdown();"), body.index("loading_forget_text_sheet();"))


if __name__ == "__main__":
    unittest.main()

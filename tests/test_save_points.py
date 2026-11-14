"""#9 saves (Lead ruling 2026-11-07; F-SAVING-LINE): the SAVING line's hold, the profile's save points, the SAVE row.

* SAVING (Cortana's spec, DEPARTURE: OpenCE hud.c:869 has no second line): from the checkpoint's begin until the VMU write returned, at least 1.0 s, then the
  message fade; hud_game_clear clears it, hud_game_autosave does not (it clears the log between "Checkpoint..." and "Checkpoint... done").
* prf_save_point (src/profile_save.h) re-arms a failed or card-less profile write at the level load (in play), the pause open and the map end (menus); after
  PRF_MAX_FAILS failures in play only a menu re-arms it, never a write a frame.
* save_write_ex prints one SAVE row a write: path, result, blocks, ms.
"""
import os
import re
import shutil
import sys
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import lang_strings  # noqa: E402  (D2: source() is the English view of a hooked file)
LEVEL = lang_strings.source(ROOT / "src/level.c").replace("\r\n", "\n")
HUD_C = lang_strings.source(ROOT / "src/hud_game.c").replace("\r\n", "\n")
HUD_H = (ROOT / "src/hud_game.h").read_text(encoding="utf-8").replace("\r\n", "\n")


def body(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}\n", start)]


HARNESS = r'''
#include <stdio.h>
#include "profile_save.h"
SAVING_DEFINE
SAVING_UP
int main(void) {
    int bad = 0;
    /* the hold: the write's own time, at least 30 ticks (1.0 s); still writing (done -1): the minimum, the fade waits for done */
    bad |= hud_game_saving_up(100, -1) != 30;
    bad |= hud_game_saving_up(100, 101) != 30;   /* a 33 ms write: 1.0 s */
    bad |= hud_game_saving_up(100, 160) != 60;   /* a 2 s write: up until it returned */
    /* the save point */
    prf_state_t s = {0};
    bad |= prf_save_point(&s, 0) != 0;           /* nothing dirty: nothing armed */
    s.dirty = 1;
    bad |= prf_save_point(&s, 0) != 1 || !s.write_pending || s.saving_drawn;   /* armed, the SAVING corner first */
    bad |= prf_save_point(&s, 0) != 0;           /* already armed: one try, never a second */
    s.write_pending = 0; s.fails = PRF_MAX_FAILS;
    bad |= prf_save_point(&s, 0) != 0;           /* 3 failures: not in play */
    bad |= prf_save_point(&s, 1) != 1;           /* a menu still tries */
    printf(bad ? "FAILED\n" : "ok\n");
    return bad;
}
'''


class SavingLine(unittest.TestCase):
    def test_hold_and_save_point_on_the_host(self):
        gcc = shutil.which(os.environ.get("CC", "gcc"))
        if not gcc:
            self.skipTest("host gcc required")
        define = re.search(r"^#define HUD_SAVING_MIN_TICKS .*$", HUD_H, re.M).group(0)
        start = HUD_H.index("static inline int hud_game_saving_up(")
        up = HUD_H[start:HUD_H.index("\n}\n", start) + 3]
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "s.c", Path(tmp) / "s.exe"
            c.write_text(HARNESS.replace("SAVING_DEFINE", define).replace("SAVING_UP", up), encoding="utf-8")
            build = subprocess.run([gcc, "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I", str(ROOT / "src"), str(c), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(0, build.returncode, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(0, run.returncode, run.stdout + run.stderr)

    def test_the_line_is_the_message_item_and_clear_rules(self):
        self.assertIn("#define HUD_SAVING_MIN_TICKS 30", HUD_H)
        draw = body(HUD_C, "static void draw_messages(int now) {")
        self.assertIn('hud_text((float)ox, (float)oy + g->messaging.spacing * line, "SAVING", MSG_SCALE, 60, argb_of(c));', draw)   # the item's font and scale, one fixed line under the log's origin
        self.assertIn("#define MSG_SCALE (MESSAGE_SCALE * hud_size)", HUD_C)   # #234 HUD SIZE: the item log's scale times HUD SIZE (100 % = MESSAGE_SCALE, as before)
        self.assertNotIn('line_top, "SAVING"', draw)   # never moved by the log (Cortana / Gouache)
        self.assertIn("#define HUD_SAVING_DIM 0.6f", HUD_H)   # Gouache 11-07: dim, never louder than the checkpoint line
        self.assertIn("g->messaging.text_color[0] * HUD_SAVING_DIM;", draw[draw.index("if (saving.on)"):])
        self.assertIn("g->messaging.fade_time * HUD_TICKS", draw[draw.index("if (saving.on)"):])   # the message's own fade
        self.assertIn("powf(f, 1.9f)", draw[draw.index("if (saving.on)"):])
        self.assertIn("saving.on = 0;", body(HUD_C, "void hud_game_clear(void) {"))
        auto = body(HUD_C, "void hud_game_autosave(int begin, int now) {")
        self.assertIn("clear_lines();", auto)
        self.assertNotIn("hud_game_clear();", auto)

    def test_a_checkpoint_writes_no_vmu(self):
        """#79 (her order 11-07, "checkpoint saving is wild"): a checkpoint is RAM only; the VMU is written by the pause menu's SAVE row, SAVE AND QUIT and a won map."""
        frame = body(LEVEL, "static void autosave_frame(float dt) {")
        for gone in ("save_write_ex", "save_vmu_pending", "hud_game_saving", "autosave_writes_vmu", "stale_save_rewrite"):
            self.assertNotIn(gone, frame)
        for gone in ("AUTOSAVE_VMU", "autosave_vmu_ticks", "stale_save_rewrite", "save_vmu_pending", "autosave_vmu_write"):
            self.assertNotIn(gone, LEVEL)
        self.assertNotIn("save_vmu_write", body(LEVEL, "static void save_checkpoint(void) {"))

    def test_pause_save_row_writes_with_the_game_paused(self):
        pause = body(LEVEL, "static int resident_pause(void) {")
        self.assertIn("pause_menu->pause_save=0;pause_menu->pause_save_result[0]=0;", pause)   # a fresh pause: no old result line
        at = pause.index("if(pause_menu->pause_save==2) {")
        step = pause[at:pause.index("else if(pause_menu->pause_save==1) pause_menu->pause_save=2;", at)]
        self.assertLess(step.index("pvr_wait_ready();"), step.index('save_why="pause";'))
        self.assertLess(step.index('save_why="pause";'), step.index("save_write_ex(0,1);"))
        self.assertIn("level_save_message()", step)   # saved / No VMU / VMU full / failed: the page shows it
        self.assertNotIn("launch_level", step)        # a failed save stays in the pause, no quit
        # one frame between "asked" and "write": the SAVING corner is drawn first
        self.assertLess(pause.index("pause_save==2) {"), pause.index("render();"))
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8", errors="replace")
        pg = draw[draw.index("static void page_pause("):]
        self.assertIn("if (m->pause_save == 2) saving_corner_draw(p);", pg)
        self.assertIn("m->pause_save_result", pg)
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("m->pause_row==PAUSE_ROW_SAVE) { if (m->pause_save) return MENU_SILENT; m->pause_save=1;", menu)
        self.assertIn('"SETTINGS", "SAVE", "SAVE AND QUIT" };', draw)   # #135: no MAIN MENU row

    def test_profile_save_points(self):
        self.assertIn("(void)prf_save_point(&profile,0);   /* #9 save point, level load", LEVEL)
        self.assertIn("(void)prf_save_point(&profile,1);   /* #9 save point, pause open", body(LEVEL, "static int resident_pause(void) {"))
        won = body(LEVEL, "static void profile_map_won(unsigned map, int difficulty) {")
        self.assertLess(won.index("(void)prf_save_point(&profile, 1);"), won.index("profile_flush();"))
        self.assertEqual(3, len(re.findall(r"prf_save_point\(&profile", LEVEL)))

    def test_one_save_row_a_write(self):
        w = body(LEVEL, "static int save_write_ex(int won,int quiet) {")
        self.assertLess(w.index('save_why="quit";'), w.index("save_build(won)"))   # every return leaves "quit" for the next caller
        self.assertIn('printf("SAVE %s: %s, %u blocks, %lu ms\\n"', w)
        paths = set(re.findall(r'save_why="(\w+)";', LEVEL)) | {"won"}
        self.assertEqual(paths, {"quit", "pause", "won"})   # every path the row can name; none is an in-play hitch any more



class SaveResultText(unittest.TestCase):   # #79, Gouache final 2026-11-07: every failure keeps "not saved" (menu_draw.c page_pause warns on it)
    def test_lines(self):
        start = LEVEL.index("static int save_write_ex(int won,int quiet) {")
        body = LEVEL[start:LEVEL.index("\n}\n", start)]
        for line in ('"No checkpoint reached: game not saved."', '"Save too large: game not saved."', '"Level complete: saved to VMU." : "Saved to VMU."',
                     '"No VMU: game not saved."', '"VMU full: game not saved. Needs %u blocks.",blocks', '"VMU write failed: game not saved."'):
            self.assertIn(line, body)
        for old in ("Game saved to VMU", "Nothing to save yet", "too much to keep"):
            self.assertNotIn(old, LEVEL)


if __name__ == "__main__":
    unittest.main()

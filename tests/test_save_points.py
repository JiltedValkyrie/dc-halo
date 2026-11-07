"""#9 saves (Lead ruling 2026-11-07; F-SAVING-LINE): the SAVING line's hold, the profile's save points, the SAVE row.

* SAVING (Cortana's spec, DEPARTURE: OpenCE hud.c:867 has no second line): from the checkpoint's begin until the VMU write returned, at least 1.0 s, then the
  message fade; hud_game_clear clears it, hud_game_autosave does not (it clears the log between "Checkpoint..." and "Checkpoint... done").
* prf_save_point (src/profile_save.h) re-arms a failed or card-less profile write at the level load (in play), the pause open and the map end (menus); after
  PRF_MAX_FAILS failures in play only a menu re-arms it, never a write a frame.
* save_write_ex prints one SAVE row a write: path, result, blocks, ms.
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
HUD_C = (ROOT / "src/hud_game.c").read_text(encoding="utf-8").replace("\r\n", "\n")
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
        self.assertIn('hud_text((float)ox, (float)oy + g->messaging.spacing * line, "SAVING", MESSAGE_SCALE, 60, argb_of(c));', draw)   # the item's font and scale, one fixed line under the log's origin
        self.assertNotIn('line_top, "SAVING"', draw)   # never moved by the log (Cortana / Gouache)
        self.assertIn("#define HUD_SAVING_DIM 0.6f", HUD_H)   # Gouache 11-07: dim, never louder than the checkpoint line
        self.assertIn("g->messaging.text_color[0] * HUD_SAVING_DIM;", draw[draw.index("if (saving.on)"):])
        self.assertIn("g->messaging.fade_time * HUD_TICKS", draw[draw.index("if (saving.on)"):])   # the message's own fade
        self.assertIn("powf(f, 1.9f)", draw[draw.index("if (saving.on)"):])
        self.assertIn("saving.on = 0;", body(HUD_C, "void hud_game_clear(void) {"))
        auto = body(HUD_C, "void hud_game_autosave(int begin, int now) {")
        self.assertIn("clear_lines();", auto)
        self.assertNotIn("hud_game_clear();", auto)

    def test_saving_only_when_the_checkpoint_writes_the_vmu(self):
        frame = body(LEVEL, "static void autosave_frame(float dt) {")
        self.assertIn("if(autosave_writes_vmu()) hud_game_saving(1,ticks);", frame)
        self.assertIn("else hud_game_saving(0,ticks);", frame)
        self.assertIn("(stale_save_rewrite || AUTOSAVE_VMU_DUE) && sys_free_ram()>=STALE_SAVE_MIN_FREE", LEVEL)

    def test_autosave_once_per_five_minutes_of_play(self):
        """Lead 11-07 (her b8 play, a 1-2 s freeze every checkpoint): the AUTOSAVE VMU write at most once per 5 min of play, from the load; SERIAL_VERBOSE images only."""
        gate = LEVEL[LEVEL.index("#define AUTOSAVE_VMU SERIAL_VERBOSE"):]
        block = gate[gate.index("#if AUTOSAVE_VMU"):gate.index("#endif")]
        self.assertIn("#define AUTOSAVE_VMU_MIN_TICKS (5*60*30)", block)
        self.assertIn("#define AUTOSAVE_VMU_DUE (autosave_vmu_ticks>=AUTOSAVE_VMU_MIN_TICKS)", block)
        self.assertIn("#else\n#define AUTOSAVE_VMU_DUE 0\n#endif", gate)   # a release image: never due, as before
        frame = body(LEVEL, "static void autosave_frame(float dt) {")
        self.assertIn("for(autosave_acc+=dt;autosave_acc>=GP_STEP;autosave_acc-=GP_STEP) {\n#if AUTOSAVE_VMU\n        if(autosave_vmu_ticks<AUTOSAVE_VMU_MIN_TICKS) autosave_vmu_ticks++;\n#endif", frame)   # play ticks only
        write = body(LEVEL, "static void autosave_vmu_write(void) {")
        self.assertIn("if(stale_save_rewrite) stale_save_rewrite_now();", write)   # the stale rewrite is not throttled
        self.assertIn("else if(AUTOSAVE_VMU_DUE && checkpoint_valid) {\n#if AUTOSAVE_VMU\n        autosave_vmu_ticks=0;\n#endif", write)
        self.assertIn("save_vmu_pending=0;hud_game_saving(-1,0);   /* #9: a load between the checkpoint and its VMU write drops the write (a stale rewrite stays armed for the next checkpoint) */\n#if AUTOSAVE_VMU\n    autosave_vmu_ticks=0;", LEVEL)   # the window starts at the load
        self.assertEqual(LEVEL.count("autosave_vmu_ticks=0;"), 2)
        self.assertNotIn("AUTOSAVE_VMU_DUE", body(LEVEL, "static int save_write_ex(int won,int quiet) {"))   # quit / exit / pause save untouched

    def test_profile_save_points(self):
        self.assertIn("(void)prf_save_point(&profile,0);   /* #9 save point, level load", LEVEL)
        self.assertIn("(void)prf_save_point(&profile,1);   /* #9 save point, pause open", body(LEVEL, "static int resident_pause(void) {"))
        won = body(LEVEL, "static void profile_map_won(unsigned map, int difficulty) {")
        self.assertLess(won.index("(void)prf_save_point(&profile, 1);"), won.index("profile_flush();"))
        self.assertEqual(3, len(re.findall(r"prf_save_point\(&profile", LEVEL)))

    def test_one_save_row_a_write(self):
        w = body(LEVEL, "static int save_write_ex(int won,int quiet) {")
        self.assertLess(w.index('save_why="quit";'), w.index("save_build(won)"))   # every return leaves "quit" for the next caller
        self.assertIn('printf("SAVE %s: %s, %u blocks, %lu ms%s\\n"', w)
        self.assertIn("why[0]=='s' || why[0]=='a' ? \" (SAVE HITCH)\" : \"\"", w)   # the in-play paths by first letter (Parity note 3: strcmp costs 180 B on SH-4)
        paths = set(re.findall(r'save_why="(\w+)";', LEVEL)) | {"won"}
        self.assertEqual(paths, {"quit", "stale", "auto", "won"})   # every path the row can name
        self.assertEqual({p for p in paths if p[0] in "sa"}, {"stale", "auto"})   # only the in-play ones start with s / a
        self.assertIn('save_why="stale";', body(LEVEL, "static void stale_save_rewrite_now(void) {"))
        self.assertIn('save_why="auto";', body(LEVEL, "static void autosave_vmu_write(void) {"))


if __name__ == "__main__":
    unittest.main()

"""#439 the crash / hang screen (src/crash_screen.[ch], her order 2026-11-18 after the b6 x10 lock on the real DC): the host state test (tests/crash_screen_test.c) and the pins that keep the page
reachable on every image: main() registers it first, level_printf feeds the console rows, the swap / spawn steps leave crumbs in release images too, the font has a glyph for every character."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")


def host_cc():
    return shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)


def read(name):
    return (ROOT / name).read_text(encoding="utf-8")


class CrashScreen(unittest.TestCase):
    def test_host_state(self):
        cc = host_cc()
        if not cc:
            self.skipTest("needs a host compiler")
        env = dict(os.environ)
        env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/crash_screen_test.c"), "-o", str(exe)], check=True, env=env)
            result = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("crash_screen_test: ok", result.stdout)

    def test_wired_on_every_image(self):
        main, level, cs = read("src/main.c"), read("src/level.c"), read("src/crash_screen.c")
        body = main[main.index("int main(int argc, char **argv) {"):]
        self.assertLess(body.index("crash_screen_init();"), body.index("pvr_init_defaults();"))   # first thing in main(): a fault in the boot is caught too
        self.assertIn("crash_log_row(buf);", level)   # level_printf: every tier
        self.assertIn("#define SWAP_CRUMB(step,name) do { unsigned long vk_, rk_; swap_crumb_note(step,name,&vk_,&rk_); } while(0)", level)   # the release image keeps the crumb
        self.assertIn("crash_crumb(note, (uint32_t)*rk, (uint32_t)*vk);", level)
        self.assertIn('crash_crumb(note,0,0); }', level)   # SPAWN AI_PLACE, outside SERIAL_VERBOSE
        self.assertIn("crash_scene_tick(scene,", level)
        self.assertIn("crash_scene_event(", level)
        self.assertIn("irq_set_handler(EXC_UNHANDLED_EXC, cs_exc, NULL);", cs)
        self.assertIn("irq_set_handler(EXC_DOUBLE_FAULT, cs_exc, NULL);", cs)
        self.assertIn("vblank_handler_add(cs_vbl, NULL);", cs)

    def test_watchdog_rules(self):
        cs = read("src/crash_screen.c")
        self.assertIn("if (pvr_get_stats(&s) < 0) { quiet = 0; return; }", cs)   # a video change (PVR down) restarts the count
        self.assertIn("if (!armed || ++quiet < CRASH_HANG_VBLS || cs_once) return;", cs)   # not before the first page flip
        self.assertIn("#define CRASH_HANG_VBLS 480u", read("src/crash_screen.h"))
        self.assertIn("(sp & 3u) == 0 && arch_valid_address(sp)", cs)   # alignment: the stack read is 4-aligned and in RAM

    def test_font_covers_every_character_the_page_prints(self):
        cs = read("src/crash_screen.c")
        chars = re.search(r'cs_chars\[\] = "([^"]+)"', cs).group(1)
        glyphs = re.findall(r"0\d{5}", cs[cs.index("cs_glyph[] = {"):cs.index("_Static_assert")])
        self.assertEqual(len(glyphs), len(chars))   # also a _Static_assert in the source
        self.assertEqual(len(set(glyphs)) , len(glyphs) - 2)   # O = 0 and S = 5 share their shapes: the only two repeats
        for ch in "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ:.,-_/=()%+":
            self.assertIn(ch, chars)


class AudioRow(unittest.TestCase):
    """#492: the audio state row on the crash page (real hardware has no serial) and on the VERBOSE page."""

    def test_crash_page_line(self):
        cs = read("src/crash_screen.c")
        self.assertIn("cs_text(CS_X0, cs_y(14), cs_audio, CS_COLS);", cs)
        self.assertIn("for (uint32_t i = 0; i < CS_LOG_ROWS; i++) {", cs)   # the newest CS_LOG_ROWS (5) console rows under it
        self.assertIn("const uint32_t k = CS_ROWS - CS_LOG_ROWS + i;", cs)
        dlg = read("src/dialogue.c")
        self.assertIn("const size_t n = dialogue_volume_line(row, sizeof(row), 0);", dlg)
        self.assertIn('snprintf(row + n, sizeof(row) - n, " F%lu", (unsigned long)(snd_mem_available() / 1024u));', dlg)
        self.assertIn("if (now - crash_row_at >= 1000u) {", dlg)   # once a second

    def test_verbose_row_is_built_after_energy(self):
        """VB_ROWS 49: the gameplay page builds 49 rows on a campaign screen; the AUD row is the last built, so a full table drops it, never ENERGY."""
        level = read("src/level.c")
        energy = level.index('"ENERGY shots %lu')
        aud = level.index("vb_aud_line(line,sizeof(line));vb_row(y+322,line);")
        self.assertLess(energy, aud)
        self.assertIn("#define VB_ROWS 49", level)
        self.assertEqual(level.count("vb_aud_line(line,sizeof(line));vb_row("), 2)   # both VERBOSE branches: no new row, the IO numbers ride the AUD line
        self.assertIn('snprintf(line+n,size-n," IO %lu",(unsigned long)(io_prof.read_worst_us/1000u));', level)
        self.assertIn("io_prof_reset(&io_prof);io_prof.read_worst_us=0;", level)   # the level load clears it; a cutscene start keeps it
        self.assertIn("disc read max %lu ms", read("src/dialogue.c"))   # the serial row once a level (AUDIO streams end)


if __name__ == "__main__":
    unittest.main()

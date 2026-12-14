"""#461: after SAVE AND QUIT every /cd open failed on her b17 boot (RAM and VRAM free); /cd is probed and re-read (iso_reset) after a level and before a level start."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(p):
    return (ROOT / p).read_text(encoding="utf-8", errors="replace")


class DiscFsHeal(unittest.TestCase):
    def test_heal_probes_a_file_every_image_has_and_resets(self):
        c = read("src/disc_prompt.c")
        i = c.index("int disc_fs_heal(const char *why) {")
        body = c[i:c.index("\n}\n", i)]
        self.assertIn('(fopen)("/cd/devmode.bin", "rb")', body)   # the parentheses keep the router macro off
        self.assertIn("iso_reset();", body)
        self.assertIn("thd_sleep(500);", body)
        self.assertIn("DISC_HEAL_TRIES 12", c)
        self.assertIn('f ? "read short" : "did not open"', body)   # errno only when the open failed
        self.assertIn("errno = 0;", body)
        self.assertIn("int disc_fs_heal(const char *why);", read("src/disc_prompt.h"))

    def test_called_after_a_level_and_before_a_start(self):
        self.assertIn('if(!level_paused) (void)disc_fs_heal("after level");', read("src/main.c"))   # never with a resident level: its /cd streams are open
        self.assertIn('!((void)disc_fs_heal("level start"), disc_prompt_ensure(map_current()))', read("src/level.c"))

    def test_music_open_says_errno(self):
        self.assertIn('printf("AUDIO: fopen %s failed, errno %d\\n", path, errno);', read("src/audio.c"))


if __name__ == "__main__":
    unittest.main()

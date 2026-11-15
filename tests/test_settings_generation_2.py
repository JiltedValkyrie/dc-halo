"""Settings generation 2 (her order 2026-11-15: the next build ignores every saved settings block of the older builds and starts from the defaults, because the bytes moved across
versions are suspected of the odd lighting). The mechanism is #283's generation byte (settings.h SETTINGS_GENERATION / SETTINGS_MIN_GENERATION); the behaviour is tested by
tests/settings_test.c (a generation 1 save and garbage give the defaults with the four non-settings kept, never a crash, never a value in the video or controls bytes). This pins the
constants, that only HALOCFG is read or written by the settings code (the profile, achievements, skulls, level saves and the other VMU files are untouched), and the docs."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
H = (ROOT / "src" / "settings.h").read_text(encoding="utf-8")
C = (ROOT / "src" / "settings.c").read_text(encoding="utf-8")


class Generation2(unittest.TestCase):
    def test_constants(self):
        self.assertRegex(H, r"#define SETTINGS_GENERATION 2\b")
        self.assertRegex(H, r"#define SETTINGS_MIN_GENERATION 2\b")

    def test_only_halocfg_is_touched(self):
        self.assertEqual(re.findall(r'#define FILE_NAME "([A-Z0-9]+)"', C), ["HALOCFG"])
        for other in ("HALOPROF", "HALOPRF2", "HALOSAV", "HALOFIRE", "HALOPOST", "HALONETK", "HALONETR"):
            self.assertNotIn(other, C.replace("\r\n", "\n").split("#ifdef _arch_dreamcast")[1], other)   # the VMU half names no other file

    def test_a_stale_block_never_feeds_the_settings(self):
        body = C[C.index("int settings_apply_saved(menu_t *m"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("settings_generation(data, size) >= SETTINGS_MIN_GENERATION", body)
        # the old block is unpacked into a scratch copy and only the four non-settings are copied out
        for field in ("m->unlocks |=", "m->played =", "memcpy(m->mp_name", "m->mp_armour ="):
            self.assertIn(field, body)
        self.assertNotIn("m->video", body)
        self.assertNotIn("m->controls", body)

    def test_docs(self):
        guide = (ROOT / "docs" / "GAME_GUIDE.md").read_text(encoding="utf-8")
        self.assertIn("Settings from older builds", guide)
        tracker = (ROOT / "docs" / "plans" / "FEATURE_GAPS.md").read_text(encoding="utf-8")
        self.assertIn("F-SETTINGS-GEN-2", tracker)


if __name__ == "__main__":
    unittest.main()

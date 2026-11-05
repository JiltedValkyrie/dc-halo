"""F-LIPSYNC-DIAG (Junior's lip sync note B, 2026-11-05): level.c prints one CINE MOUTH row per dialogue line of a baked scene, SERIAL LOG = FULL only, capped, no per-frame print.
level.c needs the KOS, so the wiring is pinned as source."""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8").replace("\r\n", "\n")


def function(signature):
    start = LEVEL.index(signature)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class CineMouthRow(unittest.TestCase):
    def test_a_line_opens_one_row_only_when_the_serial_log_is_full_and_under_the_cap(self):
        line = function("static void cine_mouth_line(")
        self.assertIn("if (!serial_verbose || cine_mouth.rows >= CINE_MOUTH_ROWS) return;", line)
        self.assertRegex(LEVEL, r"#define CINE_MOUTH_ROWS 48\b")

    def test_the_row_prints_once_when_the_mouth_moves_or_after_the_wait(self):
        tick = function("static void cine_mouth_tick(")
        self.assertIn("if (!cine_mouth.open) return;", tick)
        self.assertIn("if (cine_mouth.shown <= 0.05f && since < CINE_MOUTH_WAIT) return;", tick)
        self.assertEqual(len(re.findall(r'printf\("CINE MOUTH', LEVEL)), 1)   # one print site: close() clears open, so a line prints once
        close = function("static void cine_mouth_close(")
        self.assertIn("cine_mouth.open = 0;", close)

    def test_the_scene_wires_start_tick_and_reset(self):
        self.assertIn("cine_mouth_line(frame,event.tag,event.source_object);", LEVEL)
        self.assertIn("cine_mouth_tick(frame, dialogue_mouth_aperture());", LEVEL)
        self.assertIn("cine_mouth_reset();", LEVEL)
        # the line starts where the dialogue starts (volume > 0), not on a zero-volume timing impulse
        start = LEVEL.index("if(event.volume>0) {", LEVEL.index("dialogue_play_at(event.tag,event.volume,event.source_object"
                                                           ) - 120)
        self.assertLess(start, LEVEL.index("cine_mouth_line(frame,event.tag,event.source_object);"))

    def test_every_piece_is_inside_serial_verbose(self):
        # review of v2: the diag sat outside the #if and grew a RELEASE level.o by 824 B text / 28 B BSS (the runtime serial_verbose does not remove code)
        depth = 0
        seen = 0
        for number, line in enumerate(LEVEL.split("\n"), 1):
            if re.match(r"\s*#\s*if(def|ndef)?\b", line):
                depth += 1 if "SERIAL_VERBOSE" in line or depth else 0
            elif re.match(r"\s*#\s*endif\b", line) and depth:
                depth -= 1
            if re.search(r"\bcine_mouth(_\w+)?\b|CINE_MOUTH_", line):
                seen += 1
                self.assertGreater(depth, 0, "line %d is outside #if SERIAL_VERBOSE: %s" % (number, line.strip()))
        self.assertGreater(seen, 20)

    def test_a_line_still_open_at_the_scene_end_prints(self):
        self.assertIn('cine_mouth_close("scene end", cine_mouth.last)', function("static void cine_mouth_end("))
        self.assertLess(LEVEL.index("cine_mouth_end();"), LEVEL.index("cinematic_stop();dialogue_stop();dialogue_music_kill_keep(cine_music_carry)"))


if __name__ == "__main__":
    unittest.main()

"""Nothing fails silently: the three stream fill callbacks (audio.c music, video.c movie sound, dialogue.c voice) name a rejected refill once (reason, requested bytes, cap) before they set `failed`.
Text pins on the sources; the rows are errors, so no QUIET / flood prefix of src/serial_tier.h may swallow them."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ROWS = (("src/audio.c", "AUDIO: music fill rejected (", "failed = 1;"),
        ("src/video.c", "VIDEO: audio fill rejected (", "audio_failed = 1;"),
        ("src/dialogue.c", "Dialogue: stream fill rejected (", "c->failed = 1;"))


class StreamFillRows(unittest.TestCase):
    def test_each_reject_names_itself_once_before_it_fails(self):
        for path, row, flag in ROWS:
            text = (ROOT / path).read_text(encoding="utf-8")
            at = text.index(row)
            self.assertIn("static uint8_t rejected_once;", text[at - 400:at], path)
            self.assertIn("if (!rejected_once) { rejected_once = 1;", text[at - 80:at], path)
            self.assertIn("requested %d bytes cap %u", text[at:at + 160], path)
            self.assertLess(at, text.index(flag, at), path)   # the row comes before the flag it explains

    def test_rows_are_not_swallowed_by_the_quiet_tiers(self):
        tier = (ROOT / "src" / "serial_tier.h").read_text(encoding="utf-8")
        prefixes = re.findall(r'"([^"]+)"', tier[tier.index("SERIAL_VERBOSE_PREFIX"):tier.index("serial_row_verbose")])
        prefixes += re.findall(r'"([^"]+)"', tier[tier.index("SERIAL_FLOOD_PREFIX"):tier.index("serial_row_flood")])
        for _, row, _ in ROWS:
            for p in prefixes:
                self.assertFalse(row.startswith(p), f"{row!r} starts with the quiet prefix {p!r}")


if __name__ == "__main__":
    unittest.main()

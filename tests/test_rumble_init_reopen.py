"""G1 fd audit (2026-10-28): level_view's resident retry falls back to a full start (goto resident_fallback -> full_start) and calls rumble_init again without rumble_shutdown.
rumble_init must close an open tags.pak before it opens the next one, or one FILE and its entry table leak per fallback."""
import unittest
from pathlib import Path

RUMBLE = (Path(__file__).resolve().parents[1] / "src" / "rumble.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class RumbleInitTests(unittest.TestCase):
    def test_init_closes_an_open_pak_first(self):
        start = RUMBLE.index("void rumble_init(void) {")
        body = RUMBLE[start:RUMBLE.index("\n}\n", start)]
        close = body.index("asset_pak_close(&tags)")
        self.assertLess(close, body.index("asset_pak_open(&tags"))
        self.assertIn("if (tags_open)", body[:close + 40])


if __name__ == "__main__":
    unittest.main()

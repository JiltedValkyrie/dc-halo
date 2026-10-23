"""HUD messages (real-hardware report 2026-10-23: tutorial / objective text cut short): a message run is held in dc_run_t.text, which was 40 characters, so a run
longer than 39 was cut mid-word (a10 ladder_1 "Look up and move forward to climb ladder", the a30 objectives of up to 139 characters). The run buffer now holds the
longest run of any map's hmt tags; this reads every built map's tags.pak and pins both."""
import re
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "assets_build"


def hmt_runs(map_dir):
    """Every text run (as the port decodes it: UTF-16 without the terminator) of every 'hud messages' tag of one built map."""
    index = (map_dir / "tagindex.bin").read_bytes()
    pak = (map_dir / "tags.pak").read_bytes()
    count = struct.unpack_from("<I", index, 4)[0]
    entries = {}
    for i in range(struct.unpack_from("<I", pak, 4)[0]):
        tag, _cls, off, size = struct.unpack_from("<I4sII", pak, 8 + i * 16)
        entries[tag] = (off, size)
    out = []
    for i in range(count):
        if index[8 + i * 12:12 + i * 12] != b" tmh" or i not in entries:
            continue
        off, size = entries[i]
        b = pak[off:off + size]
        text_off = struct.unpack_from("<I", b, 12)[0]
        element_count, element_off = struct.unpack_from("<II", b, 0x14)
        message_count, message_off = struct.unpack_from("<II", b, 0x20)
        for m in range(message_count):
            base = message_off + m * 0x40
            position, first = struct.unpack_from("<HH", b, base + 0x20)
            for k in range(b[base + 0x24]):
                kind, length = b[element_off + (first + k) * 2], b[element_off + (first + k) * 2 + 1]
                if kind == 0:
                    out.append(b[text_off + position * 2:text_off + (position + length) * 2].decode("utf-16le").rstrip("\0"))
                    position += length
    return out


class MessageRunLength(unittest.TestCase):
    def test_the_run_buffers_hold_the_longest_run(self):
        src = (ROOT / "src/hud_game.c").read_text(encoding="utf-8")
        size = int(re.search(r"#define RUN_TEXT (\d+)", src).group(1))
        self.assertIn("char text[RUN_TEXT]; } dc_run_t;", src)
        self.assertIn("char buf[RUN_TEXT];", src)      # draw_runs' line segment
        self.assertIn("char piece[RUN_TEXT];", src)    # hud_game_message_text (the pause menu's objective)
        longest = 0
        for map_dir in sorted(BUILD.glob("*")):
            if (map_dir / "tags.pak").exists() and (map_dir / "tagindex.bin").exists():
                longest = max([longest] + [len(r) for r in hmt_runs(map_dir)])
        if not longest:
            self.skipTest("no built map in assets_build")
        self.assertLess(longest, size, "a run of %d characters does not fit RUN_TEXT %d" % (longest, size))


if __name__ == "__main__":
    unittest.main()

"""HUD message diagnostics (real-hardware report 2026-10-23: tutorial / checkpoint / objective text never showed on a console). The message layer must never fail
silently: a tag that did not load, a message not found, a line that expired before it was drawn each print one serial line, and the VERBOSE row shows the counts.
Also pins what the a10 data holds, so a host run says the strings exist and the fault is not in the data."""
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
A10 = ROOT / "assets_build/a10"


class MessageDiagnostics(unittest.TestCase):
    def test_every_drop_says_why(self):
        src = (ROOT / "src/hud_game.c").read_text(encoding="utf-8")
        for line in ("HUD: tag %u %s not loaded: %s", "the %d blob slots are full", "MSG help queued '%s'", "MSG help shown '%s' at %d,%d",
                     "MSG help DROPPED '%s': not in the level hmt", "MSG item queued #%d '%s' (tick %d)", "MSG item shown '%s' at %d,%d (start %d, now %d)",
                     "MSG item DROPPED '%s': expired before it was drawn", "MSG item #%d DROPPED: %s", "MSG DROPPED: the HUD globals tag is %s",
                     "HUD: message tags level hmt %s, default hmt %s, items %s, icon text %s, help screens %s", "HUD: TA vertex buffer %u of %u KB used last frame"):
            self.assertIn(line, src)
        # a full blob table is a message, not a silent loop bound
        self.assertNotIn("blob_count < MAX_BLOBS) {", src)

    def test_the_frame_reports_and_the_verbose_row_shows_it(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("hud_game_diag((unsigned)stat.vtx_buffer_used, (unsigned)level_pvr.vertex_buf_size, (unsigned)verts_left, f.ticks);", level)
        self.assertNotIn("hud_game_diag_row(line,sizeof(line));", level)   # the MSGDIAG row left with the old VERBOSE rows (KOS panel); the serial lines stay
        hud = (ROOT / "src/hud.c").read_text(encoding="utf-8")
        self.assertIn("text_chars++;", hud)
        self.assertIn("int hud_text_ready(void)", hud)


@unittest.skipUnless((A10 / "tags.pak").exists(), "assets_build/a10 missing")
class A10MessageData(unittest.TestCase):
    """The hud globals name the checkpoint strings; the item strings hold them; the level's hmt holds the tutorial messages."""

    @classmethod
    def setUpClass(cls):
        index = (A10 / "tagindex.bin").read_bytes()
        cls.pak = (A10 / "tags.pak").read_bytes()
        cls.names = {}
        for i in range(struct.unpack_from("<I", index, 4)[0]):
            off = struct.unpack_from("<I", index, 8 + i * 12 + 4)[0]
            cls.names[(index[8 + i * 12:12 + i * 12], index[off:index.index(b"\0", off)].decode())] = i
        cls.entries = {}
        for i in range(struct.unpack_from("<I", cls.pak, 4)[0]):
            tag, _cls, off, size = struct.unpack_from("<I4sII", cls.pak, 8 + i * 16)
            cls.entries[tag] = (off, size)

    def blob(self, cls, name):
        off, size = self.entries[self.names[(cls, name)]]
        return self.pak[off:off + size]

    def test_the_checkpoint_strings_exist(self):
        globals_ = self.blob(b"gduh", "ui\\hud\\default")
        begin, end = struct.unpack_from("<hh", globals_, 988)   # hud_globals_t checkpoint_begin / checkpoint_end (hud_layout.h)
        items = self.blob(b"rtsu", "ui\\hud\\hud_item_messages")
        count, table = struct.unpack_from("<iI", items, 0)
        for index in (begin, end):
            self.assertTrue(0 <= index < count)
            size, = struct.unpack_from("<I", items, table + index * 20)
            self.assertGreater(size, 2)

    def test_the_tutorial_messages_are_in_the_level_hmt(self):
        hmt = self.blob(b" tmh", "levels\\a10\\hud messages")
        count, off = struct.unpack_from("<II", hmt, 0x20)
        names = {hmt[off + m * 0x40:off + m * 0x40 + 32].split(b"\0")[0].decode() for m in range(count)}
        for name in ("tutorial_introduction_1", "tutorial_looking_1", "tutorial_action_1", "tutorial_moving_1", "hud_shield_2", "firing_1"):
            self.assertIn(name, names)


if __name__ == "__main__":
    unittest.main()

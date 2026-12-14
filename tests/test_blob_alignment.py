"""Blob table alignment (Junior, #491): every baked disc file's tables, checked against the alignment of the element type the loader reads them with.
#491: ai_load put the DCAI conversation / participant tables (u32 fields) after the 2 byte spawn lists, so with an odd spawn list count they sat 2 mod 4 and a 32 bit read of them
is an address error on the SH-4 (the emulator forgives it). The checkers (tests/blob_align_{bsp,campaign,models,audio}.py) parse each blob header the way the C loader does and
list one row per table: its FILE offset, the alignment its element needs (u16 2, u32 / float 4, u64 / double 8, store queue / DMA 32) and the row size (stride). A table that starts
off its alignment, or whose row size is not a multiple of it, fails. A table the loader reads only by byte or memcpy is align 1: listed and counted, never a finding.
A table that sits off its alignment IN THE FILE but is copied to an aligned block by the loader (ai.bin conversations / participants / gates) passes only while the source still
has the copy (Table.pins): the test fails the day the copy is removed.
COVERAGE is asserted: every file a checker matches must yield rows (a stub of 64 bytes or less may not), every file of the baked tree is matched by a checker or listed in
NOT_COVERED below with the reason, and the test prints what is covered, how many rows are align 1, and the not-covered list.
NOT SEEN by this test: pointers computed at run time, structs the game builds, casts of stack bytes, the allocator's base alignment (assumed 4 or more; KOS malloc is 8,
memalign 32), the alignment of a table the loader reaches through a computed element pointer. Those are read by hand."""
import re
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

TESTS = Path(__file__).resolve().parent
sys.path.insert(0, str(TESTS))
import blob_align_audio  # noqa: E402
import blob_align_bsp  # noqa: E402
import blob_align_campaign  # noqa: E402
import blob_align_lib as lib  # noqa: E402
import blob_align_models  # noqa: E402

FAMILIES = {"bsp": blob_align_bsp, "campaign": blob_align_campaign, "models": blob_align_models, "audio": blob_align_audio}
HAVE_DISC = (lib.ASSETS / "disc").is_dir()
STUB_BYTES = 64   # a matched file with no rows must be at most this long (an empty DCMT pak)
# files no checker models, with the reason (regex on the path relative to the disc / disc_mp root). Empty rows of this table are the honest "not covered" list.
NOT_COVERED = [
    (r"(^|/)(video/)?[^/]*\.pcm$", "raw PCM handed to KOS / the AICA by the sound driver: no table, no typed read in this code"),
    (r"(^|/)h2sword\.bin$", "raw AICA sound clips of the Halo 2 sword (campaign_sword_sounds.py): the sound driver reads the bytes, no table"),
    (r"(^|/)map_marks\.argb$", "one 32 x 32 ARGB4444 sheet read as 16-bit words (main.c map_marks_blob, 2 byte aligned): no table"),
]


class Control(unittest.TestCase):
    """the net must see a planted misalignment (the #491 shape) and must not see an aligned table"""

    def test_row_rule(self):
        self.assertTrue(lib.Table("conversations", 60674, 4).bad)    # a10 b28: 2 mod 4
        self.assertFalse(lib.Table("conversations", 60676, 4).bad)
        self.assertFalse(lib.Table("spawn_lists", 60674, 2).bad)     # a 2 byte table may sit on 2
        self.assertTrue(lib.Table("doubles", 4, 8).bad)
        self.assertFalse(lib.Table("memcpy only", 61, 1).bad)

    def test_stride_rule(self):
        self.assertTrue(lib.Table("rows of 6 B read as u32", 64, 4, stride=6).bad)    # an aligned start, but row 1 sits on 2 mod 4
        self.assertTrue(lib.Table("rows of 12 B read as double", 64, 8, stride=12).bad)
        self.assertFalse(lib.Table("rows of 12 B read as u32", 64, 4, stride=12).bad)
        self.assertFalse(lib.Table("rows of 6 B read as u16", 64, 2, stride=6).bad)

    def test_pin_rule(self):
        """a table off its file alignment passes only while the pinned source text is there"""
        ok = lib.Table("conversations", 60674, 4, pins=(("src/ai.c", "memcpy(copy, tables[8], copy_bytes);"),))
        gone = lib.Table("conversations", 60674, 4, pins=(("src/ai.c", "text that is not in ai.c, the copy was removed"),))
        self.assertTrue(ok.off_bad)
        self.assertFalse(ok.bad)
        self.assertTrue(gone.bad)

    def test_planted_dcb_section(self):
        import struct

        def dcb(chunks_at):
            body = bytearray(4096)
            body[0:4] = b"DCBS"
            struct.pack_into("<I", body, 4, 6)
            struct.pack_into("<7I", body, 8, 1, 1, 0, 0, 3, 0, 0)
            offs = [128, 160, chunks_at, 192, 224, 224, 224]
            struct.pack_into("<7I", body, 64, *offs)
            return SimpleNamespace(path=TESTS / "synthetic.dcb", data=bytes(body))
        planted = [t for t in blob_align_bsp.check_dcb(dcb(130)) if t.bad]
        clean = [t for t in blob_align_bsp.check_dcb(dcb(192)) if t.bad]
        self.assertTrue(planted, "a chunk table at 130 (2 mod 4) was not flagged")
        self.assertEqual(clean, [])

    @unittest.skipUnless((lib.ASSETS / "disc/a10/campaign/ai.bin").is_file(), "a10 ai.bin is not baked here")
    def test_ai_bin_shows_the_file_offsets(self):
        """the real a10 ai.bin has its conversations 2 mod 4 IN THE FILE (233 spawn lists, offset 60674): the row says so and passes only through the pinned copy in ai.c"""
        ctx = lib.Ctx(lib.ASSETS / "disc/a10/campaign/ai.bin", lib.ASSETS / "disc")
        rows = {t.name: t for t in blob_align_campaign.ai_bin_current(ctx)}
        conv = rows["conversations"]
        self.assertEqual(conv.offset % 4, 2, "a10 ai.bin changed: the file offset this control pins moved")
        self.assertTrue(conv.off_bad and conv.pinned and not conv.bad, "ai.c no longer copies the conversation tables (or the pin text moved): #491 is back")
        self.assertTrue([t for t in blob_align_campaign.ai_bin_pre491_HEAD(ctx) if t.bad], "the b28 layout of a10 ai.bin is no longer flagged: the net went blind")


@unittest.skipUnless(HAVE_DISC, "assets_build/disc is not baked here (the corpus tests SKIP, they do not pass)")
class Corpus(unittest.TestCase):
    results = {}

    @classmethod
    def setUpClass(cls):
        for name, mod in FAMILIES.items():
            cls.results[name] = lib.run([mod])

    def check(self, name):
        res = self.results[name]
        st = res.family_stats()
        print(f"\nblob align {name}: files {st['files']}, rows {st['rows']}, align 1 (byte / memcpy, never a finding) {st['align1']}, typed {st['typed']}, typed with a stride {st['typed_with_stride']},"
              f" pinned copies {len(res.pinned)}", flush=True)
        self.assertTrue(res.checked, f"{name}: no file matched: the corpus or the patterns moved")
        self.assertEqual(res.errors, [], f"{name}: a checker could not parse a file (format changed? update tests/blob_align_{name}.py)")
        big_empty = [(f, s) for f, s in res.zero_rows if s > STUB_BYTES]
        self.assertEqual(big_empty, [], f"{name}: a matched file of more than {STUB_BYTES} B produced no rows (a checker that sees nothing is not a pass)")
        self.assertEqual([(rel, t.name, t.offset, t.align, t.stride, t.loader) for rel, t in res.findings], [],
                         f"{name}: a table starts off the alignment of its element type, or its row size does not fit it (SH-4 address error): the converter must pad it")

    def test_bsp(self): self.check("bsp")
    def test_campaign(self): self.check("campaign")
    def test_models(self): self.check("models")
    def test_audio(self): self.check("audio")

    def test_coverage(self):
        """every baked file is matched by some checker, or is listed in NOT_COVERED"""
        unmatched = sorted(set.intersection(*[set(r.unmatched) for r in self.results.values()]))   # no family's checker took the file
        left = [f for f in unmatched if not any(re.search(rx, f) for rx, _why in NOT_COVERED)]
        covered = sum(len(r.checked) for r in self.results.values())
        print(f"\nblob align coverage: {covered} file checks; not covered on purpose: {len(unmatched) - len(left)} ({'; '.join(why for _rx, why in NOT_COVERED)})", flush=True)
        by = {}
        for f in left:
            by.setdefault(re.sub(r"[a-z]\d\d[a-z0-9_]*", "<bsp>", re.sub(r"^[^/]+/", "", f)), []).append(f)
        self.assertEqual({k: len(v) for k, v in sorted(by.items())}, {}, "baked files no checker looks at: add a checker or a NOT_COVERED line with the reason")


if __name__ == "__main__":
    unittest.main()

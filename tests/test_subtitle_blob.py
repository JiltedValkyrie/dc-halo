"""DCSB, the baked subtitle blob (tools/assets/subtitle_blob.py, docs/archive/feature/SUBTITLE_BLOB.md). Every text here is MADE UP: no real line is in the repository or in a test."""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import subtitle_blob as sb  # noqa: E402

FAKE = [
    dict(clip=1203, perm=0, speaker="FAKE ONE", text="Fake line alpha."),
    dict(clip=77, perm=0, speaker="FAKE TWO", text="Fake line beta,\nwith a break.", hold_ms=2500),
    dict(clip=77, perm=2, speaker="FAKE TWO", text="Fake line beta, third take."),
    dict(clip=77, perm=1, speaker="FAKE TWO", text="Fake line beta, second take."),
    dict(clip=4000, perm=0, speaker="FAKE ONE", text="Fake line gamma."),
    dict(clip=9, speaker=None, text="Fake line delta, no speaker."),
]
CYRILLIC = "Фальшивая строка бета, ёж Я"    # made up, Russian letters


class Format(unittest.TestCase):
    def test_header_and_sizes(self):
        blob = sb.pack(FAKE)
        magic, version, lang, count, nsp, zero, pool = sb.HEADER.unpack_from(blob)
        self.assertEqual((magic, version, lang, count, nsp, zero), (b"DCSB", 1, 0, 6, 2, 0))
        self.assertEqual(len(blob), 16 + 2 * nsp + 8 * count + pool)
        self.assertEqual(sb.HEADER.size, 16)
        self.assertEqual(sb.ENTRY.size, 8)

    def test_an_entry_is_clip_perm_speaker_text_hold(self):
        blob = sb.pack([dict(clip=0x1234, perm=5, speaker="S", text="Fake.", hold_ms=420)])
        clip, perm, speaker, text, hold = sb.ENTRY.unpack_from(blob, 16 + 2)
        self.assertEqual((clip, perm, speaker, hold), (0x1234, 5, 0, 42))
        self.assertEqual(text, len("S") + 1)                                      # the speaker name first, then the line

    def test_round_trip_sorted_by_clip_and_perm(self):
        d = sb.unpack(sb.pack(FAKE, "PT_BR"))
        self.assertEqual(d["language"], "PT_BR")
        self.assertEqual([(l["clip"], l["perm"]) for l in d["lines"]], [(9, 0), (77, 0), (77, 1), (77, 2), (1203, 0), (4000, 0)])
        by = {(l["clip"], l["perm"]): l for l in d["lines"]}
        self.assertEqual(by[(77, 0)]["text"], "Fake line beta,\nwith a break.")          # a break is one LF
        self.assertEqual(by[(77, 0)]["hold_ms"], 2500)
        self.assertEqual(by[(77, 2)]["text"], "Fake line beta, third take.")
        self.assertEqual(by[(1203, 0)]["speaker"], "FAKE ONE")
        self.assertIsNone(by[(9, 0)]["speaker"])
        self.assertEqual(by[(1203, 0)]["hold_ms"], 0)                                 # 0: the clip's own length
        self.assertEqual(d["speakers"], ["FAKE ONE", "FAKE TWO"])

    def test_a_repeated_line_shares_the_pool(self):
        one = sb.pack([dict(clip=1, speaker="S", text="Same."), dict(clip=2, speaker="S", text="Same.")])
        two = sb.pack([dict(clip=1, speaker="S", text="Same."), dict(clip=2, speaker="S", text="Other.")])
        self.assertLess(len(one), len(two))

    def test_latin1_text_is_one_byte_a_letter(self):
        text = "Façade café ão ÿ"                                  # made up, Latin-1 letters
        for lang in ("EN", "PT_BR"):
            blob = sb.pack([dict(clip=5, speaker="S", text=text)], lang)
            self.assertEqual(sb.unpack(blob)["lines"][0]["text"], text)
            self.assertIn(text.encode("latin-1") + b"\0", blob)                       # the pool holds the Latin-1 bytes, not UTF-8
            self.assertNotIn(text.encode("utf-8"), blob)

    def test_a_cyrillic_line_round_trips_in_cp1251(self):
        blob = sb.pack([dict(clip=8, perm=1, speaker="Бета", text=CYRILLIC)], "RU")
        d = sb.unpack(blob)
        self.assertEqual(d["language"], "RU")
        self.assertEqual(d["lines"][0]["text"], CYRILLIC)
        self.assertEqual(d["speakers"], ["Бета"])
        self.assertIn(CYRILLIC.encode("cp1251") + b"\0", blob)
        self.assertEqual(sb.lookup(blob, 8, 1)[1], CYRILLIC)
        self.assertEqual(len(blob), 16 + 2 + 8 + len("Бета") + 1 + len(CYRILLIC) + 1)   # one byte a letter

    def test_the_fold_is_per_code_page(self):
        # RU (cp1251) keeps the dashes, the guillemets and the degree sign (the subtitle font row draws them, convert_fonts.py SUBTITLE_RU_CHARS); the ellipsis is not in that row and folds
        ru = sb.unpack(sb.pack([dict(clip=1, text="Да – нет — «Тест» 90°…")], "RU"))["lines"][0]["text"]
        self.assertEqual(ru, "Да – нет — «Тест» 90°...")
        blob = sb.pack([dict(clip=1, text="–—«»°")], "RU")
        self.assertTrue(blob.endswith(b"\x96\x97\xab\xbb\xb0\x00"))                  # the cp1251 bytes of the font row's marks
        # EN and PT_BR (Latin-1): the dashes and the ellipsis fold as before
        for language in ("EN", "PT_BR"):
            self.assertEqual(sb.unpack(sb.pack([dict(clip=1, text="a – b — c…")], language))["lines"][0]["text"], "a - b - c...")

    def test_the_non_breaking_space_is_kept(self):   # names and number groups: byte 0xA0 in both pages, the game's wrap does not break on it
        for lang, page in (("EN", "latin-1"), ("PT_BR", "latin-1"), ("RU", "cp1251")):
            blob = sb.pack([dict(clip=1, text="Guilty Spark 25 000")], lang)
            self.assertIn("Guilty Spark 25 000".encode(page), blob)
            self.assertEqual(sb.unpack(blob)["lines"][0]["text"], "Guilty Spark 25 000")
        self.assertNotIn(" ", sb.FOLD)

    def test_typographic_marks_are_folded_and_other_letters_refused(self):
        d = sb.unpack(sb.pack([dict(clip=1, text="“Fake” – it’s…")]))
        self.assertEqual(d["lines"][0]["text"], '"Fake" - it\'s...')
        self.assertEqual(sb.unpack(sb.pack([dict(clip=1, text="ｆａｋｅ x")]))["lines"][0]["text"], "fake x")   # full width letters fold to plain ones
        with self.assertRaises(sb.SubtitleError) as ctx:
            sb.pack([dict(clip=1, text="Fake あ")], "EN")                         # a Japanese letter is not in Latin-1 (JP comes later, the BIOS font)
        self.assertIn("U+3042", str(ctx.exception))
        with self.assertRaises(sb.SubtitleError):
            sb.pack([dict(clip=1, text=CYRILLIC)], "EN")                              # Cyrillic needs the RU page

    def test_language_ids_are_lang_t_and_the_file_name_follows(self):
        for lang, ident in (("EN", 0), ("PT_BR", 1), ("RU", 2)):
            self.assertEqual(sb.pack([dict(clip=1, text="a")], lang)[4:6], bytes([1, ident]))
        self.assertEqual([sb.file_name(l) for l in ("EN", "PT_BR", "RU")], ["subtitles_en.bin", "subtitles_pt_br.bin", "subtitles_ru.bin"])
        with self.assertRaises(sb.SubtitleError):
            sb.file_name("JP")

    def test_lookup_is_a_binary_search_over_clip_and_perm(self):
        blob = sb.pack(FAKE)
        for e in FAKE:
            name, text, hold = sb.lookup(blob, e["clip"], e.get("perm", 0))
            self.assertEqual((name, text, hold), (e.get("speaker"), e["text"], e.get("hold_ms", 0)))
        for clip, perm in ((0, 0), (8, 0), (77, 3), (78, 0), (1203, 1), (4001, 0), (65535, 31)):
            self.assertIsNone(sb.lookup(blob, clip, perm))
        many = [dict(clip=i * 3, perm=p, speaker="S", text=f"Fake {i} {p}") for i in range(100) for p in range(3)]
        big = sb.pack(many)
        self.assertEqual(sb.lookup(big, 297, 2)[1], "Fake 99 2")
        self.assertIsNone(sb.lookup(big, 298, 0))

    def test_an_empty_blob_is_valid(self):
        d = sb.unpack(sb.pack([]))
        self.assertEqual((d["speakers"], d["lines"]), ([], []))
        self.assertIsNone(sb.lookup(sb.pack([]), 1))


class Permutations(unittest.TestCase):
    def test_perm_is_the_rank_by_pak_offset_not_the_tags_permutation_index(self):
        """dialogue_index.bin is sorted by (tag, pak offset) and dialogue.c picks entries[first + pick] in that order: the offsets here run AGAINST the permutation indices."""
        rows = [dict(tag=500, perm_index=0, offset=9000, clip="a"), dict(tag=500, perm_index=1, offset=64, clip="b"), dict(tag=500, perm_index=2, offset=4096, clip="c"),
                dict(tag=12, perm_index=0, offset=128, clip="d")]
        ranked = sb.perm_order(rows)
        self.assertEqual([(r["tag"], r["perm_rank"], r["clip"]) for r in ranked], [(12, 0, "d"), (500, 0, "b"), (500, 1, "c"), (500, 2, "a")])   # b (index 1) comes first: its offset is lowest

    def test_two_permutations_at_one_offset_are_refused(self):
        with self.assertRaises(sb.SubtitleError):
            sb.perm_order([dict(tag=1, offset=32, clip="a"), dict(tag=1, offset=32, clip="b")])


class Refusals(unittest.TestCase):
    def test_bad_input(self):
        with self.assertRaises(sb.SubtitleError):
            sb.pack([dict(clip=1, perm=0, text="a"), dict(clip=1, perm=0, text="b")])        # the same (clip, perm) twice
        sb.pack([dict(clip=1, perm=0, text="a"), dict(clip=1, perm=1, text="b")])             # another permutation of the clip is fine
        with self.assertRaises(sb.SubtitleError):
            sb.pack([dict(clip=1, perm=32, text="a")])                                       # OpenCE's 32 random permutations: 0..31
        with self.assertRaises(sb.SubtitleError):
            sb.pack([dict(clip=70000, text="a")])
        with self.assertRaises(sb.SubtitleError):
            sb.pack([dict(clip=1, text="a\0b")])
        with self.assertRaises(sb.SubtitleError):
            sb.pack([dict(clip=1, text="a")], "XX")
        with self.assertRaises(sb.SubtitleError):
            sb.pack([dict(clip=i, speaker=f"S{i}", text="a") for i in range(255)])
        with self.assertRaises(sb.SubtitleError):
            sb.pack([dict(clip=i, text="x" * 600 + str(i)) for i in range(120)])             # a text offset past 65,535

    def test_more_entries_than_the_u16_count_holds_is_a_subtitle_error(self):
        sb.pack([dict(clip=c, text="a") for c in range(65535)])                             # 65,535 is the most
        with self.assertRaises(sb.SubtitleError):
            sb.pack([dict(clip=c, text="a") for c in range(65536)])                         # not a struct.error

    def test_a_damaged_blob_is_refused_with_subtitle_error(self):
        blob = sb.pack(FAKE)
        for bad in (blob[:10], b"XXXX" + blob[4:], blob + b"\0", blob[:-1]):
            with self.assertRaises(sb.SubtitleError):
                sb.unpack(bad)
        swapped = bytearray(blob)
        a, b = 16 + 4, 16 + 4 + 8
        swapped[a:a + 8], swapped[b:b + 8] = bytes(blob[b:b + 8]), bytes(blob[a:a + 8])
        with self.assertRaises(sb.SubtitleError):
            sb.unpack(bytes(swapped))                                                       # entries out of order
        bad_speaker = bytearray(blob)
        bad_speaker[16 + 4 + 3] = 9
        with self.assertRaises(sb.SubtitleError):
            sb.unpack(bytes(bad_speaker))
        bad_lang = bytearray(blob)
        bad_lang[5] = 9
        with self.assertRaises(sb.SubtitleError):
            sb.unpack(bytes(bad_lang))
        bad_perm = bytearray(blob)
        bad_perm[16 + 4 + 2] = 40
        with self.assertRaises(sb.SubtitleError):
            sb.unpack(bytes(bad_perm))

    def test_a_byte_the_code_page_lacks_raises_subtitle_error_not_a_codec_error(self):
        blob = bytearray(sb.pack([dict(clip=1, text="abc")], "RU"))
        blob[-4] = 0x98                                                                     # CP1251 has no 0x98
        with self.assertRaises(sb.SubtitleError):
            sb.unpack(bytes(blob))


class Selection(unittest.TestCase):
    def row(self, clip, cls, score, words, approved=0):
        return dict(clip=clip, cls=cls, score=score, words=words, approved=approved)

    def test_a_tie_of_90_and_3_words_or_what_a_human_approved(self):
        rows = [self.row("a", "tie", 100, 8), self.row("b", "tie", 89.9, 8), self.row("c", "tie", 100, 2), self.row("d", "ambiguous", 95, 9), self.row("e", "unsure", 60, 5),
                self.row("f", "noline", 0, 0), self.row("g", "excluded", 100, 9, approved=1), self.row("h", "unsure", 60, 5, approved=1), self.row("i", "tie", 100, 2, approved=1)]
        kept, dropped = sb.select_ties(rows)
        self.assertEqual([r["clip"] for r in kept], ["a", "h", "i"])                        # an excluded clip is never used, even when marked approved
        self.assertEqual(dropped, 6)
        kept, _ = sb.select_ties(rows, approved={"b", "e"})
        self.assertEqual([r["clip"] for r in kept], ["a", "b", "e", "h", "i"])


class Sizes(unittest.TestCase):
    def test_the_size_is_header_speakers_entries_and_text(self):
        rows = [dict(clip=i, speaker="SPEAKER", text=(f"{i:02d}" + "x" * 69)) for i in range(70)]    # 71 byte lines, all different
        n = sb.size_of(rows)
        self.assertEqual(n, 16 + 2 * 1 + 8 * 70 + (len("SPEAKER") + 1) + 70 * 72)                    # a 70 line level is about 5.6 KB
        self.assertLess(n, 6 * 1024)


if __name__ == "__main__":
    unittest.main()

"""#344: the OUTPOST story by language. Its texts are blob S rows of src/lang_en.json (tools/lang_strings.py); a translation's rows pack the same image in its code page
(tools/assets/outpost_story.py story_bytes_lang, staged as lang_<code>_story.bin); the STORY pages and the reader open it in place of outpost_story.bin (src/lang.c lang_story_load)."""
import json
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import lang_strings as ls   # noqa: E402
import outpost_story as ost   # noqa: E402


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


class StoryRows(unittest.TestCase):
    def test_every_story_text_is_an_s_row(self):
        rows = {r["text"]: r for r in ls.load() if not r.get("ctx")}
        texts = ost.story_texts()
        self.assertGreater(len(texts), 1500)
        for t in texts:
            self.assertIn(t, rows)
            self.assertIn("S", rows[t].get("blob", "M"))
        self.assertIn("SCAVENGERS BOARDED THE AUTUMN'S BOW.", texts)   # a briefing line (the card's order)
        self.assertIn("THE MESS HALL IS OURS AGAIN.", texts)   # a debrief line

    def test_english_image_unchanged(self):   # the English image is packed as before (ASCII)
        self.assertEqual(ost.pack(ost.load(ost.DEFAULT_DIR)), ost.story_bytes())

    def test_translated_image(self):
        en = ost.story_bytes()
        ru = json.loads(read("src/lang_ru.json"))
        problems = []
        img = ost.story_bytes_lang(ru, ls.CODEPAGES["ru"], problems)
        self.assertEqual(problems, [])
        self.assertEqual(img[:4], b"OST2")
        self.assertEqual(struct.unpack_from("<HH", img, 4), struct.unpack_from("<HH", en, 4))   # the same entries and lines: the reader's ids and counts hold
        row = next(r for r in ru["strings"] if r["text"] in set(ost.story_texts()) and not r.get("ctx"))
        self.assertIn(row["tr"].encode("cp1251") + b"\0", img)
        self.assertEqual(ost.story_bytes_lang({"strings": []}, "latin-1"), b"")   # no story row: no file

    def test_a_bad_row_stays_english(self):
        line = "CLEAR THE MESS HALL. TAKE NOTHING."
        bad = {"strings": [{"text": line, "tr": "X" * 39}]}
        with self.assertRaises(ost.StoryError):
            ost.story_bytes_lang(bad, "latin-1")
        problems = []
        img = ost.story_bytes_lang(bad, "latin-1", problems)
        self.assertEqual(len(problems), 1)
        self.assertIn(line.encode("ascii") + b"\0", img)

    def test_check_tr(self):
        ost.check_tr("Yes, {SIR}.", "Sim, {SIR}.", 34, "latin-1")
        for en, tr, page in (("Yes, {SIR}.", "Sim.", "latin-1"),              # a placeholder lost
                             ("a | b | c | d", "a | b | c", "latin-1"),       # a pick field lost
                             ("a | | c | d", "a | b | c | d", "latin-1"),     # an empty answer filled
                             ("HOLD IT.", "Держите.", "latin-1"),              # not in the code page
                             ("HOLD IT.", "X" * 35, "latin-1")):              # too wide
            with self.assertRaises(ost.StoryError):
                ost.check_tr(en, tr, 34, page)


class StoryWiring(unittest.TestCase):
    def test_stage(self):
        bm = read("tools/assets/build_map.py")
        self.assertIn('outpost_story.story_bytes_lang(tr, lang_strings.CODEPAGES[lang], problems)', bm)
        self.assertIn('f"lang_{code}_story.bin"', bm)

    def test_loaders(self):
        lang = read("src/lang.c")
        self.assertIn('"/cd/lang_%s_story.bin"', lang)
        self.assertIn("if (lang_now == LANG_EN || !lang_slots[LANG_BLOB_M].owned) return NULL;", lang)
        self.assertIn("lang_free_ram() >= (size_t)n + LANG_RAM_FLOOR", lang)
        self.assertIn("(data = malloc((size_t)n))", lang)   # the buffer is the file's own size (any language: PT 55,342 B, RU 52,269 B, EN 54,375 B), never the English size
        self.assertIn("OST_MAX_LINES", read("src/outpost_story.h"))   # the document's line table is fixed; a translation keeps the line counts (test_translated_image)
        main = read("src/main.c")
        sync = main.split("static void story_sync(menu_t *m) {")[1].split(chr(10) + "}")[0]
        self.assertLess(sync.index("lang_story_load(&n)"), sync.index("outpost_file_load(OST_FILE, &n)"))   # the translation first, English when the disc has none
        self.assertIn("level_outpost_reader_tr(NULL);", main)
        level = read("src/level.c")
        self.assertIn("if (reader_tr_doc && lang_level_text()) doc = reader_tr_doc;", level)   # the reader: only when the HUD atlas draws the letters


if __name__ == "__main__":
    unittest.main()

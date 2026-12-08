"""The Japanese text (subtitles, speaker names, menu, HUD and tag rows) holds common kanji only: a kanji outside the 2,136 Joyo list is written in kana, word by word
(tools/assets/ja_fallback_readings.json, tools/lang_strings.py ja_fold). No table, pak or glyph file, and so none of the level's 64 glyph slots, carries such a kanji."""
import json
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import lang_strings as ls  # noqa: E402

JOYO = set(json.loads((ROOT / "tools" / "assets" / "joyo_kanji.json").read_text(encoding="utf-8"))["joyo"])
FALLBACK = json.loads((ROOT / "tools" / "assets" / "ja_fallback_readings.json").read_text(encoding="utf-8"))
SUBTITLES = ROOT / "assets_editable" / "subtitles" / "ja"
MAPS = sorted(p.stem for p in SUBTITLES.glob("*.json"))


def is_kanji(ch):
    return "一" <= ch <= "鿿" or "𠀀" <= ch <= "𪛟" or "㐀" <= ch <= "䶿" or "豈" <= ch <= "﫿"


def outside(text):
    return sorted({ch for ch in text if is_kanji(ch) and ch not in JOYO})


def english():
    return ls.load_all()


class List(unittest.TestCase):
    def test_the_joyo_list_is_the_2136_characters(self):
        self.assertEqual(len(JOYO), 2136)
        self.assertTrue(all(is_kanji(c) for c in JOYO))

    def test_a_form_replaces_a_kanji_outside_the_list_and_adds_none(self):
        self.assertGreater(len(FALLBACK["forms"]), 80)
        for f in FALLBACK["forms"]:
            self.assertTrue(outside(f["old"]), f"{f['old']} holds no kanji outside the list")
            self.assertEqual(outside(f["new"]), [], f"{f['new']} still holds one")
            self.assertNotEqual(f["old"], f["new"])

    def test_the_longest_form_goes_first(self):
        forms = ls._ja_forms()
        self.assertEqual([len(s) for s, _ in forms], sorted((len(s) for s, _ in forms), reverse=True))
        self.assertEqual(ls.ja_fold("怯えている"), "こわがっている")   # the whole word, not 怯える swapped inside it
        self.assertEqual(ls.ja_fold("殺戮レポート"), "虐殺レポート")
        self.assertEqual(ls.ja_fold("戻る"), "戻る")
        self.assertEqual(ls.ja_fold("伍長階級"), "ランク")

    def test_a_form_is_a_whole_word_and_swaps_to_its_new_text(self):
        """A form is the word as the line has it (嬉しいぞ -> うれしいぞ): an い-adjective is never left split into a kanji stem and a kana ending."""
        forms = FALLBACK["forms"]
        for f in forms:
            inner = [g for g in forms if g is not f and g["old"] in f["old"] and g["old"] != f["old"]]
            if not inner:
                self.assertEqual(ls.ja_fold(f["old"]), f["new"])
        self.assertEqual(ls.ja_fold("嬉しいぞ"), "うれしいぞ")
        text = "".join(f["new"] for f in forms)
        self.assertNotIn("嬉", text)

    def test_the_credit_is_in_the_file(self):
        notice = (ROOT / "third_party" / "edrdg" / "NOTICE.md").read_text(encoding="utf-8")
        self.assertIn("EDRDG", notice)
        self.assertIn("CC BY-SA 4.0", notice)


class Text(unittest.TestCase):
    def test_no_subtitle_or_speaker_keeps_a_kanji_outside_the_list(self):
        for m in MAPS:
            for r in json.loads((SUBTITLES / f"{m}.json").read_text(encoding="utf-8")):
                for key in ("ja", "speaker_ja"):
                    self.assertEqual(outside(ls.ja_fold(r.get(key) or "")), [], f"{m} {key}: {r.get(key)}")

    def test_no_hud_or_tag_row_keeps_one(self):
        for m in MAPS:
            for t in ls.ja_level_text(m):
                self.assertEqual(outside(t), [], f"{m}: {t}")

    def test_the_charset_has_the_kana_the_fold_makes(self):
        tr = json.loads((ROOT / "src" / "lang_ja.json").read_text(encoding="utf-8"))
        charset = set(ls.ja_charset(tr, ls.ja_subtitle_text()))
        for r in tr["strings"]:
            self.assertTrue({ch for ch in ls.ja_fold(r["tr"]) if ord(ch) > 126} <= charset, r["tr"])

    def test_every_table_is_folded_the_menu_included(self):
        tr = json.loads((ROOT / "src" / "lang_ja.json").read_text(encoding="utf-8"))
        en = english()
        charset = ls.ja_charset(tr, ls.ja_subtitle_text())
        for blob in ("M", "H"):
            data = ls.bake(en, tr, "ja", blob)
            count, size = struct.unpack_from("<II", data, 4)
            texts = data[12 + 8 * count:12 + 8 * count + size]
            chars, i = set(), 0
            while i < len(texts):
                if texts[i] >= 0x80:
                    chars.add(charset[((texts[i] & 0x7F) << 7) | (texts[i + 1] & 0x7F)])
                    i += 2
                else:
                    i += 1
            self.assertEqual(outside("".join(chars)), [], blob)


class GlyphFiles(unittest.TestCase):
    def test_no_map_asks_the_glyph_file_for_a_kanji_outside_the_list(self):
        import convert_subtitles as cs
        import subtitle_blob as sb
        charset = sb._ja_charset()
        for m in MAPS:
            ids = cs.ja_glyph_ids(cs.read_rows(SUBTITLES / f"{m}.json", "JA"), m)
            self.assertEqual(outside("".join(charset[i] for i in ids)), [], m)

    def test_the_glyph_file_of_a_map_holds_none(self):
        try:
            import convert_fonts as cf
            import PIL  # noqa: F401
        except ImportError:
            self.skipTest("needs the font tools")
        if not cf.PLEX_JP.is_file():
            self.skipTest("needs the Japanese font")
        import convert_subtitles as cs
        import subtitle_blob as sb
        charset = sb._ja_charset()
        data = cs.ja_glyph_file(cs.read_rows(SUBTITLES / "a10.json", "JA"), "a10")
        self.assertEqual(data[:4], b"DCJG")
        count = struct.unpack_from("<I", data, 4)[0]
        ids = [struct.unpack_from("<H", data, 16 + 8 * i)[0] for i in range(count)] if count else []
        self.assertGreater(count, 400)
        self.assertEqual(outside("".join(charset[i] for i in ids if i < len(charset))), [])


if __name__ == "__main__":
    unittest.main()

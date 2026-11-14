"""The subtitle bake from the committed translations (tools/assets/convert_subtitles.py, F-SUBTITLES-BAKE). Every text is MADE UP; the audio manifest and dialogue index are tiny fakes."""
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_subtitles as cs  # noqa: E402
import subtitle_blob as sb  # noqa: E402

BS = chr(92)
ENTRY = struct.Struct("<IIIIHBBHHII")


def manifest(rows):
    """rows: (folder, clip, tag, perm, offset)."""
    return {"entries": [{"sound": "sound" + BS + "dialog" + BS + f + BS + c, "tag": t, "perm": p, "offset": o} for f, c, t, p, o in rows]}


def index(rows):
    """rows: (tag, offset): the DCDL index sorted by (tag, offset)."""
    rows = sorted(rows)
    return struct.pack("<4s5I", b"DCDL", 4, len(rows), 0, ENTRY.size, 0) + b"".join(ENTRY.pack(t, o, 0, 0, 0, 0, 0, 0, 0, 0, 0) for t, o in rows)


# tag 10 has two permutations (pak offsets 900 and 100: perm rank 1 and 0), tag 11 one
MANIFEST = manifest([("x10", "line_a", 10, "line_a", 900), ("x10", "line_a", 10, "line_b", 100), ("x10", "line_c", 11, "line_c", 50)])
INDEX = index([(10, 900), (10, 100), (11, 50)])
ROWS = [
    {"folder": "x10", "clip": "line_a", "tag": "10", "perm_name": "line_a", "speaker": "Cap", "en": "Made up line one", "speaker_ru": "Kap", "ru": "Привет"},
    {"folder": "x10", "clip": "line_a", "tag": 10, "perm_name": "line_b", "speaker": "Cap", "en": "Made up line two", "speaker_ru": "Kap", "ru": "Пока"},
    {"folder": "x10", "clip": "line_c", "tag": 11, "speaker": "Cortana", "en": "Made up line three", "speaker_ru": "Kor", "ru": "Да"},
]


class Bake(unittest.TestCase):
    def tree(self, tmp, rows=ROWS, languages=("en", "ru")):
        src, out = Path(tmp) / "src", Path(tmp) / "out"
        (out / "a30" / "audio").mkdir(parents=True)
        (out / "a30" / "audio" / "audio_manifest.json").write_text(json.dumps(MANIFEST), encoding="utf-8")
        (out / "a30" / "audio" / "dialogue_index.bin").write_bytes(INDEX)
        for code in languages:
            (src / code).mkdir(parents=True)
            (src / code / "a30.json").write_text(json.dumps(rows), encoding="utf-8")
        return src, out

    def run_bake(self, src, out, languages="en,ru"):
        return cs.main(["--map", "a30", "--languages", languages, "--source", str(src), "--out", str(out)])

    def test_the_blob_is_keyed_by_tag_and_pak_offset_rank(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, out = self.tree(tmp)
            self.assertEqual(self.run_bake(src, out), 0)
            blob = (out / "a30" / "subtitles_en.bin").read_bytes()
            self.assertEqual(sb.lookup(blob, 10, 1), ("Cap", "Made up line one", 0))   # offset 900 is the second in the index order
            self.assertEqual(sb.lookup(blob, 10, 0), ("Cap", "Made up line two", 0))
            self.assertEqual(sb.lookup(blob, 11, 0)[1], "Made up line three")

    def test_each_language_has_its_own_text_speaker_and_code_page(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, out = self.tree(tmp)
            self.run_bake(src, out)
            ru = (out / "a30" / "subtitles_ru.bin").read_bytes()
            self.assertEqual(ru[5], 2)                                                  # header language: lang_t RU
            self.assertIn("Привет".encode("cp1251"), ru)    # a Cyrillic line in cp1251
            self.assertEqual(sb.lookup(ru, 10, 1)[0], "Kap")                            # speaker_ru

    def test_byte_stable(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, out = self.tree(tmp)
            self.run_bake(src, out)
            first = (out / "a30" / "subtitles_ru.bin").read_bytes()
            self.run_bake(src, out)
            self.assertEqual((out / "a30" / "subtitles_ru.bin").read_bytes(), first)

    def test_a_row_the_build_does_not_hold_stops_naming_it(self):
        for change, text in (({"tag": 99}, "x10/line_a (tag 99)"), ({"folder": "x99"}, "x99/line_a"), ({"perm_name": "nope"}, "x10/line_a (tag 10)")):
            with self.subTest(change=change), tempfile.TemporaryDirectory() as tmp:
                rows = [dict(ROWS[0], **change)] + ROWS[1:]
                src, out = self.tree(tmp, rows)
                with self.assertRaises(SystemExit) as raised:
                    self.run_bake(src, out, "en")
                self.assertIn(text, str(raised.exception))
                self.assertFalse((out / "a30" / "subtitles_en.bin").exists())          # nothing half written

    def test_a_multi_permutation_row_without_perm_name_is_found_by_its_perm_index(self):
        # the translators' CSV has the 0-based perm of the manifest's own order for the clip, not the manifest's name
        rows = [{"folder": "x10", "clip": "line_a", "tag": 10, "perm": 0, "speaker": "Cap", "en": "First in the manifest"},
                {"folder": "x10", "clip": "line_a", "tag": 10, "perm": 1, "speaker": "Cap", "en": "Second in the manifest"}]
        with tempfile.TemporaryDirectory() as tmp:
            src, out = self.tree(tmp, rows, ("en",))
            self.run_bake(src, out, "en")
            blob = (out / "a30" / "subtitles_en.bin").read_bytes()
            self.assertEqual(sb.lookup(blob, 10, 1)[1], "First in the manifest")    # manifest entry 0 is at pak offset 900, rank 1
            self.assertEqual(sb.lookup(blob, 10, 0)[1], "Second in the manifest")
            rows[1]["perm"] = 5
            (src / "en" / "a30.json").write_text(json.dumps(rows), encoding="utf-8")
            with self.assertRaises(SystemExit) as raised:
                self.run_bake(src, out, "en")
            self.assertIn("0 permutations match", str(raised.exception))

    def test_two_rows_for_one_permutation_stop(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, out = self.tree(tmp, ROWS + [dict(ROWS[0])])
            with self.assertRaises(SystemExit) as raised:
                self.run_bake(src, out, "en")
            self.assertIn("claimed by", str(raised.exception))

    def test_a_character_the_code_page_lacks_stops(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, out = self.tree(tmp, [dict(ROWS[0], en="Made up 中 line")] + ROWS[1:])
            with self.assertRaises(SystemExit) as raised:
                self.run_bake(src, out, "en")
            self.assertIn("is not in latin-1", str(raised.exception))

    def test_no_file_bakes_nothing_and_removes_its_own_older_output(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, out = self.tree(tmp, languages=("en",))
            (out / "a30" / "subtitles_pt_br.bin").write_bytes(b"older")
            self.assertEqual(self.run_bake(src, out, "en,pt_br"), 0)
            self.assertTrue((out / "a30" / "subtitles_en.bin").is_file())
            self.assertFalse((out / "a30" / "subtitles_pt_br.bin").exists())
            self.assertTrue((out / "a30" / "audio" / "dialogue_index.bin").is_file())     # nothing else touched

    def test_a_missing_dialogue_step_says_what_to_run(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, out = self.tree(tmp)
            (out / "a30" / "audio" / "dialogue_index.bin").unlink()
            with self.assertRaises(SystemExit) as raised:
                self.run_bake(src, out, "en")
            self.assertIn("run the audio and dialogue steps", str(raised.exception))

    def test_a_row_without_text_or_tag_stops(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, out = self.tree(tmp, [dict(ROWS[0], en="")] + ROWS[1:])
            with self.assertRaises(SystemExit) as raised:
                self.run_bake(src, out, "en")
            self.assertIn("no text", str(raised.exception))

    def test_the_step_is_in_the_tables_after_dialogue(self):
        text = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        self.assertIn('order[at:at] = ["stitch-music", "dialogue", "subtitles"]', text)
        a10 = text[text.index("A10_STEPS = {"):]
        self.assertLess(a10.index('"dialogue":'), a10.index('"subtitles":'))
        self.assertLess(a10.index('"subtitles":'), a10.index('"campaign-runtime":'))
        self.assertIn('"subtitles": "P2a"', text)

    def test_the_bake_knows_no_translation_source_but_ours(self):
        text = (ROOT / "tools" / "assets" / "convert_subtitles.py").read_text(encoding="utf-8").lower()
        for word in ("mcc", "steam", "master chief"):
            self.assertNotIn(word, text)


if __name__ == "__main__":
    unittest.main()

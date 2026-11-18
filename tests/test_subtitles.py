"""F-SUBTITLES (Refs #327): src/subtitles.c's reader of the DCSB blob (docs/archive/feature/SUBTITLE_BLOB.md) against made-up blobs from tools/assets/subtitle_blob.py
(every check the format note asks of the C reader), its lookup and its wrap on the host; the dialogue hook, the level wiring and the font rows by source and by bake."""
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import subtitle_blob as sb  # noqa: E402

LINES = [   # made-up text, nothing from any game
    dict(clip=7, perm=0, text="Made-up line one.", speaker="Pilot"),
    dict(clip=7, perm=2, text="Another made-up line.", hold_ms=1500),
    dict(clip=300, perm=1, text="Third test line\nits second part", speaker="Crew"),
]


def source(name):
    return (ROOT / name).read_text(encoding="utf-8")


def body(text, head):
    start = text.index(head)
    depth = 0
    for i in range(text.index("{", start), len(text)):
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        if not depth:
            return text[start:i + 1]
    raise AssertionError(head)


class HostReader(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cls.cc:
            raise unittest.SkipTest("no host C compiler")
        cls.tmp = tempfile.TemporaryDirectory(prefix="subs-", ignore_cleanup_errors=True)
        cls.dir = Path(cls.tmp.name)
        cls.exe = cls.dir / "subtitles_test.exe"
        subprocess.run([cls.cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/subtitles_test.c"), str(ROOT / "src/subtitles.c"),
                        "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_check(self, blob, language=0, *keys):
        path = self.dir / "blob.bin"
        path.write_bytes(bytes(blob))
        args = [str(self.exe), "check", str(path), str(language)] + [str(k) for key in keys for k in key]
        return subprocess.run(args, capture_output=True, check=True).stdout.decode("latin-1").splitlines()

    def wrap(self, width, prefix, text):
        return subprocess.run([str(self.exe), "wrap", str(width), str(prefix), text], capture_output=True, text=True, check=True).stdout.splitlines()

    def test_good_blob_finds_every_line_and_nothing_else(self):
        out = self.run_check(sb.pack(LINES), 0, (7, 0), (7, 2), (300, 1), (7, 1), (8, 0), (300, 0), (0, 0), (7, 32))
        self.assertEqual(out[0], "OK 3 2 0")
        self.assertEqual(out[1:], ["FOUND Pilot|0|Made-up line one.", "FOUND -|1500|Another made-up line.", "FOUND Crew|0|Third test line", "its second part",
                                   "NONE", "NONE", "NONE", "NONE", "NONE"])

    def test_a_python_lookup_and_the_c_lookup_agree(self):
        blob = sb.pack(LINES)
        for e in LINES:
            speaker, text, hold = sb.lookup(blob, e["clip"], e["perm"])
            out = self.run_check(blob, 0, (e["clip"], e["perm"]))
            self.assertEqual("\n".join(out[1:]), f"FOUND {speaker or '-'}|{hold}|{text}")

    def test_an_empty_blob_is_good_and_finds_nothing(self):
        self.assertEqual(self.run_check(sb.pack([]), 0, (7, 0)), ["OK 0 0 0", "NONE"])

    def test_russian_text_needs_the_row(self):
        blob = sb.pack([dict(clip=5, perm=0, text="Тест один.", speaker="Пилот")], "RU")
        out = self.run_check(blob, 2, (5, 0))
        self.assertEqual(out[0], "OK 1 1 1")
        self.assertEqual(out[1].encode("latin-1"), "FOUND Пилот|0|Тест один.".encode("cp1251"))
        self.assertEqual(self.run_check(blob, 0)[0], "BAD another language")

    def bad(self, blob, language=0):
        out = self.run_check(blob, language)
        self.assertTrue(out[0].startswith("BAD "), out)
        return out[0][4:]

    def test_every_check_the_format_asks(self):
        good = bytearray(sb.pack(LINES))
        count, speakers, pool = struct.unpack_from("<HH", good, 6) + struct.unpack_from("<I", good, 12)
        entries = 16 + 2 * speakers
        self.assertIn("size", self.bad(good[:-1]))                       # count against the blob size
        self.assertIn("size", self.bad(good + b"\0"))
        b = bytearray(good); struct.pack_into("<H", b, 6, count + 1); self.assertIn("size", self.bad(b))
        self.assertIn("DCSB", self.bad(b"DCSX" + good[4:]))
        b = bytearray(good); b[4] = 2; self.assertIn("version", self.bad(b))
        self.assertIn("language", self.bad(good, 1))
        b = bytearray(good); struct.pack_into("<H", b, 10, 1); self.assertIn("reserved", self.bad(b))
        b = bytearray(good); b[-1] = ord("x"); self.assertIn("NUL", self.bad(b))
        b = bytearray(good); struct.pack_into("<H", b, entries + 4, pool); self.assertIn("text offset", self.bad(b))       # text offset < pool
        b = bytearray(good); struct.pack_into("<H", b, 16, pool); self.assertIn("speaker offset", self.bad(b))
        b = bytearray(good); b[entries + 3] = speakers; self.assertIn("speaker index", self.bad(b))
        b = bytearray(good); b[entries + 8 * 2 + 2] = 32; self.assertIn("31", self.bad(b))
        b = bytearray(good); b[entries:entries + 8], b[entries + 8:entries + 16] = good[entries + 8:entries + 16], good[entries:entries + 8]
        self.assertIn("sorted", self.bad(b))
        b = bytearray(good); b[entries + 8:entries + 16] = good[entries:entries + 8]; self.assertIn("sorted", self.bad(b))   # a key twice
        self.assertIn("DCSB", self.bad(good[:10]))

    def test_wrap(self):
        self.assertEqual(self.wrap(100, 0, "aaa bbb ccc"), ["80 aaa bbb ccc"])
        self.assertEqual(self.wrap(50, 0, "aaa bbb ccc"), ["24 aaa", "24 bbb"])        # two lines at most, the rest dropped
        self.assertEqual(self.wrap(400, 0, "aa\nbb"), ["16 aa", "16 bb"])                # LF breaks
        self.assertEqual(self.wrap(60, 40, "aaa bbb"), ["64 aaa", "24 bbb"])            # the speaker's prefix counts on line 0; a first word stays
        self.assertEqual(self.wrap(10, 0, "abcdef"), ["48 abcdef"])
        self.assertEqual(self.wrap(400, 0, ""), [])
        self.assertEqual(self.wrap(52, 0, "aaa bbb"), ["52 aaa bbb"])                   # exactly the width fits
        nb = self.wrap(60, 0, "aaa bbb\u00a0ccc ddd")   # a non-breaking space never breaks: the pair goes down together (the rest is a third line, dropped here)
        self.assertEqual([nb[0], nb[1][:6], nb[1][-3:], len(nb)], ["24 aaa", "56 bbb", "ccc", 2])   # the byte itself prints in the console's code page: not compared

    def pages(self, width, prefix, ms, text):
        return subprocess.run([str(self.exe), "pages", str(width), str(prefix), str(ms), text], capture_output=True, text=True, check=True).stdout.splitlines()

    def test_pages(self):   # a row a page: <the hold left when it turns, 0 the last>|<line>/<line>; 8 px a byte, 4 a space
        self.assertEqual(self.pages(400, 0, 1000, "aaa bbb"), ["0|aaa bbb"])                                  # a short text: one page, as before
        self.assertEqual(self.pages(120, 0, 6000, "aaa bbb ccc ddd eee fff ggg hhh iii jjj kkk lll mmm"),     # no sentence end: filled pages, nothing dropped
                         ["2236|aaa bbb ccc ddd/eee fff ggg hhh", "0|iii jjj kkk/lll mmm"])                               # (v3: a one-word second line takes a word from the first)
        self.assertEqual(self.pages(120, 0, 6000, "aaa bbb ccc ddd. eee fff ggg hhh iii jjj kkk lll"),        # a sentence end at the first line's end: the page stops there
                         ["3875|aaa bbb ccc ddd.", "0|eee fff ggg hhh/iii jjj kkk lll"])
        self.assertEqual(self.pages(120, 0, 6000, 'aaa bbb ccc "ddd!" eee fff ggg hhh iii jjj kkk lll'),      # ... in the second line, a closing quote after the mark
                         ['3720|aaa bbb/ccc "ddd!"', "0|eee fff ggg hhh/iii jjj kkk lll"])
        self.assertEqual(self.pages(120, 0, 6000, "aaa bbb. ccc ddd eee fff ggg hhh iii jjj kkk lll"),        # under half a page: the sentence end is passed, the page fills
                         ["1875|aaa bbb. ccc ddd/eee fff ggg hhh", "0|iii jjj kkk lll"])
        self.assertEqual(self.pages(120, 0, 6000, "aaa bbb ccc. ddd eee fff ggg hhh iii jjj kkk lll"),        # v2: a sentence end in the first line past 60 % of the width: a one-line page
                         ["4375|aaa bbb ccc.", "2375|ddd eee fff ggg", "0|hhh iii jjj/kkk lll"])
        self.assertEqual(self.pages(120, 0, 6000, "aaa bbb ccc ddd eee fff, ggg hhh iii jjj kkk lll mmm"),    # v2: no sentence end: after a comma in the second half of the second line
                         ["3116|aaa bbb ccc ddd/eee fff,", "0|ggg hhh iii jjj/kkk lll mmm"])
        self.assertEqual(self.pages(120, 0, 6000, "aaa bbb ccc ddd eee, fff ggg hhh iii jjj kkk lll mmm"),    # ... a comma in its first half is passed: the page fills
                         ["2193|aaa bbb ccc ddd/eee, fff ggg hhh", "0|iii jjj kkk/lll mmm"])
        self.assertEqual(self.pages(120, 0, 6000, "aaa bbb ccc ddd eee fff ggg hhh iii jjj"),                 # v3: a last page under half a line: the page before gives up its second line to it
                         ["3539|aaa bbb ccc ddd", "0|eee fff ggg hhh/iii jjj"])
        self.assertEqual(self.pages(120, 0, 6000, "aaa bbb ccc ddd eee"), ["0|aaa bbb ccc/ddd eee"])          # v3: the one-word second line, on a text of one page too
        self.assertEqual(self.pages(120, 0, 6000, "aaa bbb cccccc ddddddddddd"), ["0|aaa bbb cccccc/ddddddddddd"])   # v4: not when the two words would pass the width (48 + 4 + 88 px > 120)
        self.assertEqual(self.pages(120, 0, 6000, "aaa bbb ccc dddddddddd"), ["0|aaa bbb/ccc dddddddddd"])           # ... exactly fitting (24 + 4 + 80 = 108 <= 120) it moves
        self.assertEqual(self.pages(120, 0, 6000, "aaa bbb ccc ddd eee fff ggg 25 iii jjj kkk lll"),          # a number goes with the word after it
                         ["2348|aaa bbb ccc ddd/eee fff ggg", "0|25 iii jjj/kkk lll"])
        self.assertEqual(self.pages(120, 40, 6000, "aaa bbb ccc ddd eee fff ggg hhh iii jjj"),                # the speaker's prefix: the first page only
                         ["1693|aaa bbb ccc/ddd eee fff ggg", "0|hhh iii jjj"])
        self.assertEqual(self.pages(10, 0, 900, "abcdefgh ijklmnop qrstuvwx"), ["277|abcdefgh/ijklmnop", "0|qrstuvwx"])   # words wider than a line: every page still moves on
        long = " ".join("w%02d" % i for i in range(60))
        rows = self.pages(120, 0, 60000, long)
        self.assertEqual(" ".join(r.split("|", 1)[1].replace("/", " ") for r in rows), long)                  # every word once, in order
        turns = [int(r.split("|")[0]) for r in rows]
        self.assertEqual(turns, sorted(turns, reverse=True))                                                  # the hold left only falls; the last page holds to the end
        self.assertEqual(turns[-1], 0)

    def test_the_non_breaking_space_needs_no_font_row(self):
        self.assertEqual(self.run_check(sb.pack([dict(clip=1, text="Guilty\u00a0Spark")]), 0, (1, 0))[0], "OK 1 0 0")          # high 0: an English blob with names marked loads no row
        self.assertEqual(self.run_check(sb.pack([dict(clip=1, text="caf\u00e9\u00a0x")], "PT_BR"), 1, (1, 0))[0], "OK 1 0 1")   # a real letter past ASCII still asks for it
        text = source("src/subtitles.c")
        self.assertIn("static unsigned advance(unsigned char c) { return c == SUBS_NBSP ? hud_large_advance(' ') :", text)                # a space's width, whatever the row holds
        self.assertIn("#define SUBS_NBSP 0xA0u", source("src/subtitles.h"))

    def test_pages_wiring(self):
        text = source("src/subtitles.c")
        draw = body(text, "void subtitles_draw(int cutscene) {")
        for need in ("subs_page(line.page, head ? prefix : 0, SUBS_WIDTH, advance, lines, &next)", "subs_page_turn(line.left, (size_t)(next - line.page), strlen(line.page))",
                     "const int head = line.page == line.text;", "if (!head) speaker_n = 0;"):
            self.assertIn(need, draw)
        self.assertIn("line.page = NULL; line.timed = 0;", body(text, "static void line_hook(uint32_t tag, unsigned perm, uint32_t ms) {"))   # a new voice line starts at its first page


class Wiring(unittest.TestCase):
    def test_dialogue_hands_over_the_permutation_that_starts_and_ends(self):
        text = source("src/dialogue.c")
        self.assertIn("static unsigned perm_of(const entry_t *entry) { return (unsigned)(entry - find_entry(entry->tag, 0)); }", text)
        stop = body(text, "static void stop_channel(channel_t *channel) {")
        self.assertIn("channel->kind == CH_VOICE && channel->entry && dialogue_line_hook) dialogue_line_hook(channel->entry->tag, perm_of(channel->entry), 0);", stop)
        self.assertLess(stop.index("dialogue_line_hook"), stop.index("channel->entry = NULL"))
        play = body(text, "int dialogue_play_over(uint32_t tag, int volume) {")
        self.assertIn("dialogue_line_hook(tag, (unsigned)(channels[channel].entry - first), duration(channels[channel].entry))", play)
        self.assertIn("if (result == DIALOGUE_OK) {", play)

    def test_level_opens_after_the_load_closes_with_it_and_draws_over_the_letterbox(self):
        text = source("src/level.c")
        self.assertLess(text.index("    subtitles_level_open();   /* F-SUBTITLES: before the HEAP row"), text.index('printf("HEAP after load: free'))
        self.assertIn("subtitles_close();", body(text, "static void unload_assets(void) {"))
        opener = body(text, "static void subtitles_level_open(void) {")
        for need in ("menu_subtitles_on(pause_menu)", "mp_mode", "firefight_mode", "SUBS_RAM_FLOOR", "lazy_reserve", 'map_file(rel)', '"/cd/subtitle_font_ru.pak"'):
            self.assertIn(need, opener)
        self.assertIn("#define SUBS_RAM_FLOOR (512u * 1024u)", text)   # 392: under the 2 MB rule on purpose, d40b ends its load at 1,041 KB
        overlay = text[text.index("cperf_draw();   /* CINEMA PERF"):text.index("upfails_draw();   /* DEBUG UPFAILS")]
        self.assertIn("subtitles_draw(cinema_mode || cinematic_on);", overlay)
        self.assertIn("subtitles_tick((uint32_t)(dt*1000.0f+0.5f));", text)
        pause = body(text, "static int resident_pause(void) {")
        self.assertIn("if(menu_subtitles_on(pause_menu)) subtitles_level_open();", pause)
        self.assertIn("render_drain();subtitles_close();subs_state=0;", pause)

    def test_a_baked_scene_opens_and_ticks_its_lines(self):   # 397: THEATRE and the campaign's baked cutscenes showed no line: only the level load opened the blob
        scene = body(source("src/level.c"), "static int play_campaign_scene(unsigned scene,const video_t *video) {")
        load, opened, ticked = scene.index("if(load_assets_chief2(bsp_name)<0) {"), scene.index("            subtitles_level_open();   /* #397"), scene.index("        else subtitles_tick((uint32_t)(dt*1000.0f+0.5f));   /* #397")
        events = scene.index("while(cinematic_pop_event(&event)) {")
        self.assertLess(scene.index("unload_assets();SWAP_CRUMB(\"2 hold next BSP\",bsp_name);campaign_bsp_hold_named(bsp_name);"), load)   # the BSP change closes the old blob (unload_assets) ...
        self.assertLess(load, opened)                                                              # ... and the new one opens after the scene's assets
        self.assertLess(opened, ticked)
        self.assertLess(ticked, events)                                                            # the hold runs before this frame's voice events start the next line
        self.assertEqual(scene.count("subtitles_level_open();"), 1)

    def test_reader_and_look(self):
        text = source("src/subtitles.c")
        for need in ("#define SUBS_BASELINE 450.0f", "#define SUBS_TEXT 0xfff2efe6u", "#define SUBS_SPEAKER 0xff8fb8d8u", "pvr_dr_target()", "PVR_TXRLOAD_4BPP",
                     "VRAM LEDGER: subtitle font", "no subtitles this level", "const char *speaker = cutscene ? NULL : line.speaker;"):
            self.assertIn(need, text)
        self.assertIn("#define SUBS_WIDTH 400u", source("src/subtitles.h"))
        self.assertEqual(len(re.findall(r"dialogue_line_hook = ", text)), 2)   # set on open, cleared on close: English with SUBTITLES OFF runs the code it ran


class FontRows(unittest.TestCase):
    def test_ru_row_fits_a_256_x_128_texture(self):
        import convert_fonts as cf
        ru = cf.subtitle_ru()
        asc, desc, line, count, w, h, space, packed = struct.unpack_from("<8H", ru)
        self.assertEqual((count, w, packed), (71, 256, 2))
        self.assertLessEqual(h, 128)
        mapping = struct.unpack_from("<256H", ru, 16)
        self.assertTrue(all(m == 0xFFFF for m in mapping[:0x80]))           # ASCII stays in the HUD atlas
        for ch in "АяЁё«»–—°":
            self.assertNotEqual(mapping[ch.encode("cp1251")[0]], 0xFFFF, ch)

    def test_latin_row_fits_a_256_x_128_texture(self):
        import convert_fonts as cf
        pak = ROOT / "assets_build" / "menu" / "fonts.pak"
        if not pak.is_file():
            self.skipTest("assets_build/menu/fonts.pak not built (convert_fonts.py needs the game's font tags): the Latin row is cut from it")
        data = pak.read_bytes()
        off, length = struct.unpack_from("<II", data, 8 + 12 + 4)
        lat = cf.subtitle_latin(data[off:off + length])
        asc, desc, line, count, w, h, space, packed = struct.unpack_from("<8H", lat)
        self.assertEqual((w, packed, asc, line), (256, 2, 17, 21))
        self.assertLessEqual(h, 128)
        mapping = struct.unpack_from("<256H", lat, 16)
        for c in (0xC0, 0xE7, 0xE3, 0xF5, 0xEA, 0xF1):   # À ç ã õ ê ñ
            self.assertNotEqual(mapping[c], 0xFFFF, hex(c))


if __name__ == "__main__":
    unittest.main()

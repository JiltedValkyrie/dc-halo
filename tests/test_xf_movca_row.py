"""#438 / #436 FAST CACHE WRITES (Lead GO 2026-12-02): a PARITYTEST image (SERIAL_VERBOSE=1) picks movca or the prefetch at the XF_LINE_PARTIAL sites at run time, DEBUG > RENDER, this
session only. A release image keeps the constant XF_MOVCA_PARTIAL 1 (its objects byte-identical with the row: checked by an sh-elf compare when the row landed, not here). Source pins."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"


def read(name):
    return (SRC / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class MovcaRow(unittest.TestCase):
    def test_release_keeps_the_constant(self):
        level = read("level.c")
        self.assertIn("#define XF_MOVCA_PARTIAL 1 ", level)
        self.assertIn("#if XF_MOVCA_PARTIAL && SERIAL_VERBOSE\n", level)
        self.assertIn("#elif XF_MOVCA_PARTIAL\n#define XF_LINE_PARTIAL(p) shz_dcache_alloc_line(p)\n#else\n#define XF_LINE_PARTIAL(p) SHZ_PREFETCH(p)\n#endif", level)
        self.assertEqual(level.count("int xf_movca = 1;"), 1)   # ON by default: a PARITYTEST image starts as a release one

    def test_off_is_the_prefetch_and_the_plain_loop(self):
        level = read("level.c")
        self.assertIn("#define XF_LINE_PARTIAL(p) do { if (xf_movca) shz_dcache_alloc_line(p); else SHZ_PREFETCH(p); } while (0)", level)
        body = level[level.index("static __attribute__((noinline)) uint32_t xform_positions("):]
        body = body[:body.index("\n}\n")]
        self.assertIn("#if SERIAL_VERBOSE\n    if (xf_movca) {", body)   # KOSMOS Maths' loop writes with movca itself: OFF leaves it
        self.assertIn("#if !(XF_MOVCA_PARTIAL && XFORM_DCE) || SERIAL_VERBOSE\n    if (cls == 0) return xform_positions_cls(", body)
        self.assertEqual(len(re.findall(r"XF_LINE_PARTIAL\(", level)), 8)   # 3 defines (PARITYTEST, release movca, prefetch) + 5 sites (the xf record, model xsp / xap, xf_scr / xf_argb)

    def test_row_is_parity_only_and_session_only(self):
        menu, draw, header = read("menu.c"), read("menu_draw.c"), read("menu.h")
        self.assertIn("#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE\n    , VROW_DEBUG_XF_MOVCA", header)   # last id: no other id moves
        self.assertIn("case VROW_DEBUG_XF_MOVCA: if (!menu_dev_image) return MENU_SILENT; xf_movca ^= 1; break;", menu)
        self.assertIn("#if SERIAL_VERBOSE\n#define XF_INFO_ROWS , VROW_DEBUG_XF_MOVCA ", menu)   # DEBUG > INFO (RENDER is full at 11)
        self.assertIn("#define XF_INFO_N 1\n#else\n#define XF_INFO_ROWS\n#define XF_INFO_N 0\n#endif", menu)   # a release image: no row, the counts unchanged
        self.assertEqual(menu.count("XF_INFO_ROWS },"), 2)   # INFO in both ELFs (campaign, MULTIPLAYER)
        self.assertEqual(menu.count("XF_INFO_N,"), 4)   # INFO's count in both ELFs, both SHADERS_TEST builds
        self.assertNotIn("VROW_DEBUG_ALL_CARDS, VROW_DEBUG_XF_MOVCA", menu)
        self.assertNotIn("xf_movca", read("settings.c"))   # never saved
        note = re.search(r'\*label = "FAST CACHE WRITES";\n\s+\*note = "([^"]+)";', draw)
        self.assertIsNotNone(note)
        self.assertLessEqual(len(note.group(1)), 60)   # one short sentence (menu note rule)
        self.assertEqual(note.group(1), "OFF is slower; a lock that stays with OFF is not this.")   # her photo protocol: what OFF means, in plain words (Parity 2026-12-02)

    def test_serial_row_once_a_load(self):
        level = read("level.c")
        self.assertEqual(level.count('printf("XF MOVCA %s: FAST CACHE WRITES (DEBUG > RENDER)\\n"'), 1)
        at = level.index('printf("XF MOVCA %s')
        self.assertLess(level.index('load_phase("viewmodel/fx");'), at)
        self.assertLess(at, level.index("    load_files_report();\n    io_prof_reset(&io_prof);"))


if __name__ == "__main__":
    unittest.main()

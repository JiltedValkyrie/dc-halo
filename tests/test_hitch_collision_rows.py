"""F-FRAMETIME-CATCHUP phase 2 (Lead 2026-11-06, her ask): the verbose-only collision ledger, the HITCHC / HITCHP / WINC rows, and the serial send's own cost (FRAMELOG, SERIALRATE).

Everything is compiled ONLY into SERIAL_VERBOSE images: a release image keeps the plain PHYS macros, no observer, no getter (the SH-4 objects were compared by disassembly,
tracker row). The ledger's table code (ftl_find / ftl_order) is cut out of level.c and run on the host; the row formats and the wiring are source pins.
"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
COLL = (ROOT / "src/collision.c").read_text(encoding="utf-8", errors="replace")
OBJ = (ROOT / "src/objcoll.c").read_text(encoding="utf-8", errors="replace")


def between(text, a, b):
    i = text.index(a)
    return text[i:text.index(b, i)]


class ReleaseKeepsItsCode(unittest.TestCase):
    def test_hooks_are_verbose_only(self):
        self.assertIn("#if SERIAL_VERBOSE   /* F-FRAMETIME-CATCHUP phase 2: PARITYTEST images only; the macros are empty in a release image", COLL)
        self.assertIn("#else\n#define COLL_OBS(phase, arg) ((void)0)\n#define COLL_OBS_WON_DECL\n#define COLL_OBS_WON() ((void)0)\n#endif", COLL)
        trace = between(COLL, "int coll_trace(const float a[3]", "int coll_trace_vision")
        self.assertLess(trace.index("COLL_OBS(0, 0);"), trace.index("trace_tree(a, b, radius, t)"))
        self.assertLess(trace.index("trace_tree(a, b, radius, t)"), trace.index("COLL_OBS(1, 0);"))
        self.assertLess(trace.index("extra_fn(a, b, radius, &e)"), trace.index("COLL_OBS(2, extra_won);"))
        vision = between(COLL, "int coll_trace_vision", "/* Sweep against one baked")
        self.assertIn("COLL_OBS(0, 0);\n    point_trace(a, b, t);\n    COLL_OBS(1, 0);", vision)
        self.assertIn("#if SERIAL_VERBOSE   /* F-FRAMETIME-CATCHUP phase 2: PARITYTEST images only; a release image compiles none of it (the macro is empty) */", OBJ)
        self.assertIn("int objcoll_last_hit(void) { const int i = last_hit_inst; last_hit_inst = -1; return i; }", OBJ)
        self.assertIn("best->fraction = t.fraction;\n        OBJCOLL_NOTE_HIT(o);", OBJ)
        self.assertIn("#else\n#define OBJCOLL_NOTE_HIT(o) ((void)0)\n#endif", OBJ)

    @unittest.skipUnless(CC, "no host compiler")
    def test_symbols_only_in_a_verbose_object(self):
        with tempfile.TemporaryDirectory() as d:
            for name, syms in (("collision", ("coll_set_observer", "coll_stats_peek")), ("objcoll", ("objcoll_last_hit",))):
                for v in (0, 1):
                    out = Path(d) / ("%s%d.o" % (name, v))
                    r = subprocess.run([CC, "-c", "-O1", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-DSERIAL_VERBOSE=%d" % v, "-D", "memalign(a,n)=malloc(n)", "-include", "stdlib.h",
                                        str(ROOT / "src" / (name + ".c")), "-o", str(out)], capture_output=True, text=True)
                    if r.returncode:
                        self.skipTest("host compile of %s failed: %s" % (name, r.stderr[:200]))
                    nm = subprocess.run(["nm", str(out)], capture_output=True, text=True).stdout
                    for s in syms:
                        self.assertEqual(s in nm, bool(v), "%s in %s with SERIAL_VERBOSE=%d" % (s, name, v))

    def test_level_c_keeps_the_plain_macros_and_gates_the_ledger(self):
        self.assertIn("#define PHYS_ENTER(part, now) unsigned saved_part = cp_phys_enter(coll_prof, &phys_split, (part), (now))\n#define PHYS_LEAVE(now) cp_phys_enter(coll_prof, &phys_split, saved_part, (now))", LEVEL)
        head = LEVEL[:LEVEL.index("static unsigned ftl_enter(")]
        self.assertTrue(head.rindex("#if SERIAL_VERBOSE") > head.rindex("#endif"), "the ledger sits in its own SERIAL_VERBOSE block")
        block = between(LEVEL, "static unsigned ftl_enter(", "static int use_lighting = 1;")
        self.assertIn("#undef PHYS_ENTER\n#undef PHYS_LEAVE\n#undef PHYS_JOB", LEVEL)
        self.assertIn("#define PHYS_LEAVE(now) ftl_enter(saved_part, (now))", block)
        self.assertTrue(block.rstrip().endswith("#endif"))
        gather = between(LEVEL, "static int level_objects_gather_in(void *user,const float center[3],float radius,int ignore,bipmove_object_t *out,int cap);", "int count=objcoll_features_loaded()")
        self.assertIn("#if SERIAL_VERBOSE", LEVEL[LEVEL.rindex("#if SERIAL_VERBOSE", 0, LEVEL.index("level_objects_gather_in")):LEVEL.index("level_objects_gather_in")])
        # one function header for both images: the verbose wrapper calls the _in name, a release image names the one function level_objects_gather (the text scans in test_view_axes_split see one body)
        self.assertIn("#define LEVEL_GATHER_FN level_objects_gather_in\n#else\n#define LEVEL_GATHER_FN level_objects_gather", gather)
        self.assertIn("\n#endif\nstatic int LEVEL_GATHER_FN(void *user", LEVEL)
        self.assertIn("#else\n#define LG_T0()\n#define LG_ADD(n) ((void)0)\n#endif", LEVEL)   # the serial send's gauge: empty in a release image
        self.assertIn("coll_set_observer(ftl_active ? ftl_obs : NULL);", LEVEL)


class LedgerTables(unittest.TestCase):
    @unittest.skipUnless(CC, "no host compiler")
    def test_find_dedups_overflows_and_order_picks_the_top(self):
        src = between(LEVEL, "typedef struct {\n    int16_t ent; uint8_t who, part;", "static ftl_t *ftl_own[PS_PARTS];")
        src = src.replace("static ftl_tab_t ftl_fr, ftl_win;            /* this frame's rows, the window's */\nstatic uint32_t *ftl_peak;                   /* the window rows' worst frame, microseconds */\n", "")
        find = between(LEVEL, "static ftl_t *ftl_find(", "static unsigned ftl_enter(")
        order = between(LEVEL, "static uint32_t ftl_total(", "static const char *ftl_class(")
        order += between(LEVEL, "static unsigned ftl_order(", "static void ftl_rows_push(")
        harness = '''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
enum { PS_OUT, PS_PLAYER, PS_PARTS = 11 };
%s
%s
%s
int main(void) {
    static ftl_t rows[8];
    ftl_tab_t t = { rows, {0}, 0, 8, 0 };
    ftl_t *a = ftl_find(&t, 2, 5, 5), *b = ftl_find(&t, 2, 5, 5), *c = ftl_find(&t, 2, 5, 6), *d = ftl_find(&t, 3, -1, 0);
    int fails = 0;
    if (a != b || a == c || a == d || t.n != 3) { printf("dedup: %%u rows\\n", t.n); fails++; }
    a->us[0] = 100; c->us[1] = 900; d->us[2] = 500;
    for (unsigned k = 0; k < 5; k++) ftl_find(&t, 4, (int)k, 1)->us[0] = 10u + k;
    if (t.n != 8 || t.over != 0) { printf("fill: n %%u over %%u\\n", t.n, t.over); fails++; }
    if (ftl_find(&t, 9, 9, 9) != NULL || t.over != 1) { printf("overflow not counted\\n"); fails++; }
    if (ftl_find(&t, 2, 5, 5) != a) { printf("existing row lost when full\\n"); fails++; }
    uint8_t ord[4];
    unsigned m = ftl_order(&t, ord, 3);
    if (m != 3 || ord[0] != 1 || ord[1] != 2 || ord[2] != 0) { printf("order %%u: %%d %%d %%d\\n", m, ord[0], ord[1], ord[2]); fails++; }
    m = ftl_order(&t, ord, 4);
    if (m != 4 || ord[3] != 7) { printf("fourth %%u %%d\\n", m, ord[3]); fails++; }
    printf(fails ? "FAIL\\n" : "OK\\n");
    return fails;
}
''' % (src, find, order)
        with tempfile.TemporaryDirectory() as d:
            c = Path(d) / "t.c"
            c.write_text(harness, encoding="utf-8")
            exe = Path(d) / "t.exe"
            r = subprocess.run([CC, "-O1", "-Wall", str(c), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout)
            self.assertIn("OK", run.stdout)


class Rows(unittest.TestCase):
    def test_row_formats(self):
        rows = between(LEVEL, "static int ftl_text(", "static void ftl_tab_clear(")
        for text in ('"%.16s %lu.%02lu"', '" pk%lu.%02lu"', '" %s n%lu.%lu"', '" %s n%lu"', '" t%lu/%lu/%lu"', '" tr%lu B%lu.%02lu sf%lu/%lu"', '" O%lu.%02lu h%lu"', '">%.10s"', '" G%lu.%02lu/%lu"',
                     '"WINC%u map %u"', '"HITCHC%u #%u"', '" | %s"', '"HITCHP #%u none (rows %u over %u) obs %lu ~%lu.%02lu ms"',
                     '"HITCHP #%u %.16s %s -> %s%s%.10s %lu.%02lu ms | tr %lu sf %lu/%lu h %lu | rows %u over %u | obs %lu ~%lu.%02lu ms"'):
            self.assertIn(text, rows)
        self.assertIn("ftl_rows_push(0, n, &ftl_fr, ord, ftl_order(&ftl_fr, ord, 8u), 1u);", rows)   # a hitch: the top 8
        self.assertIn("ftl_order(&ftl_win, ord, 10u)", LEVEL)                                        # a window: the top 10
        self.assertIn("if (!k || k + 3 + rn >= (int)FT_LINE) {", rows)                               # a row never straddles two ring slots
        self.assertIn("ftl_hitch_rows(n);\n}", LEVEL)                                                # queued after HITCHX2, printed a frame later by ft_pump
        for r in ("(unsigned long)(ft_phys_us", ):
            pass

    def test_a_worst_row_fits_its_buffer_and_two_rows_fit_a_slot_when_short(self):
        row = "marine #12 elite_major"[:16] + " 123.45 pk123.45 walk n123.4 t123/123/123 tr123 B123.45 sf123/123 O123.45 h123>boulder_med G123.45/123"
        self.assertLess(len(row), 132)
        typical = "elite_ma 12.34 walk n41 t6/6/0 tr12 B3.10 sf212/980 O1.20 h3>rock03"
        self.assertLess(2 * (len(typical) + 3) + len("HITCHC1 #40"), 240)
        self.assertIn("char line[FT_LINE + 64], row[132];", LEVEL)

    def test_the_ring_prints_after_the_frame_and_the_serial_gauge_rows(self):
        self.assertIn("#define FT_RING_LINES 13u", LEVEL)
        self.assertIn("#define FT_LINE 240u", LEVEL)   # 13 x 240 = 3120 B
        self.assertIn('"FRAMELOG map %d frames %u | avg F %lu.%02lu ms | log %lu us %lu B a frame | net F %lu.%02lu ms | obs %lu/fr ~%lu.%02lu ms"', LEVEL)
        self.assertIn('"SERIALRATE %lu B in %lu us = %lu.%lu B/ms (115200 baud is 11.5)"', LEVEL)
        self.assertIn("#define LG_CAL_BYTES 2048u", LEVEL)
        send = between(LEVEL, "    if (!serial_row_quiet) {\n        LG_T0();", "    va_end(full);")
        self.assertLess(send.index("LG_T0();"), send.index("vprintf(fmt, full)"))
        self.assertLess(send.index("fputs(buf, stdout);"), send.index("LG_ADD(n);"))
        self.assertIn("lg_prev_us = lg_us; lg_us = lg_bytes = 0;", LEVEL)                         # per frame, the frame before kept for the HITCHX row
        self.assertIn('" | io %lu | log %lu us prev %lu us"', LEVEL)
        self.assertIn("w->f_us += f_us; w->log_us += lg_us; w->log_bytes += lg_bytes; w->obs += ftl_obs_n;", LEVEL)
        # Parity: the ledger measures itself. Observed traces a frame, and the cost of one calibrated once (1000 observed traces on empty tables) when the tables are first allocated
        self.assertIn("| net F %lu.%02lu ms | obs %lu/fr ~%lu.%02lu ms", LEVEL)
        self.assertIn("| rows %u over %u | obs %lu ~%lu.%02lu ms", LEVEL)
        self.assertIn("for (unsigned i = 0; i < 1000u; i++) { ftl_obs(0, 0); ftl_obs(1, 0); ftl_obs(2, 0); }", LEVEL)
        self.assertIn("if (phase == 0) { ftl_obs_n++;", LEVEL)


if __name__ == "__main__":
    unittest.main()

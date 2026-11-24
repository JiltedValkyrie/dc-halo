"""F-PERF-MARKS (Senior, 2026-11-24): `make PERF_MARKS=0` turns the statistic timing marks of src/level.c into plain statements for an A/B run on the console; the default (1) passes no flag
and leaves level.o as it was.

The macro groups are copied out of src/level.c into a host harness with counting stubs. PERF_MARKS 1 (and a SERIAL_VERBOSE image whatever the value): every mark reads the timer and the job runs
once. PERF_MARKS 0: the job runs once and the statistic marks read no timer and touch no bucket; PROFILE_JOB_ALWAYS (the FP_OVERLAY bucket frame_work reads) keeps its two reads. The Makefile and the
MP ELF rules are pinned as source text: the default adds no compile flag."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="latin-1")
MAKEFILE = (ROOT / "Makefile").read_text(encoding="utf-8")
MPMK = (ROOT / "mk/mp.mk").read_text(encoding="utf-8")


def macro_source():
    on = re.search(r"#if PERF_MARKS \|\| SERIAL_VERBOSE\n#define PERF_MARKS_ON 1\n#else\n#define PERF_MARKS_ON 0\n#endif\n", LEVEL)
    groups = re.findall(r"#if PERF_MARKS_ON\n.*?#endif\n", LEVEL, re.S)
    always = re.search(r"#define PROFILE_JOB_ALWAYS\(job, statement\) do \{ \\\n.*?\} while \(0\)\n", LEVEL, re.S)
    phys = re.search(r"#define PHYS_ENTER\(part, now\)[^\n]*\n#define PHYS_LEAVE\(now\)[^\n]*\n", LEVEL)
    assert on and always and phys and len(groups) == 4, (bool(on), bool(always), bool(phys), len(groups))
    return on.group(0) + phys.group(0) + always.group(0) + "".join(groups)


HARNESS = r'''
#include <stdint.h>
#include <stdio.h>
#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0
#endif
#define PERF_MARKS_DEFAULT 1
#ifndef PERF_MARKS
#define PERF_MARKS PERF_MARKS_DEFAULT
#endif
enum { FP_UPDATE, FP_PHYSICS, FP_OVERLAY, FP_MODELS };
enum { PS_TRACE };
typedef struct { int dummy; } frame_profile_t, phys_split_t, cp_ctx_t, cp_t;
static frame_profile_t frame_profile; static phys_split_t phys_split; static cp_ctx_t cp_ctx; static cp_t *coll_prof;
static unsigned long timer_reads, enters, phys_enters, jobs_ctx;
static uint64_t timer_us_gettime64(void) { return ++timer_reads; }
static unsigned frame_profile_enter(frame_profile_t *p, unsigned job, uint64_t now) { (void)p; (void)now; enters++; return job; }
static unsigned cp_phys_enter(cp_t *c, phys_split_t *s, unsigned part, uint64_t now) { (void)c; (void)s; (void)now; phys_enters++; return part; }
static void cp_job_ctx(unsigned part) { (void)part; jobs_ctx++; }
static uint32_t prof_mod_us[3], prof_mod_vtx[3], prof_fx_us[5], frame_transforms;
#define UPD_MARKS 14
static uint64_t upd_t[UPD_MARKS]; static const char *upd_name[UPD_MARKS]; static unsigned upd_n;
%s
static int work;
static float trace_like(void) {
    TRACE_MARK_BEGIN(PS_TRACE);
    work++;
    TRACE_MARK_END();
    return 1.0f;
}
int main(void) {
    MOD_TIMED(1, work++);
    FX_TIMED(2, work++);
    PROFILE_JOB(FP_MODELS, work++);
    UPD_MARK("x");
    PHYS_JOB(PS_TRACE, work++);
    trace_like();
    printf("work %%d reads %%lu enters %%lu phys %%lu ctx %%lu upd %%u\n", work, timer_reads, enters, phys_enters, jobs_ctx, upd_n);
    const unsigned long reads_stats = timer_reads;
    timer_reads = 0;
    PROFILE_JOB_ALWAYS(FP_OVERLAY, work++);
    printf("always reads %%lu work %%d stats %%lu\n", timer_reads, work, reads_stats);
    return 0;
}
'''


def run(defines):
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "h.c"
        exe = Path(tmp) / ("h.exe" if os.name == "nt" else "h")
        src.write_text(HARNESS % macro_source())
        r = subprocess.run([CC, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Wno-unused-variable", "-Wno-unused-but-set-variable", *defines, "-o", str(exe), str(src)],
                           capture_output=True, text=True)
        assert r.returncode == 0, r.stderr
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        assert r.returncode == 0, r.stdout + r.stderr
        return r.stdout


class PerfMarksMacros(unittest.TestCase):
    def setUp(self):
        self.assertIsNotNone(CC, "gcc not found")

    def test_default_keeps_every_mark(self):
        out = run([])
        self.assertIn("work 5 ", out)   # the five jobs ran once each
        reads = int(re.search(r"reads (\d+)", out).group(1))
        self.assertEqual(reads, 11)   # a pair of timer reads for each of MOD, FX, PROFILE, PHYS, TRACE, plus the one of UPD_MARK
        self.assertIn("upd 1", out)
        self.assertIn("always reads 2", out)

    def test_off_runs_the_jobs_with_no_timer_read(self):
        out = run(["-DPERF_MARKS=0"])
        self.assertIn("work 5 reads 0 enters 0 phys 0 ctx 0 upd 0", out)   # no read, no bucket, no context switch
        self.assertIn("always reads 2 work 6", out)   # the FP_OVERLAY mark is not a statistic

    def test_a_serial_verbose_image_keeps_the_marks(self):
        out = run(["-DPERF_MARKS=0", "-DSERIAL_VERBOSE=1"])
        self.assertNotIn("reads 0 ", out)
        self.assertIn("upd 1", out)


class PerfMarksBuild(unittest.TestCase):
    def test_makefile_default_passes_no_flag(self):
        self.assertIn("PERF_MARKS ?= 1\n", MAKEFILE)
        self.assertIn("build/level.o: EXTRA_CFLAGS += $(if $(filter 0,$(PERF_MARKS)),-DPERF_MARKS=0,)\n", MAKEFILE)   # =1 adds nothing
        self.assertIn("build/level.o: $(PERF_MARKS_STAMP)\n", MAKEFILE)   # a changed value rebuilds level.o
        self.assertIn("build/mp/level.o: EXTRA_CFLAGS += $(if $(filter 0,$(PERF_MARKS)),-DPERF_MARKS=0,)\n", MPMK)
        self.assertIn("build/mp/level.o: $(PERF_MARKS_STAMP)\n", MPMK)

    def test_header_default_is_one(self):
        header = (ROOT / "src/perf_marks.h").read_text(encoding="utf-8")
        self.assertIn("#ifndef PERF_MARKS\n#define PERF_MARKS 1\n#endif", header)
        self.assertIn('#include "perf_marks.h"', LEVEL)

    def test_what_the_game_reads_is_not_a_statistic_mark(self):
        self.assertIn("PROFILE_JOB_ALWAYS(FP_OVERLAY, draw_stats());", LEVEL)   # frame_work / FRAME PACE take the overlay out of the frame
        self.assertNotIn("PROFILE_JOB(FP_VBLANK", LEVEL)
        self.assertNotIn("PROFILE_JOB(FP_OVERLAY", LEVEL)
        for name in ("amove_add_us", "aiq[q].us"):   # the mover's microsecond budgets keep their direct reads
            self.assertIn(name, LEVEL)


if __name__ == "__main__":
    unittest.main()

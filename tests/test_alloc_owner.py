"""b40_a heap gate (Lead 2026-11-07, PARITYTEST images only): src/alloc_tag.c HEAPOWNER rows. Every live chunk of 16 KB or more remembers the loading screen asset it was taken
for and its caller (loading.c loading_show -> alloc_owner_stage); the HEAP after load row prints them summed by asset, largest first, then a total. A free or a realloc forgets the chunk.
A release object (SERIAL_VERBOSE 0, SHADERS_TEST 0) holds none of it, and the link wraps the allocator only for those images (Makefile).
Run: python -m unittest tests.test_alloc_owner"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))

HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
void *__real_malloc(size_t n) { return malloc(n); }
void *__real_calloc(size_t c, size_t s) { return calloc(c, s); }
void *__real_memalign(size_t a, size_t n) { (void)a; return malloc(n); }
void *__real_aligned_alloc(size_t a, size_t n) { (void)a; return malloc(n); }
void *__real_realloc(void *p, size_t n) { return realloc(p, n); }
void __real_free(void *p) { free(p); }
void *__wrap_malloc(size_t n);
void *__wrap_memalign(size_t a, size_t n);
void *__wrap_realloc(void *p, size_t n);
void __wrap_free(void *p);
void alloc_owner_stage(const char *stage, const char *asset);
void alloc_owner_rows(const char *where);
int main(void) {
    void *early = __wrap_malloc(40 * 1024);
    alloc_owner_stage("Loading collision", "/cd/b40/bsp/b40_a.dcc");
    void *a = __wrap_memalign(32, 20 * 1024), *b = __wrap_malloc(30 * 1024), *small = __wrap_malloc(1024);
    alloc_owner_stage("Loading model and animation", "characters\\marine\\marine");
    void *c = __wrap_malloc(100 * 1024);
    __wrap_free(b);
    c = __wrap_realloc(c, 120 * 1024);
    alloc_owner_rows("after load");
    (void)early; (void)a; (void)small; (void)c;
    return 0;
}
"""


@unittest.skipUnless(CC, "needs a host compiler")
class AllocOwner(unittest.TestCase):
    def test_rows_by_stage(self):
        with tempfile.TemporaryDirectory() as tmp:
            h, exe = Path(tmp) / "h.c", Path(tmp) / "h.exe"
            h.write_text(HARNESS, encoding="utf-8")
            subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-DSERIAL_VERBOSE=1", str(ROOT / "src/alloc_tag.c"), str(h), "-o", str(exe)],
                           check=True, capture_output=True)
            rows = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.splitlines()
        rows = [re.sub(r"from [0-9a-f]{8,16}", "from PC", r) for r in rows]   # the callers are host addresses here
        self.assertEqual(rows, ["HEAPOWNER after load: 120 KB in 1 chunks, Loading model and animation: characters\\marine\\marine, largest 120 KB from PC",   # the realloc moved it, same asset
                                "HEAPOWNER after load: 40 KB in 1 chunks, before the first stage or an older load, largest 40 KB from PC",
                                "HEAPOWNER after load: 20 KB in 1 chunks, Loading collision: /cd/b40/bsp/b40_a.dcc, largest 20 KB from PC",   # the 30 KB one was freed, the 1 KB one is under 16 KB
                                "HEAPOWNER after load: no asset: 40 KB from PC",
                                "HEAPOWNER after load: 180 KB in 3 chunks of 16384 B or more"])

    def test_release_holds_none(self):
        src = (ROOT / "src/alloc_tag.c").read_text(encoding="utf-8")
        self.assertTrue(src.split("#include <string.h>\n", 1)[1].lstrip().startswith("#if SHADERS_TEST || SERIAL_VERBOSE\n"))
        mk = (ROOT / "Makefile").read_text(encoding="utf-8")
        # one rule line holds devices.o, alloc_tag.o and loading.o (it grows: #121 added campaign.o and map.o), with the flag and with the stamp
        self.assertRegex(mk, r"(?m)^(?=[^\n]*\bbuild/devices\.o\b)(?=[^\n]*\bbuild/alloc_tag\.o\b)(?=[^\n]*\bbuild/loading\.o\b)(?:build/\S+\.o )*build/\S+\.o: EXTRA_CFLAGS \+= -DSERIAL_VERBOSE=\$\(SERIAL_VERBOSE\)$")
        self.assertRegex(mk, r"\$\(if \$\(filter 1,\$\(SHADERS_TEST\) \$\(SERIAL_VERBOSE\)\),-Wl\$\(comma\)--wrap=malloc.*--wrap=free\)")
        mp = (ROOT / "mk/mp.mk").read_text(encoding="utf-8")   # b12: the MP ELF links level.o's calls too (its own SERIAL_VERBOSE, stamp and wrap)
        self.assertRegex(mp, r"(?m)^(?=[^\n]*\bbuild/mp/mp_data_kos\.o\b)(?=[^\n]*\bbuild/mp/alloc_tag\.o\b)(?=[^\n]*\bbuild/mp/loading\.o\b)(?:build/mp/\S+\.o )*build/mp/\S+\.o: EXTRA_CFLAGS \+= -DSERIAL_VERBOSE=\$\(MP_SERIAL_VERBOSE\)$")   # the same rule line, grown alike
        self.assertRegex(mp, r"(?m)^(?=[^\n]*\bbuild/mp/mp_data_kos\.o\b)(?=[^\n]*\bbuild/mp/alloc_tag\.o\b)(?=[^\n]*\bbuild/mp/loading\.o\b)(?:build/mp/\S+\.o )*build/mp/\S+\.o: \$\(MP_SERIAL_STAMP\)$")
        self.assertRegex(mp, r"\$\(if \$\(filter 1,\$\(SHADERS_TEST\) \$\(MP_SERIAL_VERBOSE\)\),-Wl\$\(comma\)--wrap=malloc.*--wrap=free\)")
        self.assertRegex(mk, r"(?m)^(?=[^\n]*\bbuild/devices\.o\b)(?=[^\n]*\bbuild/alloc_tag\.o\b)(?=[^\n]*\bbuild/loading\.o\b)(?:build/\S+\.o )*build/\S+\.o: \$\(SERIAL_STAMP\)$")
        # b12 again: an empty alloc_tag.o newer than an unchanged serial stamp was linked with the wraps; its own stamp holds the link's wrap condition
        self.assertIn('@echo "$(SHADERS_TEST) $(SERIAL_VERBOSE)" > $@.tmp', mk)
        self.assertIn("build/alloc_tag.o: $(ALLOC_WRAP_STAMP)", mk)
        self.assertIn('@echo "$(SHADERS_TEST) $(MP_SERIAL_VERBOSE)" > $@.tmp', mp)
        self.assertIn("build/mp/alloc_tag.o: $(MP_ALLOC_WRAP_STAMP)", mp)
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        loading = (ROOT / "src/loading.c").read_text(encoding="utf-8")   # every asset of the loading screen names its chunks, not once per stage
        self.assertIn('#if SERIAL_VERBOSE\n    alloc_owner_stage(stage ? stage : "Loading",asset ? asset : "");', loading)
        self.assertNotIn("alloc_owner_stage(stage,asset)", level)
        self.assertIn('#if SERIAL_VERBOSE\n        alloc_owner_rows("after load");', level)
        self.assertEqual(level.count('alloc_owner_rows("'), 1)   # one call: the HEAP after load row


if __name__ == "__main__":
    unittest.main()

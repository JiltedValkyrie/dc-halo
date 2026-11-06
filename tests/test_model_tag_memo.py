"""PERF #5 (Networking's report 2026-11-06): level.c model_index_memo, the per-call memo of the first models[] entry of a tag, answers exactly what the plain scan answered.

The function is copied out of src/level.c (its text, not a re-typed twin) into a host harness over the REAL model tags of every built models.pak (assets_build, skipped
when none is built) plus a synthetic list with duplicate tags (the player body copy, the first person hands) and absent tags, and compared with the plain scan the code used
before, over random calls of 1 to 60 lookups using up to 40 distinct tags (so the 16 entry table fills and overflows). The wiring (the three sites, the memo local to the call)
is pinned as source rules."""
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text()


def memo_source():
    start = LEVEL.index("typedef struct { uint32_t tag[16]; uint16_t index[16]; unsigned count; } model_memo_t;")
    end = LEVEL.index("\n}\n", LEVEL.index("static unsigned model_index_memo(", start)) + 3
    return LEVEL[start:end]


def pak_keys(path):
    data = path.read_bytes()
    count = struct.unpack_from("<I", data, 4)[0]
    return [struct.unpack_from("<III", data, 8 + 12 * i)[0] for i in range(count)]


HARNESS = r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
typedef struct { uint32_t tag; char pad[200]; } model_t;   /* a row is hundreds of bytes in level.c */
static model_t *models;
static uint32_t model_count;
%s
static uint32_t state = 777u;
static uint32_t rnd(void) { state = state * 1664525u + 1013904223u; return state >> 8; }
static unsigned plain(uint32_t tag) { unsigned model = model_count; for (unsigned j = 0; j < model_count; j++) if (models[j].tag == tag) { model = j; break; } return model; }
int main(int argc, char **argv) {
    uint32_t n = 0, cap = 4096;
    uint32_t *tags = malloc(cap * 4);
    for (int i = 1; i < argc && n < cap; i++) tags[n++] = (uint32_t)strtoul(argv[i], NULL, 10);
    models = calloc(n + 8, sizeof(model_t));
    model_count = n;
    for (uint32_t i = 0; i < n; i++) models[i].tag = tags[i];
    long calls = 0, lookups = 0, bad = 0;
    for (int call = 0; call < 4000; call++) {
        model_memo_t memo;
        memo.count = 0;
        const unsigned distinct = 1 + rnd() %% 40, lookups_here = 1 + rnd() %% 60;
        uint32_t pick[40];
        for (unsigned k = 0; k < distinct; k++) pick[k] = rnd() %% 5 == 0 ? 0xDEAD0000u + (rnd() %% 8) : (n ? tags[rnd() %% n] : 1u);   /* a fifth of them absent */
        for (unsigned k = 0; k < lookups_here; k++) {
            const uint32_t tag = pick[rnd() %% distinct];
            lookups++;
            if (model_index_memo(&memo, tag) != plain(tag)) bad++;
        }
        calls++;
    }
    printf("calls %%ld lookups %%ld bad %%ld models %%u\n", calls, lookups, bad, (unsigned)n);
    return bad != 0;
}
''' % memo_source().replace("%", "%%")


@unittest.skipUnless(CC, "host compiler unavailable")
class ModelTagMemoTests(unittest.TestCase):
    def run_with(self, tags):
        with tempfile.TemporaryDirectory() as folder:
            c = Path(folder) / "memo.c"
            exe = Path(folder) / "memo.exe"
            c.write_text(HARNESS)
            build = subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)] + [str(t) for t in tags], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("bad 0", run.stdout)
            return run.stdout

    def test_synthetic_duplicates_and_absent_tags(self):
        tags = [11, 12, 13, 11, 14, 12, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 13, 31]   # 11, 12 and 13 appear twice: the FIRST row wins
        self.run_with(tags)
        self.run_with([])   # no model loaded: every lookup answers model_count

    def test_real_model_tags_of_every_built_map(self):
        paks = sorted((ROOT / "assets_build").glob("*/models.pak"))
        if not paks:
            self.skipTest("no built models.pak")
        for pak in paks:
            tags = pak_keys(pak)
            if len(tags) > 400:
                tags = tags[:400]
            tags += tags[:5]   # the duplicate rows a BSP really has
            self.run_with(tags)

    def test_wiring_keeps_the_memo_local_to_the_call(self):
        sync = LEVEL[LEVEL.index("static void sync_actor_models(void) {"):]
        sync = sync[:sync.index("\nstatic void actor_footsteps(void)")]
        self.assertIn("model_memo_t memo;\n    memo.count = 0;", sync)
        self.assertIn("const unsigned model=model_index_memo(&memo,a->model_tag);", sync)
        self.assertIn("else model=model_index_memo(&memo,c->model_tag);", sync)
        self.assertNotIn("models[j].tag==a->model_tag", sync)
        self.assertNotIn("models[j].tag==c->model_tag", sync)
        foot = LEVEL[LEVEL.index("static void actor_footsteps(void) {"):]
        foot = foot[:foot.index("\n}\n")]
        self.assertIn("model_memo_t memo;", foot)
        self.assertIn("const unsigned model=foot>=0 ? model_index_memo(&memo,a->model_tag) : model_count;", foot)
        self.assertNotIn("static model_memo_t", LEVEL)   # never persistent: duplicate tags exist and model_slot_next fills holes without bumping model_epoch


if __name__ == "__main__":
    unittest.main()

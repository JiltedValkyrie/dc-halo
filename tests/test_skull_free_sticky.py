"""PERF #9 (Networking's report 2026-11-06): level.c skull_free skips its scan of pickup_save until a skull was dropped this session (skull_drop_seen). The answer must be the one the
full scan gave.

The only writer of an id with the high byte 0x54 ('T', a dropped skull) is skull_drop (SKULL_DROP_ID), so a 'T' row with rounds left cannot exist before skull_drop spawned one. The
proof: the function is copied out of src/level.c into a host harness, the old full scan is kept here as the reference, and random pickup_save tables (weapon drops 0x2xxxxxxx, plasma
drops 0x4xxxxxxx, placed skulls 0x53xxxxxx, spent rows, and 'T' rows added only through a model of skull_drop that sets the flag as the code does) are compared for every skull and for
every held state. The writers are pinned as source rules."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text()


def skull_free_source():
    start = LEVEL.index("static int skull_free(unsigned skull) {")
    return LEVEL[start:LEVEL.index("\n}\n", start) + 3]


HARNESS = r'''
#include <stdint.h>
#include <stdio.h>
typedef struct { uint32_t id; uint16_t remaining; } gameplay_pickup_save_t;
static struct { gameplay_pickup_save_t pickup_save[768]; unsigned pickup_save_count; } gameplay;
static uint8_t skull_held;
static uint8_t skull_drop_seen;
%s
static int skull_free_scan(unsigned skull) {   /* the function before PERF #9 */
    if (skull_held == skull + 1u) return 0;
    for (unsigned k = 0; k < gameplay.pickup_save_count; k++) {
        const gameplay_pickup_save_t *r = &gameplay.pickup_save[k];
        if ((r->id >> 24) == 0x54u && ((r->id >> 20) & 15u) == skull && r->remaining) return 0;
    }
    return 1;
}
static uint32_t state = 4242u;
static uint32_t rnd(void) { state = state * 1664525u + 1013904223u; return state >> 8; }
int main(void) {
    long checks = 0, bad = 0, with_drop = 0;
    for (int trial = 0; trial < 6000; trial++) {
        gameplay.pickup_save_count = rnd() %% 60;
        skull_drop_seen = 0;
        const int drops = rnd() %% 3 == 0 ? 0 : (int)(rnd() %% 4);   /* skull_drop calls this session */
        for (unsigned k = 0; k < gameplay.pickup_save_count; k++) {
            static const uint32_t spaces[] = { 0x20000000u, 0x40000000u, 0x53000000u, 0x10000000u };
            gameplay.pickup_save[k].id = spaces[rnd() %% 4] | (rnd() & 0xfffffu) | ((rnd() %% 8) << 20);
            gameplay.pickup_save[k].remaining = (uint16_t)(rnd() %% 3);
        }
        for (int d = 0; d < drops && gameplay.pickup_save_count < 768; d++) {   /* skull_drop: a 'T' row, the flag set after the spawn */
            const unsigned slot = rnd() %% (gameplay.pickup_save_count + 1);
            for (unsigned k = gameplay.pickup_save_count; k > slot; k--) gameplay.pickup_save[k] = gameplay.pickup_save[k - 1];
            gameplay.pickup_save[slot].id = 0x54000000u | ((rnd() %% 8) << 20) | (rnd() & 0xfffffu);
            gameplay.pickup_save[slot].remaining = (uint16_t)(rnd() %% 2);   /* 0: picked up again (spent), 1: still lying */
            gameplay.pickup_save_count++;
            skull_drop_seen = 1;
        }
        with_drop += skull_drop_seen;
        for (skull_held = 0; skull_held < 9; skull_held++)
            for (unsigned skull = 0; skull < 8; skull++) {
                checks++;
                if (skull_free(skull) != skull_free_scan(skull)) bad++;
            }
    }
    printf("checks %%ld with_drop %%ld bad %%ld\n", checks, with_drop, bad);
    return bad != 0;
}
''' % skull_free_source().replace("%", "%%")


@unittest.skipUnless(CC, "host compiler unavailable")
class SkullFreeStickyTests(unittest.TestCase):
    def test_same_answer_as_the_full_scan(self):
        with tempfile.TemporaryDirectory() as folder:
            c = Path(folder) / "free.c"
            exe = Path(folder) / "free.exe"
            c.write_text(HARNESS)
            build = subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("bad 0", run.stdout)
            self.assertNotIn("with_drop 0 ", run.stdout)   # the dropped case was really exercised

    def test_the_only_writer_of_a_t_id_is_skull_drop(self):
        for pattern in (r"0x54000000u", r"SKULL_DROP_ID\("):
            hits = [m.start() for m in re.finditer(pattern, LEVEL)]
            # the define, and for SKULL_DROP_ID the one use in skull_drop
            self.assertLessEqual(len(hits), 2, pattern)
        drop = LEVEL[LEVEL.index("static void skull_drop(const float feet[3]) {"):]
        drop = drop[:drop.index("\n}\n")]
        self.assertIn("SKULL_DROP_ID(skull,skull_drop_serial++)", drop)
        self.assertIn("if(gameplay_spawn_pickup(&gameplay,id,0,GP_PICKUP_SKULL,skull+1u,pos)>=0) { skull_held=0;skull_two=0;skull_drop_seen=1;viewmodel_init(); }", drop)
        self.assertIn("static uint8_t skull_drop_seen;", LEVEL)
        self.assertEqual(LEVEL.count("skull_drop_seen=1"), 1)   # sticky: never cleared, a stale 1 only costs the scan
        self.assertNotIn("skull_drop_seen=0", LEVEL)
        self.assertNotIn("skull_drop_seen = 0", LEVEL)


if __name__ == "__main__":
    unittest.main()

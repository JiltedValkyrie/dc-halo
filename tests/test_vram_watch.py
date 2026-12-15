"""src/vram_watch.c on the host: a write is looked up in the live blocks and only prints a row;
a watched picture prints one row when its words change, and is dropped when its block is
freed."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

STUBS = {
    "arch/timer.h": """#pragma once
#include <stdint.h>
uint64_t timer_us_gettime64(void);
""",
    "dc/pvr.h": """#pragma once
#include <stddef.h>
typedef void *pvr_ptr_t;
""",
    "sh4der_pvrx.h": """#pragma once
#include <stdint.h>
""",
}

MAIN = r"""
#include <stdio.h>
#include <stdint.h>
#include "vram_copy.h"
#include "vram_watch.h"

static uint64_t now_us;
uint64_t timer_us_gettime64(void) { return now_us; }
void vram_copy_note_write(pvr_ptr_t vram, uint32_t bytes, void *caller) {
    (void)vram; (void)bytes; (void)caller;
}
uint32_t vram_copy_note_count(void) { return 0; }
int vram_copy_last_over(uint32_t vram, uint32_t bytes, uint32_t since, vram_copy_note_t *out) {
    (void)vram; (void)bytes; (void)since; (void)out;
    return 0;
}

static char pool[1024] __attribute__((aligned(32)));
static uint32_t picture[64] __attribute__((aligned(32)));

enum {
    PASSED,
    FAIL_NOT_REACHED
};

int main(void) {
    vram_live_reset();
    vram_live_add(pool, 100);
    vram_live_add(pool + 256, 64);
    puts("inside");
    vram_live_check(pool + 32, 64, 0);        /* inside the first block (100 B rounds to 128) */
    vram_live_check(pool + 256, 64, 0);       /* exactly the second block */
    puts("past the end");
    vram_live_check(pool + 96, 64, 0);        /* runs over the first block's end */
    puts("in a gap");
    vram_live_check(pool + 160, 32, 0);       /* between the blocks */
    vram_live_remove(pool);
    puts("freed");
    vram_live_check(pool + 32, 32, 0);        /* the first block is gone */
    puts("table off");
    for (unsigned i = 0; i < 1100; i++)
        vram_live_add((void *)(uintptr_t)(0x100000u + i * 64u), 32);
    vram_live_check(pool + 700, 32, 0);       /* the check is off: no second row */

    vram_live_reset();
    for (unsigned i = 0; i < 64; i++)
        picture[i] = 0x1000u + i;
    vram_live_add(picture, sizeof(picture));
    vram_picture_watch(picture, sizeof(picture), "FX sheet", 3);
    puts("unchanged");
    vram_watch_pass(0);
    puts("changed");
    picture[0] = 7;
    vram_watch_pass(1);
    puts("second pass");
    picture[1] = 9;
    vram_watch_pass(0);                       /* the picture has its row: no second one */
    puts("freed picture");
    vram_picture_watch(picture, sizeof(picture), "sky part", 1);   /* again: fresh words */
    vram_watch_pass(0);
    picture[4] = 5;
    vram_live_remove(picture);                /* freed: no longer watched */
    vram_watch_pass(0);
    puts("tick");
    now_us = 1000000u;
    vram_live_reset();
    picture[0] = 1;
    vram_picture_watch(picture, sizeof(picture), "FX sheet", 4);
    vram_picture_watch((char *)picture + 2, 64, "crooked", 0);   /* not 4-aligned: refused */
    vram_watch_tick();                        /* not armed: no pass */
    picture[0] = 2;
    vram_watch_tick();
    vram_watch_arm();
    now_us = 1500000u;
    vram_watch_tick();                        /* under a second since the load: no pass */
    now_us = 2100000u;
    vram_watch_tick();                        /* the first pass, with the summary */
    vram_watch_disarm();
    puts("after disarm");
    picture[4] = 6;
    now_us = 9000000u;
    vram_watch_tick();
    return PASSED;
}
"""


class VramWatch(unittest.TestCase):
    def test_rows_only_where_a_write_or_picture_is_wrong(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            stub = Path(tmp) / "stub"
            for name, text in STUBS.items():
                path = stub / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text, encoding="utf-8")
            main, exe = Path(tmp) / "main.c", Path(tmp) / "watch.exe"
            main.write_text(MAIN, encoding="utf-8")
            built = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror",
                                    "-DSERIAL_VERBOSE=1",
                                    "-I", str(stub), "-I", str(ROOT / "src"), str(main),
                                    str(ROOT / "src" / "vram_watch.c"), "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(built.returncode, 0, built.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, "failed check %d" % run.returncode)
            sections = {}
            current = None
            for line in run.stdout.splitlines():
                if line in ("inside", "past the end", "in a gap", "freed", "table off",
                            "unchanged", "changed", "second pass", "freed picture", "tick",
                            "after disarm"):
                    current = line
                    sections[current] = []
                elif current is None:
                    sections.setdefault("start", []).append(line)
                else:
                    sections[current].append(line)
            self.assertEqual(sections.get("start", []), [])
            self.assertEqual(sections["inside"], [])
            self.assertEqual(len(sections["past the end"]), 1)
            self.assertTrue(sections["past the end"][0].startswith(
                "VRAM LIVE: a write of 64 B to"))
            self.assertEqual(len(sections["in a gap"]), 1)
            self.assertEqual(len(sections["freed"]), 1)
            self.assertEqual(len(sections["table off"]), 1)
            self.assertIn("the live-block check is off", sections["table off"][0])
            self.assertEqual(sections["unchanged"], [])
            changed = sections["changed"]
            self.assertEqual(len(changed), 2)
            self.assertIn("VRAM VERIFY: FX sheet 3", changed[0])
            self.assertIn("1 of 16 words differ", changed[0])
            self.assertIn("no CPU write over it among the last 64", changed[0])
            self.assertIn("1 pictures checked, 1 overwritten", changed[1])
            self.assertEqual(sections["second pass"], [])
            self.assertEqual(sections["freed picture"], [])
            tick = sections["tick"]
            self.assertEqual(len(tick), 2)
            self.assertIn("VRAM VERIFY: FX sheet 4", tick[0])
            self.assertIn("1 pictures checked, 1 overwritten", tick[1])
            self.assertEqual(sections["after disarm"], [])


if __name__ == "__main__":
    unittest.main()

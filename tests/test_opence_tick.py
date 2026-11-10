"""Native scheduler contract and source-derived frame-budget oracle; no gameplay."""
import hashlib
import os
from tests.opence_path import config_value
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
REVISION = "899219cc0a14b03bc12f0517a1e9ee4c37158af8"
CC = shutil.which(os.environ.get("CC", "gcc"))


class NativeTick(unittest.TestCase):
    def test_hold_life_reset_and_completed_tokens(self):
        if not CC:
            self.skipTest("requires host C compiler")
        with tempfile.TemporaryDirectory(prefix="opence-tick-") as tmp:
            for mode, flags in (("strict", []), ("fast", ["-ffast-math", "-ffp-contract=fast"]),
                                ("sanitize", ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"])):
                with self.subTest(mode=mode):
                    host_cc.skip_unless_sanitizer(self, flags, CC)
                    exe = Path(tmp) / (mode + ".exe")
                    subprocess.run([host_cc.cc_for(flags, CC), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                                    "-I", str(ROOT / "src"), str(ROOT / "tests/opence_tick_test.c"),
                                    str(ROOT / "src/net/opence_tick.c"), str(ROOT / "src/net/opence_clock.c"),
                                    "-o", str(exe)], check=True, timeout=60)
                    result = subprocess.run([str(exe)], text=True, capture_output=True, timeout=30)
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                    self.assertIn("opence_tick: 0 failures", result.stdout)
                    print(mode, result.stdout.strip())

    def test_pinned_native_frame_budget(self):
        if not CC or not config_value("OPENCE_SOURCE"):
            self.skipTest("requires host compiler and pinned OpenCE source")
        source = Path(config_value("OPENCE_SOURCE"))
        if source.name == "source":
            source = source.parent
        raw = subprocess.run(["git", "-C", str(source), "show", REVISION + ":source/game/game_time.c"],
                             capture_output=True, check=True, timeout=30).stdout
        native = raw.decode("utf-8")
        begin = native.index("\t\t\tgame_time = time_delta_sec + game_time_globals->leftover_dt;")
        end = native.index("\n\t\t\t/* port: debug.fixed_step", begin)
        algorithm = native[begin:end]
        # Unchanged native calculation, with only its surrounding scalar types,
        # globals and fixed distributed-client connection/speed supplied.
        harness = r'''
#include "net/opence_tick.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
typedef float real;
#define SOME_LARGE_NUMBER_OF_TICKS 30000
static struct { float leftover_dt; } globals, *game_time_globals = &globals;
static long native_due(float time_delta_sec) {
    real game_time, ticks_elapsed_real, ticks_per_second = 30.0f;
    long ticks_elapsed, connection = 30;
    int discard_leftover_time = 1;
ALGORITHM
    return ticks_elapsed;
}
int main(void) {
    opence_tick_t s; opence_player_state_t p = {0};
    opence_tick_init(&s);
    if (!opence_tick_start(&s, 1, 1, 0)) return 1;
    p.active=1;p.content_revision=1;p.roster[0]=0;p.roster[1]=1;
    p.player[0].valid=15;p.player[0].local_generation=1;p.player[0].native_id=1;
    p.player[0].unit.flags=OPENCE_UNIT_ALIVE|OPENCE_UNIT_PLACED;
    if(opence_tick_bind(&s,&p)!=1 || !opence_tick_ack_reset(&s,s.epoch)) return 2;
    opence_clock_update_t host={0,0,0,0};
    /* Compare before and after real first-clock hold, including fractions. */
    unsigned checks=0;
    for(unsigned held=0;held<2;held++) {
        if(held) opence_tick_observe(&s,&host);
        for(unsigned n=0;n<50000;n++) {
            float dt=(float)((n*7919u)%5001u)/100000.0f;
            if(n%97u==0)dt=2.0f;
            if(n%53u==0)dt=1.0f/60.0f;
            long want=native_due(dt);
            int got=opence_tick_frame(&s,dt);
            if(got!=(held?want:0) || fabsf(s.fraction-globals.leftover_dt)>0.000002f) {
                printf("mismatch %u %u dt %.9g due %d/%ld fraction %.9g/%.9g\n",
                       held,n,dt,got,want,s.fraction,globals.leftover_dt);return 3;
            }
            for(int i=0;i<got;i++) {opence_tick_token_t t;
                if(!opence_tick_begin(&s,&t)||!opence_tick_complete(&s,&t))return 4;}
            checks++;
        }
    }
    printf("native frame-budget oracle: %u frames\n",checks);
    return 0;
}
'''.replace("ALGORITHM", algorithm)
        with tempfile.TemporaryDirectory(prefix="opence-tick-oracle-") as tmp:
            c = Path(tmp) / "oracle.c"
            c.write_text(harness, encoding="utf-8")
            for mode, flags in (("strict", []), ("fast", ["-ffast-math", "-ffp-contract=fast"])):
                exe = Path(tmp) / (mode + ".exe")
                subprocess.run([host_cc.cc_for(flags, CC), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                                "-I", str(ROOT / "src"), str(c), str(ROOT / "src/net/opence_tick.c"),
                                str(ROOT / "src/net/opence_clock.c"), "-lm", "-o", str(exe)],
                               check=True, timeout=60)
                result = subprocess.run([str(exe)], text=True, capture_output=True, timeout=30)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                self.assertIn("100000 frames", result.stdout)
                print(mode, result.stdout.strip(), "source sha256", hashlib.sha256(raw).hexdigest())

    def test_clock_module_does_not_fake_gameplay_or_transport(self):
        code = (ROOT / "src/net/opence_tick.c").read_text(encoding="utf-8")
        for forbidden in ("malloc(", "calloc(", "realloc(", "send(", "socket(",
                          "opence_control_complete(", "opence_control_take(", "gameplay_update("):
            self.assertNotIn(forbidden, code)


if __name__ == "__main__":
    unittest.main()

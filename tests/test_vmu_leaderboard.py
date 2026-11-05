"""Portable actual LCD renderer: full counts, zero deaths, clipping and previews."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Leaderboard(unittest.TestCase):
    def test_actual_level_sample(self):
        cc = os.environ.get("CC") or shutil.which("gcc")
        if not cc:
            self.skipTest("host compiler unavailable")
        source = (ROOT / "src/level.c").read_text()
        start = source.index("void vmu_match_leaderboard(")
        hook = source[start:source.index("\n}\n", start) + 3]
        fixture = r'''
#include <assert.h>
#include "mp_carnage.h"
#include "net_proto.h"
#include "vmu_leaderboard.h"
typedef struct { int role; unsigned me; struct { char name[16]; } player[2]; } ticket_t;
typedef struct { struct { mp_game_t game; } match;
    struct { ticket_t ticket; int guest_valid; } online; int ready; } mp_run_t;
static mp_run_t *mp_run;
static int mp_mode,mp_leave,connected=1;
static int mp_net_match_state(const ticket_t *t) { (void)t;return connected; }
static unsigned mp_level_me(const mp_run_t *r) { return r->online.ticket.me; }
'''
        fixture += hook + r'''
int main(void) {
    mp_run_t r={0}; uint8_t got[192],want[192];
    mp_run=&r;mp_mode=2;r.ready=1;r.match.game.count=2;
    r.match.game.p[0].in_game=r.match.game.p[1].in_game=1;
    r.match.game.p[1].score=20;r.match.game.p[1].kills=25;r.match.game.p[1].deaths=5;
    strcpy(r.online.ticket.player[0].name,"HOST");
    strcpy(r.online.ticket.player[1].name,"GUEST");
    r.online.ticket.role=NET_ROLE_HOST;r.match.game.name[1]="GUEST";
    vmu_match_leaderboard(got,0);
    vmu_leaderboard_render(want,"GUEST",1,0,2,25,5,0);assert(!memcmp(got,want,192));
    r.online.ticket.role=NET_ROLE_GUEST;r.online.ticket.me=1;r.online.guest_valid=1;r.match.game.name[1]="HOST";
    vmu_match_leaderboard(got,0);
    vmu_leaderboard_render(want,"HOST",1,0,2,25,5,0);assert(!memcmp(got,want,192));
    vmu_match_leaderboard(got,3000);
    vmu_leaderboard_render(want,"GUEST",2,1,2,0,0,1);assert(!memcmp(got,want,192));
    vmu_leaderboard_render(want,NULL,0,0,0,0,0,0);
    r.online.guest_valid=0;vmu_match_leaderboard(got,0);assert(!memcmp(got,want,192));
    r.online.guest_valid=1;mp_mode=3;vmu_match_leaderboard(got,0);assert(!memcmp(got,want,192));
    mp_mode=2;mp_leave=1;vmu_match_leaderboard(got,0);assert(!memcmp(got,want,192));
    mp_leave=0;connected=-1;vmu_match_leaderboard(got,0);assert(!memcmp(got,want,192));
    connected=1;mp_run=NULL;vmu_match_leaderboard(got,0);assert(!memcmp(got,want,192));
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "sample.c"
            path.write_text(fixture)
            exe = Path(tmp) / "sample.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", str(ROOT / "src"), "-I", str(Path(os.environ.get("SH4ZAM", ROOT / "third_party/sh4zam")) / "include"), str(path), "-lm", "-o", str(exe)],
                           check=True, timeout=60)
            subprocess.run([str(exe)], check=True, timeout=10)

    def test_actual_renderer(self):
        cc = os.environ.get("CC") or shutil.which("gcc")
        if not cc:
            self.skipTest("host compiler unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "leaderboard.exe"
            for flags in ([], ["-ffast-math"]):
                subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror",
                                *flags, "-I", str(ROOT / "src"),
                                str(ROOT / "tests/vmu_leaderboard_test.c"), "-o", str(exe)],
                               check=True, timeout=60)
                subprocess.run([str(exe), tmp], check=True, timeout=10)
                for name in ("local", "maximum", "zero", "unavailable"):
                    data = (Path(tmp) / (name + ".pgm")).read_bytes()
                    self.assertTrue(data.startswith(b"P5\n48 32\n255\n"))
                    self.assertEqual(len(data.split(b"\n", 3)[3]), 48 * 32)


if __name__ == "__main__":
    unittest.main()

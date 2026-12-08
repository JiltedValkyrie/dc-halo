"""Portable actual LCD renderer: full counts, zero deaths, clipping and previews; the level hook in DC and native crossplay matches."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tests.test_opence_native_lifecycle import source_function

ROOT = Path(__file__).resolve().parents[1]


class Leaderboard(unittest.TestCase):
    def level_sample(self, main, poc=False):
        cc = os.environ.get("CC") or shutil.which("gcc")
        if not cc:
            self.skipTest("host compiler unavailable")
        source = (ROOT / "src/level.c").read_text()
        # vmu_match_native (crossplay builds), vmu_match_active and vmu_match_leaderboard, preprocessor guards included.
        first = source.index("/* Synchronous sample: local game rows")
        last = source.index("\n}\n", source.index("void vmu_match_leaderboard(", first)) + 3
        hook = source[first:last]
        fixture = r"""
#include <assert.h>
#include <stdio.h>
#include "mp_carnage.h"
#include "net_proto.h"
#include "vmu_leaderboard.h"
#include "net/opence_distributed.h"
typedef struct { int role; unsigned me; struct { char name[16]; } player[2]; } ticket_t;
typedef struct { unsigned finished; } lobby_t;
typedef struct { lobby_t *lobby; int ready; struct { struct { unsigned local_slot; unsigned count; } players; } world; } native_t;
typedef struct { struct { mp_game_t game; } match;
    struct { ticket_t ticket; int guest_valid; } online; int ready; native_t *native; uint32_t last_tick; uint16_t end_ticks; } mp_run_t;
static mp_run_t *mp_run;
static int mp_mode,mp_leave,connected=1;
static int mp_net_match_state(const ticket_t *t) { (void)t;return connected; }
"""
        parts = [fixture]
        if "mp_native_statistics" in main:
            # The production authority callbacks that write the native rows, and the report latch they call.
            authority = (ROOT / "src/net/opence_level_authority.inc").read_text()
            parts.append("static uint64_t now_ms;\nstatic uint64_t timer_ms_gettime64(void) { return now_ms; }\n"
                         "static int mp_native_game_slot(const mp_run_t *r,unsigned slot) { return slot==r->native->world.players.local_slot?0:1; }\n")
            start, end = source_function(source, "mp_native_postgame_begin")
            parts.append(source[start:end])
            for name in ("mp_native_stat_short", "mp_native_stat_byte", "mp_native_statistics", "mp_native_rules"):
                start, end = source_function(authority, name)
                parts.append(authority[start:end])
        parts += [hook, main]
        defines = ["-DDCE_OPENCE_WORLD_PROBE=1", "-DDCE_CHUPATHINGY_POC=1"] if poc else []
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "sample.c"
            path.write_text("\n".join(parts))
            exe = Path(tmp) / "sample.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *defines,
                            "-I", str(ROOT / "src"), "-I", str(Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"), str(path), "-lm", "-o", str(exe)],
                           check=True, timeout=60)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=10)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("PASS", run.stdout)

    # Modes 1/2: the same board with and without a crossplay build; mode 3 stays empty without a bound native client.
    DC_MATCH = r"""
int main(void) {
    mp_run_t r={0}; uint8_t got[192],want[192];
    mp_run=&r;mp_mode=2;r.ready=1;r.match.game.count=2;
    r.match.game.p[0].in_game=r.match.game.p[1].in_game=1;
    r.match.game.p[1].score=20;r.match.game.p[1].kills=25;r.match.game.p[1].deaths=5;
    strcpy(r.online.ticket.player[0].name,"HOST");
    strcpy(r.online.ticket.player[1].name,"GUEST");
    r.online.ticket.role=NET_ROLE_HOST;r.match.game.name[0]="HOST";r.match.game.name[1]="GUEST";
    assert(vmu_match_active());
    vmu_match_leaderboard(got,0);
    vmu_leaderboard_render(want,"GUEST",1,0,2,25,5,0);assert(!memcmp(got,want,192));
    r.online.ticket.role=NET_ROLE_GUEST;r.online.ticket.me=1;r.online.guest_valid=1;r.match.game.name[0]="GUEST";r.match.game.name[1]="HOST";
    vmu_match_leaderboard(got,0);
    vmu_leaderboard_render(want,"HOST",1,0,2,25,5,0);assert(!memcmp(got,want,192));
    vmu_match_leaderboard(got,3000);
    vmu_leaderboard_render(want,"GUEST",2,1,2,0,0,1);assert(!memcmp(got,want,192));
    mp_mode=1;assert(vmu_match_active());vmu_match_leaderboard(got,3000);assert(!memcmp(got,want,192));
    mp_mode=2;
    vmu_leaderboard_render(want,NULL,0,0,0,0,0,0);
    r.online.guest_valid=0;vmu_match_leaderboard(got,0);assert(!memcmp(got,want,192));
    r.online.guest_valid=1;mp_mode=3;assert(!vmu_match_active());vmu_match_leaderboard(got,0);assert(!memcmp(got,want,192));
    mp_mode=2;mp_leave=1;assert(!vmu_match_active());vmu_match_leaderboard(got,0);assert(!memcmp(got,want,192));
    mp_leave=0;connected=-1;vmu_match_leaderboard(got,0);assert(!memcmp(got,want,192));
    connected=1;mp_run=NULL;assert(!vmu_match_active());vmu_match_leaderboard(got,0);assert(!memcmp(got,want,192));
    puts("DC match PASS");return 0;
}
"""

    # F-XP-VMU-LEADERBOARD: a native match, two players, the rows written by the production authority callbacks.
    NATIVE_MATCH = r"""
int main(void) {
    mp_run_t r={0}; lobby_t lobby={0}; native_t native={.lobby=&lobby}; uint8_t got[192],want[192];
    mp_run=&r;mp_mode=3;r.native=&native;native.world.players.local_slot=1;native.world.players.count=2;
    mp_variant_slayer(&r.match.game.v,0);r.match.game.count=2;
    r.match.game.p[0].in_game=r.match.game.p[1].in_game=1;
    vmu_leaderboard_render(want,NULL,0,0,0,0,0,0);
    assert(!vmu_match_active());vmu_match_leaderboard(got,0);assert(!memcmp(got,want,192));   /* not bound yet: LOADOUT, no zeros */
    r.ready=native.ready=1;assert(vmu_match_active());
    opence_player_statistics_t mine={0},peer={0};
    mine.kills[0]=12;mine.deaths=3;peer.kills[0]=4;peer.deaths=9;
    opence_slayer_player_t mine_rules={.individual_score=12,.team_score=12,.speed=16384},peer_rules={.individual_score=4,.team_score=4,.speed=16384};
    assert(mp_native_statistics(&r,1,&mine)==1 && mp_native_statistics(&r,0,&peer)==1);   /* native slot 1 is this console: game row 0 */
    assert(mp_native_rules(&r,1,&mine_rules)==1 && mp_native_rules(&r,0,&peer_rules)==1);
    vmu_match_leaderboard(got,0);
    vmu_leaderboard_render(want,mp_hud_name(&r.match.game,0),1,0,2,12,3,1);assert(!memcmp(got,want,192));
    vmu_match_leaderboard(got,3000);
    vmu_leaderboard_render(want,mp_hud_name(&r.match.game,1),2,1,2,4,9,0);assert(!memcmp(got,want,192));
    peer.kills[0]=15;peer_rules.individual_score=15;peer_rules.team_score=15;   /* the peer overtakes: the places swap */
    assert(mp_native_statistics(&r,0,&peer)==1 && mp_native_rules(&r,0,&peer_rules)==1);
    vmu_match_leaderboard(got,0);
    vmu_leaderboard_render(want,mp_hud_name(&r.match.game,1),1,0,2,15,9,0);assert(!memcmp(got,want,192));
    now_ms=5000;mine_rules.postgame_state=1;assert(mp_native_rules(&r,1,&mine_rules)==1 && r.match.game.over && r.last_tick==5000);   /* host ends: the report */
    assert(vmu_match_active());vmu_match_leaderboard(got,3000);   /* final scores stay through the report */
    vmu_leaderboard_render(want,mp_hud_name(&r.match.game,0),2,1,2,12,3,1);assert(!memcmp(got,want,192));
    vmu_leaderboard_render(want,NULL,0,0,0,0,0,0);
    mp_leave=1;assert(!vmu_match_active());vmu_match_leaderboard(got,0);assert(!memcmp(got,want,192));   /* left */
    mp_leave=0;native.ready=0;assert(!vmu_match_active());vmu_match_leaderboard(got,0);assert(!memcmp(got,want,192));
    native.ready=1;r.native=NULL;assert(!vmu_match_active());vmu_match_leaderboard(got,0);assert(!memcmp(got,want,192));
    puts("native match PASS");return 0;
}
"""

    def test_actual_level_sample(self):
        self.level_sample(self.DC_MATCH)

    def test_actual_level_sample_crossplay_build(self):
        self.level_sample(self.DC_MATCH, poc=True)

    def test_native_match_rows(self):
        self.level_sample(self.NATIVE_MATCH, poc=True)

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

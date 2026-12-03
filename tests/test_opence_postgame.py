"""Execute the production native report helpers with mocked rendering/input.

This checks presentation timing and exit semantics, not a rendered match.
World/lobby tests separately exercise final-score filtering and round sealing.
"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tests import host_cc
from tests.test_opence_native_lifecycle import source_function

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "cc"))

PREFIX = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define INPUT_ACCEPT 1u
#define INPUT_BACK 2u
#define MP_MAX_PLAYERS 8
typedef struct { int32_t score; float speed; int team; } mp_player_t;
typedef struct { int32_t postgame_state,team_score,individual_score; uint16_t speed; uint8_t target; } opence_slayer_player_t;
typedef struct { int over; struct { int teams; } v; mp_player_t p[MP_MAX_PLAYERS]; int32_t team_score[MP_MAX_PLAYERS]; } game_t;
typedef struct { game_t game; } match_t;
typedef struct { unsigned finished; } lobby_t;
typedef struct { struct { struct { unsigned count; } players; } world; lobby_t *lobby; unsigned ready; } native_t;
typedef struct { match_t match; native_t *native; uint32_t last_tick; uint16_t end_ticks; } mp_run_t;
typedef struct { int have_pad,have_keyboard; } controls_input_t;
static mp_run_t *mp_run;
static match_t *mp_live;
static int mp_leave,mp_quit,controller_missing,mp_pause_open,loading_error;
static uint64_t now;
static unsigned input_bits,draws,pauses;
static uint64_t timer_ms_gettime64(void) { return now; }
static unsigned controls_dc_menu_input(int *have) { *have=1;return input_bits; }
static void controls_dc_poll(controls_input_t *v,float dt) { (void)dt;v->have_pad=1;v->have_keyboard=0; }
static int mp_pause_frame(void) { mp_pause_open=0;pauses++;return 2; }
static void set_camera(void) {}
static void sync_actor_models(void) {}
static void dialogue_poll(void) {}
static void render(void) { draws++; }
static int mp_native_game_slot(const mp_run_t *r,unsigned slot) { (void)r;return (int)slot; }
static unsigned checks;
#define CHECK(x) do { checks++; if(!(x)){printf("FAIL %d: %s\n",__LINE__,#x);return 1;} }while(0)
'''

SUFFIX = r'''
int main(void) {
    lobby_t lobby={0}; native_t native={.world={.players={.count=2}},.lobby=&lobby,.ready=1};
    mp_run_t run={.native=&native};mp_run=&run;mp_live=&run.match;
    run.match.game.p[0].score=7;run.match.game.p[1].score=3;
    CHECK(mp_native_postgame_poll(&run)==0 && !mp_leave);
    lobby.finished=2;CHECK(mp_native_postgame_poll(&run)==1 && mp_leave && !run.last_tick && !run.match.game.over);
    mp_leave=0;
    lobby.finished=1;now=1000;CHECK(mp_native_postgame_poll(&run)==1);
    CHECK(run.last_tick==1000 && !run.end_ticks && run.match.game.over && !mp_leave);
    now=5000;CHECK(mp_native_postgame_poll(&run)==1 && run.last_tick==1000);
    opence_slayer_player_t final={.postgame_state=1,.individual_score=10,.team_score=10,.speed=16384};
    CHECK(mp_native_rules(&run,0,&final)==1 && run.match.game.p[0].score==10 && run.last_tick==1000);
    CHECK(mp_native_rules(&run,2,&final)==0);   /* #494: a slot past the players is absent (dropped), not malformed */
    CHECK(mp_native_postgame_ticks(1000,7999)==209);
    CHECK(mp_native_postgame_ticks(1000,8000)==210);
    CHECK(mp_native_postgame_ticks(1000,12999)==359);
    CHECK(mp_native_postgame_ticks(1000,13000)==MP_LEVEL_PROMPT_TICKS);
    CHECK(mp_native_postgame_ticks(1000,UINT32_MAX/2)==MP_LEVEL_PROMPT_TICKS);
    CHECK(mp_native_postgame_ticks(UINT32_MAX-1000,10999)==MP_LEVEL_PROMPT_TICKS);
    CHECK(mp_native_postgame_ticks(1,0)==0);
    now=8000;mp_pause_open=1;
    CHECK(mp_native_postgame_frame(&run,0.001f)==1 && run.end_ticks==210 && pauses==1);
    CHECK(!mp_pause_open && draws==1 && !controller_missing);
    input_bits=INPUT_ACCEPT;now=12999;
    CHECK(mp_native_postgame_frame(&run,0.5f)==1 && !mp_leave);
    now=13000;CHECK(mp_native_postgame_frame(&run,0.001f)==1 && !mp_leave); /* held before prompt */
    input_bits=0;CHECK(mp_native_postgame_frame(&run,0.001f)==1);
    input_bits=INPUT_ACCEPT;CHECK(mp_native_postgame_frame(&run,0.001f)==0 && mp_leave && !mp_quit);
    CHECK(run.match.game.p[0].score==10 && run.match.game.p[1].score==3);
    run.last_tick=0;run.end_ticks=0;run.match.game.over=1;lobby.finished=0;mp_leave=0;
    now=20000;CHECK(mp_native_rules(&run,0,&final)==1 && lobby.finished==1 && run.last_tick==20000);
    CHECK(mp_native_postgame_poll(&run)==1);
    input_bits=0;now=32000;CHECK(mp_native_postgame_frame(&run,0.001f)==1);
    input_bits=INPUT_BACK;CHECK(mp_native_postgame_frame(&run,0.001f)==0 && mp_leave && mp_quit);
    run.last_tick=0;run.end_ticks=0;run.match.game.over=0;mp_leave=0;mp_quit=0;now=0;
    CHECK(mp_native_postgame_poll(&run)==1 && run.last_tick==1);
    CHECK(mp_native_postgame_frame(&run,0.001f)==1 && !run.end_ticks && !mp_leave);
    run.match.game.over=0;now=100;
    CHECK(mp_native_postgame_frame(&run,0.001f)==1 && run.match.game.over); /* latched */
    native.ready=0;run.last_tick=0;run.match.game.over=1;lobby.finished=0;
    CHECK(mp_native_postgame_poll(&run)==1 && mp_leave && !run.last_tick);
    printf("native postgame: %u checks passed\n",checks);return 0;
}
'''


@unittest.skipUnless(CC, "requires a host C compiler")
class NativePostgame(unittest.TestCase):
    def fixture(self, sanitize=False):
        level = (ROOT / "src/level.c").read_text()
        tick = (ROOT / "src/net/opence_level_tick.inc").read_text()
        defines = "\n".join(line for line in level.splitlines()
                            if line.startswith(("#define MP_LEVEL_POSTGAME_DELAY_TICKS ",
                                                "#define MP_LEVEL_PROMPT_TICKS ")))
        parts = [PREFIX, defines]
        for name in ("mp_native_postgame_ticks", "mp_native_postgame_begin",
                     "mp_native_postgame_poll", "mp_end_frame"):
            start, end = source_function(level, name)
            parts.append(level[start:end])
        authority = (ROOT / "src/net/opence_level_authority.inc").read_text()
        start, end = source_function(authority, "mp_native_rules")
        parts.append(authority[start:end])
        start, end = source_function(tick, "mp_native_postgame_frame")
        parts.extend((tick[start:end], SUFFIX))
        # Dispatch to the tested report happens before reset/input/simulation.
        start, end = source_function(tick, "mp_native_frame")
        frame = tick[start:end]
        self.assertLess(frame.index("return mp_native_postgame_frame"), frame.index("n->tick.reset_pending"))
        # This function has mutually exclusive #if braces, so slice between
        # function boundaries instead of balancing the unpreprocessed text.
        poll = level.split("static void mp_level_poll(void) {", 1)[1].split("/* F15.e:", 1)[0]
        self.assertLess(poll.index("opence_lobby_poll(l)"), poll.index("mp_native_postgame_poll(mp_run)"))
        # #244 D1: the report returns only when nothing failed; a lobby or world failure during it reaches the error below.
        self.assertLess(poll.index("mp_native_postgame_poll(mp_run)"), poll.index("if (postgame && !l->failure && !mp_run->native->world.failure) return;"))
        self.assertLess(poll.index("if (postgame && !l->failure"), poll.index("if (postgame || !opence_lobby_probe_current(l)"))
        with tempfile.TemporaryDirectory() as tmp:
            source, exe = Path(tmp) / "postgame.c", Path(tmp) / "postgame"
            source.write_text("\n".join(parts))
            flags = ["-O1", "-g", "-fsanitize=address,undefined"] if sanitize else ["-O2"]
            host_cc.skip_unless_sanitizer(self, flags, CC)
            subprocess.run([host_cc.cc_for(flags, CC), "-std=c11", "-Wall", "-Wextra", "-Werror", *flags,
                            str(source), "-o", str(exe)], capture_output=True, check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("checks passed", run.stdout)
            print(run.stdout.strip())

    def test_native_report_timing_edges_and_scores(self):
        self.fixture()

    def test_native_report_sanitizers(self):
        self.fixture(True)


if __name__ == "__main__":
    unittest.main()

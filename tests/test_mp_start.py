"""Execute the production level's online entry/wait with host platform stubs.

Session/barrier behavior uses real menu_net.c in mp_net_menu_test.c. Here the
platform boundary is mocked so cancellation and failure cleanup can be tested
without pretending to have loaded a Dreamcast map or booted Flycast.
"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def function(text, signature):
    start = text.index(signature)
    end = text.index("\n}\n", start) + 3
    return text[start:end]


class MpStart(unittest.TestCase):
    def test_level_entry_and_wait(self):
        if not CC:
            self.skipTest("needs a host compiler")
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        source = r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>   /* before the assert macro below: SH4ZAM pulls in assert.h */
#include "menu.h"
#include "mp_net.h"
#include "controls_ui.h"
/* Do not let a ReleaseFast/NDEBUG host compiler erase the checks or the
 * production calls inside them. */
#undef assert
#define assert(c) do { if (!(c)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#c); exit(1); } } while (0)
enum { MP_SKILL_NORMAL=1 };
static char campaign_error[128];
static int loading_error, scenario, reads, shows, sleeps, loaded, ended, ran;
static int admitted, last_reason, role;
static mp_net_ticket_t offered;
static const mp_net_ticket_t *active;
static int asset_checks;
static void level_set_alt_chief(int on) { (void)on; }
static void mp_hang_watch_start(void) {}   /* #494: test images only */
static int mp_level_online_assets(void) { asset_checks++; return scenario!=6; }
static void controls_dc_poll(controls_input_t *in, float dt) {
    assert(dt>0.0f && dt<0.1f); memset(in,0,sizeof *in); reads++;
    if ((scenario==2 && reads==2) || (scenario==3 && (reads==1 || reads==3)))
        in->pad=1u<<PAD_B;
    if (scenario==4 && reads==2) in->keys[0x2a>>3]|=1u<<(0x2a&7);
}
static void loading_show(const char *stage, const char *note) {
    assert(stage && note); shows++;
}
static void thd_sleep(int ms) { assert(ms==16); assert(++sleeps<10); }
int mp_net_poll(mp_net_data_fn data, void *user) { assert(!data && !user); return 0; }
static unsigned long long timer_ms_gettime64(void) { return 0; }
int mp_net_directory_drained(void) { return 1; }
int mp_net_take_load(mp_net_ticket_t *ticket) {
    if (!admitted) return 0;
    admitted=0; *ticket=offered; return 1;
}
int mp_net_loaded(const mp_net_ticket_t *ticket) {
    assert(ticket==active); loaded++; return scenario!=5;
}
int mp_net_match_state(const mp_net_ticket_t *ticket) {
    assert(ticket==active);
    if (scenario==1 && shows==3) return -1;
    return scenario==0 && shows==3;
}
void mp_net_finish(const mp_net_ticket_t *ticket, int reason) {
    assert(ticket); ended++; last_reason=reason;
}
static int mp_round_over, mp_quit;
int mp_net_next_round(const mp_net_ticket_t *ticket) { (void)ticket; return 0; }
static int level_multiplayer_run(const controls_t *ctl, const video_t *vid,
        unsigned map, int type, int team, unsigned bodies, int skill,
        int32_t score, int female, int armour, const mp_net_ticket_t *ticket, void *native_probe) {
    assert(!ctl && !vid && map==7 && type==1 && team==1 && bodies==1 &&
           skill==MP_SKILL_NORMAL && score==25 && female==1 && !armour);
    assert(!native_probe);
    assert(ticket && ticket->role==role && ticket->match.seed==177);
    ran++; return -1; /* failed real loader must unwind the same ticket */
}
'''
        source += function(level, "static int mp_level_wait_loaded(")
        source += function(level, "int level_multiplayer_online(")
        source += r'''
static void reset(int mode) {
    scenario=mode; reads=shows=sleeps=loaded=ended=ran=loading_error=asset_checks=0;
    active=&offered;
}
int main(void) {
    reset(0); assert(mp_level_wait_loaded(active)==1);
    assert(loaded==1 && shows==3 && sleeps==2 && !ended);
    reset(1); assert(mp_level_wait_loaded(active)==-1);
    assert(loaded==1 && shows==3 && sleeps==2 && !ended);
    reset(2); assert(mp_level_wait_loaded(active)==0);
    assert(loaded==1 && shows==1 && ended==1 && last_reason==NET_R_QUIT);
    reset(3); assert(mp_level_wait_loaded(active)==0); /* held B needs release */
    assert(reads==3 && shows==2 && ended==1);
    reset(4); assert(mp_level_wait_loaded(active)==0); /* keyboard Backspace */
    assert(reads==2 && ended==1);
    reset(5); assert(mp_level_wait_loaded(active)==-1);
    assert(loaded==1 && !reads && !shows);
    reset(0); loading_error=1; assert(mp_level_wait_loaded(active)==-1);
    assert(!loaded && !reads && !shows && !asset_checks); /* failed assets never say LOADED */
    reset(6); assert(mp_level_wait_loaded(active)==-1);
    assert(asset_checks==1 && !loaded && !reads && !shows); /* old timing never crosses LOADED */
    reset(0); admitted=0;
    assert(level_multiplayer_online(NULL,NULL,1,0)==-1 && !ran && !ended);
    assert(strstr(campaign_error,"no current network match"));
    for (role=NET_ROLE_HOST; role<=NET_ROLE_GUEST; role++) {
        reset(0); admitted=1;
        offered=(mp_net_ticket_t){.match={1,7,1,25,177,1234},.nonce={19,19},.humans=2,.me=role==NET_ROLE_HOST?0:1,.role=role};
        offered.player[role==NET_ROLE_HOST ? 0 : 1].colour=170;
        assert(level_multiplayer_online(NULL,NULL,1,0)==-1);
        assert(ran==1 && ended==1 && last_reason==NET_R_CLOSED && !admitted);
    }
    puts("mp_start: PASS"); return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            c = Path(tmp) / "start.c"
            c.write_text(source, encoding="utf-8")
            exe = Path(tmp) / "start.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "third_party/SH4DER-PVR/include"), str(c), "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=20)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("mp_start: PASS", run.stdout)

    def test_online_barrier_precedes_simulation(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        view = level[level.index("static int level_view_match("):]
        view = view[:view.index("\n/* Lazily fetch scene-created actors")]
        self.assertLess(view.index("HEAP after load:"), view.index("mp_level_wait_loaded(online)"))
        self.assertLess(view.index("mp_level_wait_loaded(online)"), view.index("gameplay_update("))
        gate = view[view.index("    if (online\n"):view.index("    float fps_acc = 0;")]
        self.assertIn("if (ready <= 0)", gate)
        self.assertIn("goto cleanup;", gate)  # cancellation/failure exits; RUN continues
        self.assertIn("last = timer_ms_gettime64();", gate)
        self.assertNotIn("network player simulation is not connected", gate)
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        self.assertIn("menu_net_load_ready && menu_net_load_ready()", menu)
        main = (ROOT / "src/main.c").read_text(encoding="utf-8")
        online = main[main.index("} else if(action==20)"):main.index("#endif", main.index("} else if(action==20)"))]
        self.assertIn("level_multiplayer_online(&menu.controls,&menu.video,", online)
        self.assertNotIn("menu.mp_map", online)  # immutable agreed ticket owns the map
        self.assertIn("if (status == 5 && !online && !native_probe) continue;", level)  # fresh ticket for online rematch


if __name__ == "__main__":
    unittest.main()

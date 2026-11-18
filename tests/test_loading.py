"""Exercise the actual chunked loader with successful and truncated files."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class LoadingTests(unittest.TestCase):
    def test_chunked_reads_and_short_read_progress(self):
        self.run_reader([])

    def test_multiplayer_services_audio_and_network_each_chunk(self):
        self.run_reader(["-DDCE_MULTIPLAYER=1", "-Wundef"])

    def run_reader(self, flags):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        source = (ROOT / "src/loading.c").read_text()
        reader = re.search(r"int loading_read\(.*?^\}", source, re.S | re.M).group()
        harness = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "loading_service.h"
static unsigned audio_calls, net_calls;
static void audio_tick(void) { audio_calls++; }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
int mp_net_poll(mp_net_data_fn on_data, void *user) {
    assert(!on_data && !user); /* loaders never deliver packets into simulation */
    net_calls++; return 0;
}
#endif
static size_t reported, expected;
static size_t overall_bytes;
static unsigned reports;
static void (*loading_tick)(void);   /* src/loading.c: the audio streams fed after every chunk (e194d43); never set here */
static uint64_t timer_ms_gettime64(void) { static uint64_t t;return t+=250; }
static void progress(size_t done,size_t total,int known) {
    assert(known && done<=total);reported=done;expected=total;reports++;
}
'''
        main = r'''
int main(void) {
    FILE *f=tmpfile();assert(f);
    static unsigned char input[150000], output[150000];
    for(unsigned i=0;i<sizeof(input);i++) input[i]=(unsigned char)i;
    assert(fwrite(input,1,sizeof(input),f)==sizeof(input));
    assert(loading_read(f,0,output,sizeof(output)));
    assert(!memcmp(input,output,sizeof(input)));
    assert(reported==sizeof(input) && expected==sizeof(input) && reports>=4);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    assert(net_calls==3); /* networking runs even with audio unset */
#else
    assert(net_calls==0); /* no link or symbol in a campaign build */
#endif
    loading_tick=audio_tick;
    assert(loading_read(f,0,output,70000));
    assert(audio_calls==2);
    loading_tick=NULL;
    assert(loading_read(f,0,output,1));
    assert(audio_calls==2);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    assert(net_calls==6); /* replacing/clearing audio never disables networking */
#endif
    reports=0;
    assert(!loading_read(f,100000,output,100000));
    assert(reported==50000 && expected==100000);
    assert(!memcmp(input+100000,output,50000));
    assert(loading_read(f,0,output,0));
    fclose(f);
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            c = Path(directory) / "loading_test.c"
            exe = Path(directory) / "loading_test.exe"
            c.write_text(harness + reader + main)
            subprocess.run([cc, "-Wall", "-Wextra", "-Werror", "-DDISC_UNBUFFERED=0", *flags, "-I", str(ROOT / "src"), str(c), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_screen_survives_a_full_pool_and_waits_for_its_render(self):
        """The real console's jumpy loading screen (tester build b97): a screen drawn from VRAM the level's textures were still filling."""
        source = (ROOT / "src/loading.c").read_text()
        draw = re.search(r"static void progress_draw\(size_t done,size_t total,int known\) \{.*?^\}", source, re.S | re.M).group()
        # the render itself is waited for before the sheets are freed (pvr_wait_ready only waits for its START)
        self.assertLess(draw.index("pvr_wait_render_done()"), draw.rindex("pvr_mem_free(texture)"))
        self.assertLess(draw.index("pvr_scene_finish()"), draw.index("pvr_wait_render_done()"))
        # no early return that drops the whole screen: the text sheet steps down (128 -> 64 -> 32 -> none rows, 0020fcb), only ever down in a session
        # the one return is the F-X10-OPENING-HOLDS hold fill (7b796dc): during a cinematic BSP swap hold the whole screen is a solid quad pair, so the sheet logic is skipped on purpose
        self.assertEqual(draw.count("return;"), 1)
        self.assertLess(draw.index("if(hold_fill_on && !CRUMB_ON) {"), draw.index("return;"))
        self.assertLess(draw.index("return;"), draw.index("text_rows=text_rows>64?64:text_rows>32?32:0"))
        self.assertIn("text_rows=text_rows>64?64:text_rows>32?32:0", draw)
        self.assertIn("text_rows=128", source)   # only a new session (calls 3 s apart) resets the choice
        # no loading art any more (user 2026-10-24): no art file, no art texture, no art in the pool; G7 (Gouache / Lead 2026-11-03): the backdrop is the last menu page's flat ink, zero RAM
        for gone in ("loading.rgb565", "art_pixels", "art_small", "load_art", "512*512*2", "pvr_poly_cxt_txr(&ctx,PVR_LIST_OP_POLY"):
            self.assertNotIn(gone, source)
        self.assertIn("backdrop_quad(0,480,1,ink,ink);", draw)
        self.assertNotIn("backdrop_palettes", source)
        self.assertIn("const mw_theme_t *th=mw_wash_theme;", draw)   # the theme the player last saw
        self.assertIn("quad(MW_LIST_X,LOADING_BAR_Y,bar_w,2,4,th->hair);", draw)   # a 2 px slate track at the list column's width
        # Parity review 11-03: a plain load keeps its banner (the Alpha map, a dropped save); a message on a short sheet puts its first line in the title's place
        self.assertIn("} else if(text_rows>=128 && banner[0]) {", draw)
        self.assertIn("stage_as_title?current_stage:loading_title_now()", draw)
        # whole pixels: the text sheet 1:1 (not stretched 1.25 x with no filter) and the quads rounded
        self.assertIn("quad(MW_LIST_X,LOADING_Y,512,(float)text_rows", draw)   # G7: the menu's left margin
        self.assertNotIn("quad(0,180,640,160", draw)
        self.assertIn("floorf(x*hud_scale_x+hud_off+0.5f)", source)
        self.assertIn("LOADING:", source)   # the serial diagnostics of the next real boot

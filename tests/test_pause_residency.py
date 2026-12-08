"""Exercise the actual resident pause loop with host input and resource sentinels."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

class PauseResidencyTests(unittest.TestCase):
    def test_resident_menu_lifecycle(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        source = (ROOT / "src/level.c").read_text()
        body = re.search(r"^static int resident_pause\(void\) \{.*?^\}", source, re.M | re.S).group()
        fixture = r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "menu.h"
#include "map.h"
static int sky_depth_legacy;   /* the sky depth switch of the VERBOSE pause menu (level.c; d4, 2026-10-23): stubbed */
static void pvr_set_zclip(float z) { (void)z; }
static float sky_zclip(int legacy) { return legacy ? 0.0001f : 1e-9f; }
static void shadow_proxy_sync(void) {}   /* the shadow proxy rows follow the shadow option on resume (level.c; f2): stubbed */
static void rumble_pause(int on) { (void)on; }   /* rumble.h: the pause silences the motor (2ca15e2, 72b3a8e): stubbed */
static void rumble_apply_strength(void) {}   /* level.c: RUMBLE STRENGTH read every pause frame: stubbed */
static void pause_fonts_sync(int open) { (void)open; }   /* level.c: the pause menu fonts in and out: stubbed */
static unsigned char subs_state;   /* level.c F-SUBTITLES: the pause's SUBTITLES toggle opens / closes the level's lines: stubbed */
static void subtitles_level_open(void) {}
static void subtitles_close(void) {}
#define prf_save_point(state, in_menu) 0   /* level.c #9: the profile save point at the pause open (tests/test_save_points.py): stubbed */
static int ff_profile_held;   /* FIREFIGHT FRAME RATE 60 holds its video profile in the menu: the resume does not save then (level.c; 77): 0 here */
#define PROFILE_JOB(job, statement) do { statement; } while(0)
#define MAPLE_FUNC_CONTROLLER 1
#define CONT_DPAD_UP 1
#define CONT_DPAD_DOWN 2
#define CONT_DPAD_LEFT 4
#define CONT_DPAD_RIGHT 8
#define CONT_A 16
#define CONT_B 32
#define CONT_START 64
#define CONT_LTRIG 128   /* the L / R triggers (controls_dc.c: the VIDEO page's tabs) */
#define CONT_RTRIG 256
typedef int maple_device_t;
typedef struct { unsigned buttons; int joyx,joyy; } cont_state_t;
static menu_t menu,*pause_menu=&menu;
static int pause_active,controller_missing,show_stats,campaign_mode=1,stats_valid;
static uint64_t stats_previous_end;
static unsigned sequence[256],cursor,length,draws,polls,saves,video_changes;
static cont_state_t pad;
static maple_device_t device;
static maple_device_t *maple_enum_type(int a,int b) { (void)a;(void)b;return &device; }
static cont_state_t *maple_dev_status(maple_device_t *d) {
    (void)d;assert(cursor<length);pad.buttons=sequence[cursor++];return &pad;
}
static uint64_t timer_ms_gettime64(void) { return cursor*20; }
/* controls_dc.c on the host: the same pad mapping, no keyboard, no capture */
static unsigned controls_dc_menu_input(int *have) {
    cont_state_t *st=maple_dev_status(maple_enum_type(0,MAPLE_FUNC_CONTROLLER));
    unsigned input=0;
    *have=1;
    if(st->buttons&CONT_DPAD_UP) input|=INPUT_UP;
    if(st->buttons&CONT_DPAD_DOWN) input|=INPUT_DOWN;
    if(st->buttons&CONT_DPAD_LEFT) input|=INPUT_LEFT;
    if(st->buttons&CONT_DPAD_RIGHT) input|=INPUT_RIGHT;
    if(st->buttons&(CONT_A|CONT_START)) input|=INPUT_ACCEPT;
    if(st->buttons&CONT_B) input|=INPUT_BACK;
    if(st->buttons&CONT_LTRIG) input|=INPUT_TAB_PREV;
    if(st->buttons&CONT_RTRIG) input|=INPUT_TAB_NEXT;
    return input;
}
static void controls_dc_service_capture(menu_t *m,unsigned *input) { (void)m;(void)input; }
static void dialogue_poll(void) { polls++; }
static int hud_silences;
static void hud_game_silence(void) { assert(pause_active);hud_silences++; }
static void render(void) { assert(pause_active);draws++; }
static void pvr_wait_ready(void) {}
static int save_result,save_calls;
static int save_result_after;
static const char *save_why="quit";
static int pause_save_calls;
static int save_write_ex(int won,int quiet) {
    assert(!won && quiet && pause_active && !strcmp(save_why,"pause"));
    pause_save_calls++;save_why="quit";return save_result;
}
static int level_save_for_quit(void) { save_calls++;return save_calls>1 ? save_result_after : save_result; }
static const char *level_save_message(void) { return "No VMU: game not saved."; }
#define TEX_FMT_BUMP 3
static float bump_far;
static int bump_screens=1;   /* F-BUMP-REMOVE: the BSP holds the a10 monitors screen */
static struct { unsigned fmt; } entries[3];
static struct { void *mem; int tried; } *textures;
#define texture_row_release(t) memset((t), 0, sizeof(*(t)))   /* level.c F-BITMAP-HDR-LAZY: the row reset (its header slot kept, none here) */
static unsigned entry_count=3, bump_frees, drains;
static void *bump_basis;
static void *detail_pool; static int32_t *detail_pool_slot; static uint32_t *detail_pool_stamp, detail_pool_used;
static void render_drain(void) { drains++; }
static void pvr_mem_free(void *p) { assert(drains);bump_frees++;free(p); }
#define tex_vram_free(t) pvr_mem_free((t)->mem)   /* level.c upload once (5db13719): no row borrows here, so the row's VRAM is freed */

static struct { struct { uint32_t objective; } state; } campaign;   /* the objective the pause screen names (hud_game.c hud_game_message_text) */
static int campaign_valid, checkpoint_valid;   /* #215: SAVE AND QUIT says nothing is saved without both (and on an Alpha map, map.c map_info) */
static int hud_game_message_text(int index,char *out,int cap) { (void)index;(void)cap;out[0]=0;return 0; }
static unsigned option_applies;
static void video_apply_options(const video_t *v) { assert(v==&menu.video);option_applies++; }   /* every resume */
static int settings_save(menu_t *m) { (void)m;saves++;return 0; }
static void dialogue_set_volumes(int a,int b) { assert(a==255);assert(b>=0 && b<=255); }
static int ambient_state;   /* the ambient loops go silent with the pause and come back with the resume, in strict pairs */
static void ambient_set_paused(int paused) { assert(pause_active);assert(paused==!ambient_state);ambient_state=paused; }
static int vehsound_state;   /* so do the vehicle loops (src/vehsound.c), in the same strict pairs */
static void vehsound_set_paused(int paused) { assert(pause_active);assert(paused==!vehsound_state);vehsound_state=paused; }
static int weapon_silences;   /* the held-weapon loops (src/weapon_audio.c) are stopped when the pause opens */
static void weapon_audio_silence(void) { assert(pause_active);weapon_silences++; }
static void script_loop_kill(void) { assert(pause_active); }   /* #363: the scripted sfx loop stops with the pause (its update starts it again) */
static int aivox;   /* the enemy and ally voices (src/aivox.c) are stopped when the pause opens */
static int aivox_silences;
static void aivox_silence(int *a) { assert(pause_active);assert(a==&aivox);aivox_silences++; }
"""
        cases = r"""
static void input(unsigned key) { sequence[length++]=key; }
static void tap(unsigned key) { input(0);input(key); }
static void begin(void) {
    menu_init(&menu);length=cursor=draws=polls=saves=video_changes=option_applies=0;
    show_stats=0;stats_previous_end=88;stats_valid=1;
    input(CONT_START);input(CONT_START); /* Opening START still held. */
}
static void check(int action) {
    assert(resident_pause()==action);
    assert(hud_silences==1);hud_silences=0; /* HUD alarm loops stop when the pause opens */
    assert(weapon_silences==1);weapon_silences=0; /* weapon loops stop when the pause opens */
    assert(!pause_active && !menu.launch_level);
    assert(!stats_previous_end && !stats_valid);
    assert(!video_changes && option_applies==1);
    assert(draws==length && polls==length);
    assert(saves==(show_stats!=0)); /* Debug setting now persists through settings_save. */
}
int main(void) {
    begin();tap(CONT_B);check(2);
    /* SAVE stays in pause; the write happens after its SAVING frame. */
    begin();tap(CONT_DPAD_UP);tap(CONT_DPAD_UP);tap(CONT_A);input(0);input(0);tap(CONT_B);check(2);
    assert(pause_save_calls==1 && menu.pause_save_result[0]);
    begin();show_stats=1;menu.dirty=1;tap(CONT_B);check(2);assert(show_stats && menu.debug_info);   /* the panel survives a pause (set on SETTINGS > DEBUG) */
    /* #215: RESTART CHECKPOINT, RESTART LEVEL and SAVE AND QUIT open a card with NO lit: A there goes back to the pause, RIGHT then A is YES */
    begin();tap(CONT_DPAD_DOWN);tap(CONT_A);tap(CONT_A);tap(CONT_B);check(2);   /* NO: nothing restarted, B resumes */
    begin();tap(CONT_DPAD_DOWN);tap(CONT_A);tap(CONT_DPAD_RIGHT);tap(CONT_A);check(3);
    begin();tap(CONT_DPAD_UP);tap(CONT_A);tap(CONT_DPAD_RIGHT);tap(CONT_A);check(4);
    begin();tap(CONT_DPAD_DOWN);tap(CONT_DPAD_DOWN);tap(CONT_DPAD_DOWN);tap(CONT_DPAD_DOWN);tap(CONT_A);   /* MAIN MENU */
    tap(CONT_A); /* Regular menu campaign entry returns to pause, no reload. */
    tap(CONT_B);check(2);
    /* a VIDEO tab from the resident menu: an option change applies on resume without a PVR restart (a new resolution waits for the next level) */
    begin();tap(CONT_DPAD_DOWN);tap(CONT_DPAD_DOWN);tap(CONT_DPAD_DOWN);tap(CONT_A);   /* SETTINGS */
    for(int r=0;r<menu_settings_rows(&menu);r++) if(menu_settings_row_id(&menu,r)==SROW_VIDEO) menu.settings_row=r;   /* a row index, not the id (hidden rows) */
    tap(CONT_A);                                                    /* VIDEO */
    tap(CONT_LTRIG);                                                /* L wraps from DISPLAY to EFFECTS */
    tap(CONT_DPAD_LEFT);                                            /* EFFECTS starts on particles: 128 -> 64 */
    tap(CONT_B);tap(CONT_B);tap(CONT_B);                            /* hub, pause, resume */
    assert(resident_pause()==2);
    assert(menu.video.particles==VIDEO_PARTICLE_BALANCED-1 && menu.page==PAGE_PAUSE);
    assert(!video_changes && option_applies==1 && saves==1 && !menu.dirty);
    assert(draws==length && !pause_active);
    /* XTREME at 320x240 in a running game: a failed save keeps the game, the options go back and the page says why; a saved one quits (4) */
    video_presets_active=VIDEO_PRESETS;   /* FIDELITY and XTREME left the menu (her spec 2026-11-12, VIDEO_PRESETS_ACTIVE 2): the 320x240 question stays tested through the four-row table the migration keeps */
    menu.video.res_index=1;
    begin();tap(CONT_DPAD_DOWN);tap(CONT_DPAD_DOWN);tap(CONT_DPAD_DOWN);tap(CONT_A);   /* SETTINGS */
    for(int r=0;r<menu_settings_rows(&menu);r++) if(menu_settings_row_id(&menu,r)==SROW_VIDEO) menu.settings_row=r;   /* a row index, not the id (hidden rows) */
    tap(CONT_A);   /* VIDEO */
    video_apply_preset(&menu.video,VIDEO_PRESET_FIDELITY);menu.video.res_index=1;
    save_result=0;save_calls=0;
    tap(CONT_DPAD_RIGHT);tap(CONT_A);                                /* XTREME: the warning, SAVE, MAIN MENU: the stub's save fails (first call) and the game goes on */
    tap(CONT_DPAD_RIGHT);tap(CONT_A);                                /* the options went back to FIDELITY: XTREME again, and this time the stub saves */
    save_result_after=1;
    assert(resident_pause()==4 && save_calls==2 && menu.video.res_index==0);
    video_presets_active=VIDEO_PRESETS_ACTIVE;
    menu.video.res_index=1;
    /* Real pause OFF cleanup: fence first, preserve colour textures, reset failed attempts. */
    textures=calloc(3,sizeof(*textures));
    entries[0].fmt=entries[2].fmt=TEX_FMT_BUMP; entries[1].fmt=1;
    textures[0].mem=malloc(4);textures[0].tried=1;
    textures[1].mem=malloc(4);textures[1].tried=1;
    textures[2].tried=1; bump_basis=malloc(4);
    begin();tap(CONT_B);assert(resident_pause()==2);
    assert(drains==1 && bump_frees==1 && !bump_basis);
    assert(!textures[0].mem && !textures[0].tried && !textures[2].tried);
    assert(textures[1].mem && textures[1].tried);
    /* ON retains the reloaded map; OFF frees it again. */
    bump_far=6; textures[0].mem=malloc(4);textures[0].tried=1;
    begin();tap(CONT_B);assert(resident_pause()==2);
    assert(bump_frees==1 && textures[0].mem);
    bump_far=0;begin();tap(CONT_B);assert(resident_pause()==2);
    assert(bump_frees==2 && drains==2 && !textures[0].tried);
    textures[2].tried=1;begin();tap(CONT_B);assert(resident_pause()==2);
    assert(drains==2 && !textures[2].tried); /* all failed, no resident map: retry still restored */
    /* F-BUMP-REMOVE: a BSP without the a10 monitors screen (bump_screens 0, bump_far 0): the resume frees no texture and keeps the detail pool and the bump frame (HEAD freed
     * the pool and bump_basis on every resume with BUMP MAP off) */
    bump_screens=0; bump_far=0; detail_pool=malloc(4); bump_basis=malloc(4);
    textures[0].mem=malloc(4);textures[0].tried=1;
    begin();tap(CONT_B);assert(resident_pause()==2);
    assert(bump_frees==2 && drains==2 && textures[0].mem && textures[0].tried && detail_pool && bump_basis);
    free(textures[0].mem);free(detail_pool);detail_pool=NULL;free(bump_basis);bump_basis=NULL;
    free(textures[1].mem);free(textures);
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as directory:
            c = Path(directory) / "pause.c"
            exe = Path(directory) / "pause.exe"
            c.write_text(fixture + body + cases)
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(c), str(ROOT / "src/menu.c"), str(ROOT / "src/lang.c"), str(ROOT / "src/controls.c"), str(ROOT / "src/map.c"), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

"""F142K KEEP ACROSS BSP: a gameplay BSP switch stays inside level_view (as the resident revert): the PVR, the paks and the models, graphs and textures the next BSP needs stay,
the rest is freed into holes BEFORE the load (peak never above a fresh load), and any failure or texture upload failure does the full load before a frame shows.
OpenCE scenario.c:1056 scenario_switch_structure_bsp swaps only the structure BSP. DEBUG COMPARE 'KEEP ACROSS BSP' (session only) turns it on; default OFF (her release ruling 2026-11-01): the old teardown."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


LEVEL = read("src/level.c")


def body(name):
    return re.search(r"^(?:static )?[^\n(]*\b" + name + r"\([^\n]*\) \{.*?^\}", LEVEL, re.S | re.M).group()


HOLES = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "dce_mem.h"
#define KEEP_HOLE_TAG UINT32_MAX
typedef struct { uint32_t tag; int data; } model_t;
static model_t models[8];
static uint32_t model_count, model_capacity = 8;
static unsigned frees;
static void free_model(model_t *m) { if (m->data) frees++; m->data = 0; }
'''

HOLES_MAIN = r'''
int main(void) {
    int bad = 0;
    model_t *m = model_slot_next();   /* no holes: the end, as before */
    if (m != &models[0]) bad |= 1;
    m->tag = 10; m->data = 1; model_slot_taken(m);
    m = model_slot_next(); m->tag = 11; m->data = 1; model_slot_taken(m);
    m = model_slot_next(); m->tag = 12; m->data = 1; model_slot_taken(m);
    if (model_count != 3) bad |= 2;
    free_model(&models[1]); memset(&models[1], 0, sizeof(model_t)); models[1].tag = KEEP_HOLE_TAG;   /* the switch's sweep */
    m = model_slot_next();
    if (m != &models[1]) bad |= 4;   /* the hole first */
    m->tag = 0;
    model_slot_failed(m);   /* a failed load leaves the hole a hole */
    if (models[1].tag != KEEP_HOLE_TAG || model_count != 3) bad |= 8;
    m = model_slot_next(); m->tag = 13; m->data = 1; model_slot_taken(m);
    if (m != &models[1] || model_count != 3) bad |= 16;   /* filled in place: the count does not move */
    m = model_slot_next(); model_slot_failed(m);   /* a failed end slot is zeroed, not a hole */
    if (models[3].tag != 0 || model_count != 3) bad |= 32;
    model_count = model_capacity;
    if (model_slot_next()) bad |= 64;   /* full and no hole */
    printf(bad ? "bad %d\n" : "ok\n", bad);
    return bad != 0;
}
'''


class KeepAcrossBsp(unittest.TestCase):
    @unittest.skipUnless(CC, "no host compiler")
    def test_hole_slots(self):
        taken = re.search(r"^static void model_slot_taken\(.*$", LEVEL, re.M).group()   # one line
        src = HOLES + body("model_slot_next") + "\n" + taken + "\n" + body("model_slot_failed") + "\n" + HOLES_MAIN
        with tempfile.TemporaryDirectory() as tmp:
            c = Path(tmp) / "t.c"
            c.write_text(src)
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(c), "-o", str(exe)], check=True)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual("ok", r.stdout.strip(), r.stdout)

    def test_gate_and_toggle(self):
        gate = body("level_switch_keep_ok")
        self.assertIn("if (!(dbg_bits & MENU_DBG_KEEP_ON) ||", gate)   # opt-in: a release image (debug_bits 0) never takes it
        for need in ("!campaign_mode", "cinema_mode", "firefight_mode", "loading_error", "coll_loaded()", "pvr_mode_matches(", "keep_build_set("):
            self.assertIn(need, gate)
        self.assertIn("if(transition==2 && level_switch_keep_ok(video)) goto bsp_switch;", LEVEL)
        self.assertLess(LEVEL.index("level_switch_keep_ok(video)) goto bsp_switch;"), LEVEL.index("if(transition) { paused=transition;break; }"))
        menu_h = read("src/menu.h")
        self.assertIn("MENU_DBG_KEEP_ON = 32768u, MENU_DBG_ALL = 65535u", menu_h)
        settings = read("src/settings.c")
        self.assertEqual(settings.count("MENU_DBG_REJECT_OFF | MENU_DBG_KEEP_ON"), 2)   # session only: never saved, never loaded (every boot starts OFF)
        menu_c = read("src/menu.c")
        self.assertIn("{ VROW_CMP_KEEP_ON, MENU_DBG_KEEP_ON }", menu_c)
        self.assertIn("m->video.debug_bits = menu_dev_image ? m->video.debug_bits & MENU_DBG_ALL : 0u;", menu_c)   # a release image: no debug bit, so OFF
        draw = read("src/menu_draw.c")
        self.assertIn('*label = "KEEP ACROSS BSP";', draw)
        self.assertIn('v->debug_bits & MENU_DBG_KEEP_ON ? "ON" : "OFF"', draw)

    def test_switch_frees_before_the_load_and_keeps_the_pvr(self):
        sw = body("level_bsp_switch")
        self.assertNotIn("pvr_shutdown", sw)
        self.assertNotIn("menu_pvr_start", sw)
        self.assertNotIn("hud_shutdown", sw)
        for step in ("sfx_shutdown();", "gameplay_clear_actors(&gameplay);", "unload_bsp();", "actor_death_reset(1);", "unload_models_resident();", "free_model(m);",
                     "m->tag = KEEP_HOLE_TAG;", "aim_cache_reset();", "trim_scene_textures();", "campaign_bsp_level_end();", "campaign_step(0, cam);",
                     "campaign_bsp_hold_named(keep_next_name);", "bsp_switch_keep = 1;", "KEEP: %s -> %s"):
            self.assertIn(step, sw)
        # everything is freed before the level_view reload runs (reload_scene): the peak is a fresh load's
        self.assertLess(sw.index("free_model(m);"), sw.index("bsp_switch_keep = 1;"))
        self.assertLess(sw.index("trim_scene_textures();"), sw.index("bsp_switch_keep = 1;"))
        self.assertIn("if(level_bsp_switch(name)==0) { name=keep_next_name;paused=0;goto reload_scene; }", LEVEL)
        self.assertIn("paused=2;goto cleanup;", LEVEL)   # the script moved on: the old path
        # trim without BSP materials (material_texture is NULL between the BSPs)
        self.assertIn("!keep && material_texture && j < counts[0]", body("trim_scene_textures"))
        # a freed texture loads as baked again: the load's shrinks are undone
        self.assertIn("if (!textures[i].mem) entries[i] = fresh[i];", sw)

    def test_keep_set(self):
        k = body("keep_build_set")
        for src in ("campaign.spawns", "CAMPAIGN_KIND_CARRIER", "placed_body_rows", "vehicle_model[i]", "held_models[k]", "grenade_models[g]",
                    "keep_mark_ptr(viewmodel)", "keep_mark_ptr(armsmodel)", "keep_mark_ptr(gun_models[w])", "keep_mark_ptr(hand_models[w])", "player_body",
                    "r[28] == 1 || (r[28] == 2 && !campaign_cryo_model(tag))"):
            self.assertIn(src, k)

    def test_traps_pinned(self):
        k = body("keep_build_set")
        sw = body("level_bsp_switch")
        # proxy_row double free: the shared-mesh copies (hands, body) are never freed or made again on a kept switch: kept with their owners, load_viewmodel skipped
        self.assertIn("if (models[j].shared_mesh)", k)
        self.assertIn("models[i].data == models[j].data", k)
        self.assertIn("!((resident_reload || bsp_switch_keep) && gun_models[0])) load_viewmodel(", LEVEL)
        self.assertIn("player_body < 0) player_body_load(", LEVEL)
        # door_far_p1: a kept blast door keeps its far model
        self.assertIn("keep_set[models[j].door_far_p1 - 1] = 1", k)
        # lift_model_find + jet_cache: caches keyed by array/count, or by a per-model slot checked against jet_gen
        self.assertIn("key_epoch != model_epoch", body("lift_model_find"))
        self.assertIn("model_epoch++;", sw)
        self.assertIn("jet_cache_reset();", sw)   # F57: a kept switch refills model slots, so the jet nozzles go: cache, slot count and the generation every jet_slot is checked against
        reset = body("jet_cache_reset")
        for src in ("dce_memset(jet_cache, 0, sizeof(jet_cache));", "jet_slots_used = 0;", "if (++jet_gen == 0) jet_gen = 1;"):
            self.assertIn(src, reset)
        self.assertIn("ta_model = NULL;", sw)
        # VRAM forget: matcap / shield / sun / shadow textures are only forgotten where the PVR restarts (the kept switch never does), so they are never made twice
        for fn in ("shadow_tex_forget();", "sun_tex_forget();", "matcap_tex_forget();", "shield_tex_forget();"):
            self.assertEqual(LEVEL.count(fn), 2, fn)
            self.assertIn(fn, body("level_pvr_start"))
            self.assertIn(fn, body("menu_pvr_start"))
        # the graphs: a hole is reused, a failed read leaves the slot's blob NULL (unload_models frees every slot below graph_count)
        g = body("load_graph_read")
        self.assertIn("graphs[gi].tag != KEEP_HOLE_TAG", g)
        self.assertIn("if (gi == graph_count) graph_count++;", g)
        self.assertIn("g->blob = NULL;", g)
        # the placement loop and load_slot fill holes first
        self.assertIn("model_t *nm = model_slot_next();", body("load_models"))
        self.assertIn("model_slot_next()", body("load_slot"))
        # the part buffer bound is the kept models' (a fresh load starts it from 0)
        self.assertIn("max_part_vertices = 0;", sw)

    def test_forced_upfail_and_failures_take_the_full_load(self):
        view = body("level_view")
        upfail = view.index("if (bsp_switch_keep && prof_upload_fails > 0)")
        self.assertIn("goto resident_fallback;", view[upfail:upfail + 400])
        self.assertIn("if (bsp_switch_keep && !keep_check_ok()) { resident_why = \"a kept model slot was empty\"; goto resident_fallback; }", view)
        fb = view[view.index("resident_fallback:"):]
        fb = fb[:fb.index("goto full_start;")]
        for step in ("unload_assets();", "hud_shutdown();", "bsp_switch_keep = 0;", "sfx_shutdown();"):
            self.assertIn(step, fb)
        start = view[view.index("full_start:"):]
        self.assertIn("level_pvr_start(video);", start[:200])   # the fallback is a fresh PVR, as today's load
        self.assertEqual(view.count("bsp_switch_keep ? \""), 3)   # load, collision, actor failures
        check = body("keep_check_ok")
        for need in ("placements[i].model >= model_count", "models[placements[i].model].tag == KEEP_HOLE_TAG", "gun_models[w]->tag == KEEP_HOLE_TAG", "models[player_body].tag == KEEP_HOLE_TAG"):
            self.assertIn(need, check)

    def test_flag_cleared(self):
        self.assertIn("resident_reload=0;bsp_switch_keep=0;", LEVEL)   # level_view start and its cleanup
        self.assertEqual(LEVEL.count("resident_reload=0;bsp_switch_keep=0;"), 2)
        self.assertIn('printf("KEEP: %s loaded in %lu ms (kept switch)\\n"', LEVEL)


if __name__ == "__main__":
    unittest.main()

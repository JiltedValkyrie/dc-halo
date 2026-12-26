"""Compile actual level.c floor/visibility functions against small host fixtures.

No KOS or game assets needed. Requires gcc and local SH4ZAM software backend.
"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class LevelRegressions(unittest.TestCase):
    def test_floor_formats_and_portal_budget(self):
        gcc = shutil.which(os.environ.get("CC", "gcc"))
        if not gcc:
            self.skipTest("host gcc not installed")
        source = (ROOT / "src/level.c").read_text()
        functions = []
        for name in ("screen_rect", "portal_walk", "compute_visibility", "floor_below"):
            match = re.search(r"^static [^\n]*\b" + name + r"\([^\n]*\) \{.*?^\}", source, re.M | re.S)
            self.assertIsNotNone(match, name)
            functions.append(match.group())
        defines = "\n".join(re.findall(r"^#define PORTAL_(?:DEPTH|WALK_MAX) .*", source, re.M))
        harness = r'''
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "portal_adj.h"
typedef struct { float x,y,z,u,v,lu,lv; uint32_t argb; } bsp_vertex;
typedef struct { uint16_t cluster,material; uint32_t first_index,index_count,first_vertex,vertex_count; float lo[3],hi[3]; uint32_t pad; } bsp_chunk;
typedef struct { int16_t front,back; uint32_t first_vert,vert_count; float centroid[3]; uint32_t pad; } bsp_portal;
static uint32_t counts[7],pvs_count,pvs_words,portal_walks;
static uint32_t pvs_rows[256],*pvs=pvs_rows,vis_bits[8];
static uint32_t portal_adj_start[257]; static uint16_t portal_adj_buf[512], *portal_adj_items=portal_adj_buf;
static uint8_t visible[256],has_rect[256];
static int16_t *leaf_clusters; /* NULL: legacy bounding-box path, cluster_at never reached */
static int cluster_at(const float p[3]) { (void)p; return -1; }
static float cluster_lo[256][3],cluster_hi[256][3],cluster_rect[256][4];
static float cam[3],focal=320,xsq=1,view_half_w=320,near_z=0.0625f;
static int portal_cull=1,portal_rects_on,portal_incomplete,bsp_strips;
static uint32_t prof_portal_overruns,prof_rect_rejected,prof_rect_bypassed,prof_clip_emit;
static shz_mat3x4_t view_mat;
static bsp_portal portals[256];
static uint32_t vis_pvs_f,vis_portal_f; static int vis_home_f=-1;   /* VERBOSE VIS counters compute_visibility fills */
static int gate_portal=-1;   /* door_gates_portal: this portal is covered by a shut door (portal_door.h) */
static int door_gates_portal(uint32_t portal) { return (int)portal==gate_portal; }
static void door_gate_frame(void) {}
static uint32_t vis_pvs_bits[8];   /* the home PVS as bits (the leak rule stays inside it) */
static uint8_t walk_open[256],walk_skipped[256];   /* F1 / A1 walk marks (level.c portal_walk) */
static int cam_home_last=-1, walk_mode=1, cinema_mode=0;   /* F3 / A5 (level.c compute_visibility) */
static struct {int on,have;} scam;
static void rebuild_adj(void) { portal_adj_build(portals,sizeof(bsp_portal),counts[5],counts[1],portal_adj_start,portal_adj_buf); }
static const float portal_verts[]={-1,-1,1, 1,-1,1, 0,1,1};
static bsp_chunk chunks[1];
static bsp_vertex vertices[4]={{.x=0,.y=0,.z=2},{.x=1,.y=0,.z=2},{.x=0,.y=1,.z=2},{.x=1,.y=1,.z=2}};
static const bsp_vertex *bsp_chunk_src(const bsp_chunk *c) { return &vertices[c->first_vertex]; }   /* level.c's, for a float BSP (F-BSP-VPACK) */
static uint16_t indices[32];
'''
        cases = r'''
static void floor_case(int strips, const uint16_t *stream, unsigned count) {
    bsp_strips=strips; counts[2]=1; visible[0]=1;
    chunks[0]=(bsp_chunk){.index_count=count,.vertex_count=4,.lo={0,0,2},.hi={1,1,2}};
    memcpy(indices,stream,count*sizeof(*stream));
}
static void setup_portals(unsigned n) {
    memset(counts,0,sizeof(counts)); memset(cam,0,sizeof(cam));
    memset(&view_mat,0,sizeof(view_mat)); view_mat.elem[0]=view_mat.elem[4]=view_mat.elem[8]=1;
    counts[1]=pvs_count=n; pvs_words=1; counts[5]=n-1; counts[6]=3;
    for(unsigned i=0;i<n;i++) {
        pvs_rows[i]=(1u<<n)-1;
        for(int k=0;k<3;k++) { cluster_lo[i][k]=-0.1f; cluster_hi[i][k]=0.1f; }
        if(i) { cluster_lo[i][2]=1; cluster_hi[i][2]=2; }
        portals[i]=(bsp_portal){.front=i,.back=i+1,.vert_count=3};
    }
    rebuild_adj();
}
int main(void) {
    const uint16_t list[]={0,1,2,2,1,3},strip[]={4,0,1,2,3};
    floor_case(0,list,6); assert(fabsf(floor_below(.75f,.75f,3)-2)<.0001f);
    floor_case(1,strip,5); assert(fabsf(floor_below(.25f,.25f,3)-2)<.0001f);
    assert(fabsf(floor_below(.75f,.75f,3)-2)<.0001f);
    assert(floor_below(.5f,.5f,1)<-1e20f);
    const uint16_t split[]={0,2,0,1,3,0,1,2,3,2,1,3};
    floor_case(1,split,12); assert(fabsf(floor_below(.75f,.75f,3)-2)<.0001f);
    const uint16_t bad[]={3,99,1,2};
    floor_case(1,bad,4); assert(floor_below(.25f,.25f,3)<-1e20f);
    const uint16_t truncated[]={6,0,1,2};
    floor_case(1,truncated,4); assert(floor_below(.25f,.25f,3)<-1e20f);
    setup_portals(18); compute_visibility();
    assert(portal_incomplete && portal_rects_on);   /* F1: an overrun keeps the rectangles on (finished walks narrow, the rest full screen) */
    for(unsigned i=0;i<18;i++) assert(visible[i]);
    assert(vis_bits[0]==(1u<<18)-1);
    setup_portals(3); counts[5]=1; rebuild_adj(); compute_visibility();
    assert(!portal_incomplete && portal_rects_on && visible[0] && visible[1] && !visible[2]);
    /* chain 0-1-2 (portals 0: 0-1, 1: 1-2): a shut door on portal 1 keeps cluster 1 and drops 2, on portal 0 drops both, none floods all */
    setup_portals(3); counts[5]=2; rebuild_adj(); gate_portal=-1; compute_visibility();
    assert(visible[0] && visible[1] && visible[2]);
    gate_portal=1; compute_visibility(); assert(visible[0] && visible[1] && !visible[2] && portal_rects_on);
    gate_portal=0; compute_visibility(); assert(visible[0] && !visible[1] && !visible[2]);
    gate_portal=-1;
    memset(has_rect,0,sizeof(has_rect)); portal_walks=PORTAL_WALK_MAX; portal_incomplete=0;
    const float screen[]={-1,-1,1,1}; const uint8_t allowed[256]={1,1,1};
    portal_walk(0,screen,0,allowed); assert(portal_incomplete);
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            cfile, executable = path / "level_regression.c", path / "level_regression.exe"
            cfile.write_text(harness + defines + "\nstatic float floor_below_in(float x, float y, float zmax, int cluster);\n" + "\n".join(functions) + cases)
            subprocess.run([gcc, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra",
                            "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(cfile),
                            str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"),
                            "-lm", "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)

    # ---- stage 3 wiring: the combat tables (weapons.bin v4) must reach every campaign actor and the player ----
    @staticmethod
    def _function(source, signature):
        start = source.index(signature)
        end = source.index("\n}\n", start)
        return source[start:end]

    def test_every_campaign_spawn_links_its_variant(self):
        # An actor without the link fights on the legacy numbers (the Normal-feels-like-Legendary bug).
        sites = []
        for path in sorted((ROOT / "src").glob("*.c")):
            if path.name == "gameplay.c":
                continue
            text = path.read_text(encoding="utf-8", errors="replace")
            sites += [(path.name, m.start()) for m in re.finditer(r"\bgameplay_spawn\(", text)]
        self.assertEqual([name for name, _ in sites], ["level.c"], "a new gameplay_spawn call site needs the variant link")
        source = (ROOT / "src/level.c").read_text(encoding="utf-8")
        body = self._function(source, "static void populate_actors(void) {")
        spawn = body.index("gameplay_spawn(")
        self.assertIn("vtag=spawn_variant_tag(s)", body)   # the squad's major upgrade picks the tag
        link = body.index("gameplay_set_actor_variant_tag(&gameplay,slot,vtag)")
        health = body.index("scripted_actor_health(s,")
        self.assertLess(spawn, link)
        self.assertLess(link, health, "the scripted health is a fraction of the linked maximum")
        self.assertIn("vlink==GP_VLINK_UNSET", body)
        self.assertNotRegex(body, r"a->variant_tag\s*=\s*s->variant_tag\s*;\s*[^\n]*gameplay_set_actor_variant")

    def test_player_maxima_reach_gameplay(self):
        source = (ROOT / "src/level.c").read_text(encoding="utf-8")
        event = self._function(source, "case CAMP_PLAYER_MAX:")
        self.assertIn("gameplay_set_player_max(&gameplay,e->value,(float)e->arg)", event)
        begin = self._function(source, "static int campaign_begin_state(unsigned difficulty) {")
        self.assertIn("gameplay_set_player_max(&gameplay,-1.0f,-1.0f)", begin)
        self.assertNotIn("player_max_body=100.0f", source)
        self.assertIn("static float player_max_body = 75.0f, player_max_shield = 75.0f;", source)
        apply = self._function(source, "static int save_apply(const save_t *s) {")
        self.assertIn("gameplay_set_player_max(&checkpoint.combat,s->max_body,s->max_shield)", apply)

    def test_headshot_voice_uses_the_instant_kill_flag(self):
        source = (ROOT / "src/level.c").read_text(encoding="utf-8")
        voice = self._function(source, "static void voice_event(")
        self.assertIn("GP_HITF_KILLED_INSTANTLY", voice)
        self.assertNotIn("GP_PART_HEAD", voice)

    def test_vehicle_table_survives_a_baked_scene_reload(self):
        """a30 cutscene_bridge: OpenCE keeps the Warthog (objects survive a BSP switch); the port's scene reload empties the table, so it is kept across the scene."""
        source = (ROOT / "src/level.c").read_text(encoding="utf-8")
        movie = source.index("if(event && event->type==CAMP_MOVIE) {")
        self.assertLess(source.index("vehicle_movie_keep_save();", movie), source.index("play_campaign_scene(scene,video)", movie))
        apply = self._function(source, "static void vehicle_movie_keep_apply(void) {")
        self.assertIn("cinema_mode", apply)             # the scene's own BSP load leaves it for the gameplay load
        self.assertIn("movie_keep_bsp == vehicle_bsp", apply)
        load = self._function(source, "static void vehicle_models_load(")
        self.assertLess(load.index("vehicle_checkpoint_apply();"), load.index("vehicle_movie_keep_apply();"))
        restore = self._function(source, "static void vehicle_checkpoint_restore(void) {")
        self.assertIn("vehicle_movie_keep_drop();", restore)   # a revert's table is the checkpoint's
        tele = source.index("if(e.type==CAMP_TELEPORT) {")
        self.assertIn("vehicle_player_leave();", source[tele:tele + 700])   # hs_object_orient: a seated unit leaves the seat first

    def test_vehicle_table_survives_a_gameplay_bsp_switch(self):
        """OpenCE objects.c keeps every vehicle across a structure BSP switch (only scenery and light fixtures are placed again, object_types.c
        _object_mask_remove_on_bsp_switch). The port keeps the static table through the BSP load (no copy, no heap block), carries the rows whose
        centre is inside the new BSP, and puts the player back in his seat."""
        source = (ROOT / "src/level.c").read_text(encoding="utf-8")
        campaign = self._function(source, "static int campaign_events(float dt) {")
        self.assertIn("if(e.type==CAMP_BSP) { vehicle_switch_save(); return 2; }", campaign)
        self.assertIn("{ vehicle_switch_save(); return 2; }", campaign[campaign.index("if(e.type==CAMP_TELEPORT)"):])   # the cross-BSP teleport too
        save = self._function(source, "static void vehicle_switch_save(void) {")
        self.assertNotIn("malloc", save)
        load = self._function(source, "static void vehicle_models_load(")
        self.assertIn("if (!carry) vehicles_init(&vehicles);", load)            # the table is kept in place across the switch
        self.assertLess(load.index("if (carry) vehicle_switch_rows();"), load.index("for (unsigned t = 0; t < vehicle_defs.type_count; t++)"))   # before the models: a carried type needs its model
        self.assertIn("used = vehicles.v[i].created && !vehicle_outside_bsp(&vehicles.v[i]) &&", load)   # a carried vehicle's model is loaded here
        self.assertLess(load.index("vehicle_markers_setup(t);"), load.index("if (carry) vehicle_switch_seats();"))   # the seat after the seats' markers
        recon = self._function(source, "static void vehicle_reconnect_row(int i, int bsp, int coll) {")
        self.assertIn("cluster_at(v->com)", recon)
        self.assertIn("VEH_F_OUTSIDE_BSP", recon)
        self.assertNotIn("malloc", recon)
        self.assertNotIn("vehicle_destroy", recon)
        rows = self._function(source, "static void vehicle_switch_rows(void) {")
        self.assertIn("vehicle_reconnect_row(i, loading_bsp, coll);", rows)
        self.assertNotIn("malloc", rows)
        self.assertNotIn("vehicle_destroy", rows)
        seats = self._function(source, "static void vehicle_switch_seats(void) {")
        self.assertIn("vehicle_player_frame(feet);", seats)
        self.assertNotIn("malloc", seats)
        reconcile = self._function(source, "static void vehicles_reconcile(void) {")
        self.assertIn("int exists = (carried && vehicle_placement_alive(pi)) || (in_bsp && (", reconcile)   # a carried row still dies with its script object
        populate = self._function(source, "static void populate_actors(void) {")
        self.assertIn("!(s->id<populate_rows && riding[s->id])", populate)   # a carried rider keeps its actor
        restore = self._function(source, "static void vehicle_checkpoint_restore(void) {")
        self.assertIn("vehicle_switch_clear();", restore)
        begin = source[source.index("static int campaign_begin_state(unsigned difficulty) {"):]
        self.assertIn("vehicle_switch_clear();", begin[:6000])
        done = source[source.index("done:\n    theatre_scene=-1;\n    free(loaded);"):]
        self.assertIn("vehicle_switch_clear();", done[:400])
        view = self._function(source, "int level_view(const char *name, const controls_t *controls, const video_t *video, int resume) {")
        fallback = view.index("an actor model did not load on the quick retry")   # the last fallback reload of the new BSP
        self.assertGreater(view.index("vehicle_switch_clear();"), fallback)   # a fallback reload keeps the carry; cleared once the BSP is in

    def test_campaign_refuses_a_missing_or_old_weapons_bin(self):
        source = (ROOT / "src/level.c").read_text(encoding="utf-8")
        start = source.index('weapon_defs_load_file(WEAPONS_FILE())')
        window = source[start:start + 900]
        self.assertIn("if (campaign_mode)", window)
        self.assertIn("campaign_error", window)
        self.assertIn("return -1", window)
        self.assertNotIn("weapons.bin v3", source)

    def test_bsp_placeholder_reserves_before_the_small_tables_and_frees_immediately_before_the_real_bsp_block(self):
        """F (heap fragmentation, her 2026-10-29 serial capture: d20_start wanted a 2,489,600 B contiguous block, the largest hole was 2,336 KB though
        11.6 MB was free in total). The placeholder must hold the heap's biggest available hole before door_collision_load / objcoll_load /
        scripted_objects_load / controls_load / vehicle_defs_load / campaign_begin_state (all read inside load_models, so they cannot simply run
        after it), and be freed at the LAST possible point -- immediately before load_assets' own BSP memalign, not any earlier (her review
        2026-10-29: freeing before the dialogue index / in-engine cutscene loads lets THEM carve the freed hole instead of the BSP getting it)."""
        source = (ROOT / "src/level.c").read_text(encoding="utf-8")
        reserve = self._function(source, "static void campaign_bsp_placeholder_reserve(unsigned map) {")
        self.assertIn("mi->bsps[i]", reserve)            # every BSP of the map, not only the one that is about to load
        self.assertIn("memalign(32, largest)", reserve)  # the same alignment load_assets uses for the real .dcb block
        free_fn = self._function(source, "static void campaign_bsp_placeholder_free(void) {")
        self.assertIn("campaign_bsp_placeholder = NULL", free_fn)   # a second free (the done: safety net) must be a no-op, not a double free
        begin = self._function(source, "int level_campaign(int action,unsigned difficulty,const controls_t *controls,const video_t *video,int music_volume) {")
        reserve_at = begin.index("campaign_bsp_placeholder_reserve(map_current());")
        load_at = begin.index("if(campaign_load(&campaign,map_file(package))<0) goto done;")
        door_at = begin.index('if(door_collision_load(map_file("campaign/doorcoll.pak"))')
        self.assertLess(load_at, reserve_at)        # the package decides the map before its BSPs can be sized
        self.assertLess(reserve_at, door_at)        # reserved before the first small persistent table (door_collision_load) runs
        # the real free lives in load_assets; level_campaign also hands an UNUSED hold back after level_view / play_campaign_scene returned (2026-10-30, an early failure), never between the reserve and the first view
        view_at = begin.index("status=forced_status ? forced_status : level_view(")
        self.assertNotIn("campaign_bsp_placeholder_free();", begin[begin.index("campaign_bsp_placeholder_reserve(map_current());"):begin.index('if(door_collision_load(map_file("campaign/doorcoll.pak"))')])
        done_at = begin.index("done:\n    theatre_scene=-1;\n    free(loaded);")
        self.assertLess(done_at, begin.index("campaign_bsp_placeholder_free();", done_at))   # every goto done between reserve and load_assets' real free also frees it (a no-op once load_assets already did)
        assets = self._function(source, "static int load_assets(const char *name) {")
        take_at = assets.index("bsp = campaign_bsp_hold_take((size_t)n);")   # #125: the hold is the BSP block itself, or goes back inside campaign_bsp_hold_take
        memalign_at = assets.index("if (!bsp) bsp = memalign(32, (size_t)n);")
        between = assets[take_at + len("bsp = campaign_bsp_hold_take((size_t)n);"):memalign_at]
        self.assertLess(take_at, memalign_at)                         # handed back immediately before the real BSP block
        self.assertEqual("", re.sub(r"/\*.*?\*/|\s+", "", between, flags=re.S))   # "immediately": no other statement (comments and whitespace aside) between the hand-back and the real memalign
        take = self._function(source, "static void *campaign_bsp_hold_take(size_t n) {")
        self.assertIn("{ campaign_bsp_placeholder_free(); return NULL; }", take)   # a hold smaller than the BSP is freed as the last step before that memalign

    def test_player_body_fits_probes_the_largest_free_block(self):
        """F: sys_free_ram() is mallinfo's total free bytes, not the biggest hole one malloc can take (the same fragmentation the BSP placeholder guards
        against); player_body_fits must be fed the real largest-hole probe (heap_probe_largest, already used for the HEAPFRAG diagnostic line), so a
        vehicle map does not believe the Chief fits and then fail the real allocation silently."""
        source = (ROOT / "src/level.c").read_text(encoding="utf-8")
        body = self._function(source, "static void player_body_load(FILE *pakf, const uint32_t *table, uint32_t mcount) {")
        self.assertIn("heap_probe_largest(4096, free_ram_total, heap_probe_fits, NULL)", body)
        self.assertLess(body.index("free_ram_largest = heap_probe_largest"), body.index("player_body_fits(vehicle_map, free_ram_largest"))
        self.assertNotIn("player_body_fits(vehicle_map, sys_free_ram()", source)   # the stale, fragmentation-blind call must be gone, not duplicated


if __name__ == "__main__":
    unittest.main()

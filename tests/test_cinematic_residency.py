"""Run actual level resource cleanup/cache functions with host allocation sentinels."""
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def extract_static(source, name):
    """The text of `static ... name(...) {...}` from level.c: a one-liner or up to the closing brace at column 0."""
    start = re.search(rf"^static [^\n]*\b{name}\([^\n]*\)\s*\{{", source, re.M)
    assert start, name
    line_end = source.index("\n", start.start())
    if source[start.start():line_end].rstrip().endswith("}"):
        return source[start.start():line_end]
    return source[start.start():re.compile(r"^\}", re.M).search(source, start.end()).end()]


def mixed_fixture_bin():
    if str(Path(__file__).resolve().parent) not in sys.path:
        sys.path.insert(0, str(Path(__file__).resolve().parent))
    from tests.support import mixed_fixture
    return mixed_fixture()


MIXED_HARNESS = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "impostor.h"
#include "cinematic.h"
#include "texcap.h"
typedef struct motion_card { struct motion_card *next; unsigned clip; void *mem; uint32_t bytes, metadata_bytes; void *data; uint8_t *tex_ram; uint8_t lazy; } motion_card_t;
typedef struct {
    uint32_t tag;
    uint8_t character, hero, distant, movie_star_model, scene_actor_model, card_tried, card_only,
            cinematic_card_requested, cinematic_mesh_requested, placement_card, placement_mesh, card_fail, card_degraded,
            motion_tried, held_card, held_mesh, machine, cinema_invisible, chief, cortana;   /* chief / cortana: the first tier of hero512_plan */
    void *xquad, *xfar;   /* level.c XFAR forms */
    void *card_mem; uint32_t card_bytes; impostor_t *card; motion_card_t *motion_cards;
    void *motion_slot; uint32_t motion_slot_bytes; struct motion_card *motion_slot_owner;
    uint8_t *cinema_blob; struct { unsigned anim_count; } cinema_set;
    unsigned shaders; int *tex;
    struct { int tex; } *detail;   /* level.c model_detail_t: DCMD v2 object detail layers, none here */
    struct { int tex; unsigned char min_level; } *env;   /* level.c model_env_t: the Chief's reflection sphere maps, none here */
} model_t;
static void motion_job_drop(const model_t *m) { (void)m; }   /* level.c: no clip card copy here */
static void hero512_plan(void) {}   /* level.c: the scene's characters' cutscene-only 512 px maps (priority order, each if the pool holds it), none here */
static void att_effect_prefetch(uint32_t tag) { (void)tag; }   /* level.c: sprite sheets of the scene's effects before the first particle; no effects here */
static int cine_held_card_test(uint32_t child, uint32_t parent) { (void)child; (void)parent; return 0; }   /* level.c: a weapon in a non-hero's hand is a card, no weapon here */
static inline int env_texture(const void *ev, unsigned level) { (void)ev; (void)level; return -1; }   /* level.c env_texture / env_resident_level (src/env_levels.h): no model here has a reflection */
static unsigned env_resident_level(void) { return 3; }
static int chief_mask_entry(const model_t *m, unsigned shader) { (void)m; (void)shader; return -1; }   /* level.c #372: the Chief's armour mask entry (the fourth preload slot kind); no Chief here */
typedef struct { uint16_t model; uint8_t representation, hidden, card_far; } placement_t;
typedef struct { uint32_t tag; } pak_texture;
typedef struct { void *mem; int tried; unsigned char shrink_ok, shrink_last; } gpu_texture;
static int vehicle_hull_map(uint32_t tag) { (void)tag; return 0; }   /* level.c (F-VEHICLE-HULL-FIT): no vehicle hull here */
/* level.c tex_async.h (the reader thread and the RAM copy) and #h2-arms: none in this harness */
#define HARNESS_UNUSED __attribute__((unused))
static HARNESS_UNUSED void tex_async_stop(void) {}
static HARNESS_UNUSED void tex_async_source(unsigned src, const char *path) {
    (void)src;
    (void)path;
}
static HARNESS_UNUSED void tex_ram_end(void) {}
static HARNESS_UNUSED void tex_ram_drop(void) {}
static HARNESS_UNUSED const pak_texture *alt_arms_owner;
static HARNESS_UNUSED uint32_t alt_arms_tag, alt_arms_off, alt_arms_size, alt_arms_tex;
static model_t *models; static uint32_t model_count;
static placement_t *placements; static uint32_t static_placement_count;
static pak_texture *entries; static gpu_texture *textures;
static int cinema_mode, loading_textures;
static int firefight_mode;   /* 2026-10-26 (e570570): preload_model_textures keeps held-weapon meshes in FIREFIGHT / OUTPOST; 0 here (campaign / cutscene) */
static uint32_t card_vram, motion_card_ram, max_part_vertices, max_chunk_vertices;
static void *xf, *xf_out, *xf_argb, *xf_scr;
static int tag_index_needs_open(void) { return 0; }   /* level.c: the tag names are whole here */
static __attribute__((unused)) void holo_flip_reset(void) {}   /* level.c: the holo flipbooks' per-load frame choice (HOLO FLIPBOOKS); this harness draws no holo, the load path only calls it */
static int campaign_gun_model(const model_t *m) { (void)m; (void)firefight_mode; return 0; }   /* level.c NO GUN CARDS: no gun here */
static int asset_tagindex_open(const char *path) { (void)path; return 0; }
static const char *map_file(const char *name) { return name; }
static int render_buffers_alloc(uint32_t v) { (void)v; (void)xf; (void)xf_out; (void)xf_argb; (void)xf_scr; return 1; }   /* level.c: grows the five render buffers */
#define memalign(a, n) malloc(n)
#define XF_STRIDE 8
static unsigned frees;
static void pvr_mem_free(void *p) { free(p); frees++; }
static int vram_free(void *p) { free(p); frees++; return 1; }
static uint32_t pvr_mem_available(void) { return 4096u * 1024u; }
static const char *asset_tag_name(uint32_t tag) { (void)tag; return "characters\\crewman\\crewman"; }
static void loading_show(const char *a, const char *b) { (void)a; (void)b; }
static void *texture_for_scope(int entry, int scope) { (void)scope; textures[entry].tried = 1; return NULL; }   /* level.c: texture_for is texture_for_scope(entry, TEXCAP_SCOPE_NONE) */
static int preload_scene_model_data(unsigned scene, unsigned bsp) { (void)scene; (void)bsp; return 0; }
static void load_cards(void);
'''

MIXED_CASES = r'''
/* What the baked data gives each model: atlas row/upload result and how many scripted clips make it into VRAM. */
typedef struct { uint32_t tag; int character, atlas, row, fail, clips_total, clips_loaded; } spec_t;
static spec_t spec[8]; static unsigned spec_count;
static uint8_t graph_blob[4];
/* A STAND-IN for level.c load_cards + load_motion_cards (they need KOS and pak I/O): it duplicates their contract, it does
 * not verify it. The real functions run in test_real_load_cards_and_load_motion_cards below. */
static void load_cards(void) {
    for (uint32_t i = 0; i < model_count; i++) {
        model_t *m = &models[i];
        const spec_t *s = NULL;
        for (unsigned j = 0; j < spec_count; j++) if (spec[j].tag == m->tag) s = &spec[j];
        if (!s || !model_card_requested(m) || m->card_tried) continue;
        m->card_tried = 1;
        if (s->row) m->card_only = 1;
        if (s->atlas) { m->card_mem = malloc(4); m->card_bytes = 32; card_vram += 32; }
        else m->card_fail = (uint8_t)s->fail;
        if (cinema_mode && m->cinema_blob && m->cinematic_card_requested && m->card_mem)   /* no static atlas: no VRAM for its clips */
            for (int clip = 0; clip < s->clips_loaded; clip++) {
                motion_card_t *card = calloc(1, sizeof(*card));
                card->clip = (unsigned)clip; card->mem = malloc(4); card->bytes = 32;
                card->next = m->motion_cards; m->motion_cards = card; card_vram += 32;
            }
    }
}
static void build(unsigned count) {
    spec_count = count; model_count = count;
    models = calloc(count, sizeof(model_t)); entries = calloc(count, sizeof(*entries)); textures = calloc(count, sizeof(*textures));
    for (unsigned i = 0; i < count; i++) {
        static int slot[8];
        slot[i] = (int)i;
        models[i].tag = spec[i].tag; models[i].character = (uint8_t)spec[i].character;
        models[i].shaders = 1; models[i].tex = &slot[i];
        if (spec[i].clips_total) { models[i].cinema_blob = graph_blob; models[i].cinema_set.anim_count = (unsigned)spec[i].clips_total; }
        entries[i].tag = spec[i].tag;
    }
    card_vram = 0; frees = 0;
}
static void teardown(void) {
    for (uint32_t i = 0; i < model_count; i++) {
        while (models[i].motion_cards) { motion_card_t *c = models[i].motion_cards; models[i].motion_cards = c->next; free(c->mem); free(c); }
        free(models[i].card_mem);
    }
    free(models); free(entries); free(textures); models = NULL; entries = NULL; textures = NULL; model_count = 0;
}
static model_t *model_of(uint32_t tag) {
    for (uint32_t i = 0; i < model_count; i++) if (models[i].tag == tag) return &models[i];
    assert(!"model");
    return NULL;
}
static int meshed(uint32_t tag) { return textures[model_of(tag) - models].tried; }
static unsigned actor_rep(uint32_t tag) {   /* what cinematic_models gives a card actor of this model */
    return impostor_card_representation(2, model_of(tag)->card_degraded ? IMPOSTOR_CARD_DEGRADE : IMPOSTOR_CARD_OK);
}

int main(int argc, char **argv) {
    assert(argc == 2 && cinematic_load(argv[1]) == 0);
    cinema_mode = 1;

    /* x10 a10b: crewman card AND mesh actors, atlas and all 9 clips resident, a bomber the user set to Card, one plain mesh. */
    spec[0] = (spec_t){ 208, 1, 1, 1, 0, 9, 9 }; spec[1] = (spec_t){ 169, 0, 1, 1, 0, 0, 0 }; spec[2] = (spec_t){ 77, 0, 0, 0, 0, 0, 0 };
    build(3);
    assert(preload_scene_models(0, 1) == 0);   /* used to return -1: "Requested cinematic card unavailable" */
    assert(model_of(208)->cinematic_card_requested && model_of(208)->cinematic_mesh_requested);
    assert(!model_of(208)->card_degraded && model_of(208)->card_mem && actor_rep(208) == 2);
    assert(model_of(169)->cinematic_card_requested && !model_of(169)->cinematic_mesh_requested);   /* REPRESENTATION 2 on the vehicle */
    assert(meshed(208) && meshed(77) && !meshed(169));   /* mixed: mesh textures stay; the card-only vehicle skips them */
    assert(!model_of(169)->card_degraded && model_of(169)->card_mem && !model_of(77)->card_mem);
    teardown();

    /* One clip short: the whole model degrades to its mesh, per model, scene continues, VRAM goes back. */
    spec[0].clips_loaded = 8;
    build(3);
    assert(preload_scene_models(0, 1) == 0);
    assert(model_of(208)->card_degraded && !model_of(208)->card_mem && !model_of(208)->motion_cards && !model_of(208)->card_only);
    assert(actor_rep(208) == 0 && meshed(208) && card_vram == 32 && frees >= 9);   /* only 169's atlas is left */
    assert(!model_of(169)->card_degraded && model_of(169)->card_mem);
    teardown();

    /* A hero or excluded model: no clips, no atlas row, upload failed (VRAM): never an abort. */
    spec[0] = (spec_t){ 208, 1, 0, 0, IMPOSTOR_ATLAS_NO_ROW, 9, 9 };
    build(3);
    assert(preload_scene_models(0, 1) == 0);
    assert(model_of(208)->card_degraded && meshed(208) && model_of(208)->motion_cards == NULL);   /* clips not loaded without an atlas */
    teardown();
    spec[0] = (spec_t){ 208, 1, 0, 1, IMPOSTOR_ATLAS_VRAM, 9, 9 };   /* the row exists: card_only used to skip its textures */
    build(3);
    assert(preload_scene_models(0, 1) == 0);
    assert(model_of(208)->card_degraded && meshed(208) && !model_of(208)->card_only);
    teardown();

    /* A vehicle set to Card without an atlas degrades to its mesh like any other model (no hide), scene continues. */
    spec[0] = (spec_t){ 208, 1, 1, 1, 0, 9, 9 }; spec[1] = (spec_t){ 169, 0, 0, 1, IMPOSTOR_ATLAS_VRAM, 0, 0 };
    build(3);
    assert(preload_scene_models(0, 1) == 0);
    {
        impostor_card_state_t s = model_card_state(model_of(169));
        assert(impostor_card_verdict(&s) == IMPOSTOR_CARD_DEGRADE && model_of(169)->card_degraded && !model_of(169)->card_mem);
        assert(meshed(169) && actor_rep(169) == 0 && !model_of(169)->card_only);
    }
    teardown();

    /* BSP 2: a model that is only a card keeps its textures unloaded (the VRAM saving), unless it degrades. */
    spec[0] = (spec_t){ 208, 1, 1, 1, 0, 9, 9 }; spec[1] = (spec_t){ 169, 0, 1, 1, 0, 0, 0 };
    spec[2] = (spec_t){ 77, 0, 0, 0, 0, 0, 0 };
    spec[3] = (spec_t){ 99, 1, 1, 1, 0, 0, 0 }; spec[4] = (spec_t){ 55, 1, 1, 1, 0, 0, 0 };
    build(5);
    assert(preload_scene_models(0, 2) == 0);
    assert(model_of(99)->cinematic_card_requested && !model_of(99)->cinematic_mesh_requested);
    assert(!meshed(99) && model_of(99)->card_mem);                       /* fully carded: skipped */
    assert(model_of(55)->cinematic_card_requested && model_of(55)->cinematic_mesh_requested && meshed(55));
    teardown();
    spec[3] = (spec_t){ 99, 1, 0, 1, IMPOSTOR_ATLAS_VRAM, 0, 0 };
    build(5);
    assert(preload_scene_models(0, 2) == 0);
    assert(model_of(99)->card_degraded && meshed(99) && !model_of(55)->card_degraded);
    teardown();

    /* Gameplay: .pl byte 29 requests. A met request keeps its card, an unmet one is a mesh; mesh requests stay.
     * 1003 and 1004 stand for vehicles: Default is the mesh (no request, nothing tried), Card without an atlas degrades. */
    cinema_mode = 0;
    spec[0] = (spec_t){ 1001, 0, 1, 1, 0, 0, 0 }; spec[1] = (spec_t){ 1002, 0, 0, 1, IMPOSTOR_ATLAS_VRAM, 0, 0 };
    spec[2] = (spec_t){ 1003, 0, 1, 1, 0, 0, 0 }; spec[3] = (spec_t){ 1004, 0, 0, 0, IMPOSTOR_ATLAS_NO_ROW, 0, 0 };
    build(4);
    models[0].placement_card = models[0].placement_mesh = 1;
    models[1].placement_card = 1;
    models[3].placement_card = 1;
    models[0].cinematic_card_requested = models[1].cinematic_card_requested = models[3].cinematic_card_requested = 1;   /* a gameplay placement_card alone requests nothing now (her ruling 2026-10-29); these stand for editor card overrides */
    placement_t pl[] = { {0, 2, 0, 0}, {0, 0, 0, 0}, {0, 1, 0, 0}, {1, 2, 0, 0}, {1, 2, 0, 0}, {2, 0, 0, 0}, {3, 2, 0, 0} };
    placements = pl; static_placement_count = 7;
    load_cards(); resolve_card_requests();
    assert(!models[0].card_degraded && models[1].card_degraded && !models[2].card_degraded && models[3].card_degraded);
    assert(pl[0].representation == 2 && pl[1].representation == 0 && pl[2].representation == 1);   /* atlas fits */
    assert(pl[3].representation == 0 && pl[4].representation == 0 && models[1].card_mem == NULL);   /* atlas does not */
    assert(pl[5].representation == 0 && !models[2].card_tried && !models[2].card_mem);             /* vehicle default: mesh */
    assert(pl[6].representation == 0 && !models[3].card_mem && models[3].card_fail == IMPOSTOR_ATLAS_NO_ROW);   /* degraded */
    teardown();

    /* .pl byte 29: 0 default, 1 mesh, 2 card; other values are ignored. Vehicles read the byte like every other kind. */
    assert(placement_representation(0) == 0 && placement_representation(1) == 1 && placement_representation(2) == 2);
    assert(placement_representation(3) == 0 && placement_representation(255) == 0);
    assert(placement_representation(2 | 1 << 2) == 2 && placement_representation(1 | 2 << 2) == 1);   /* bits 2-3 are the LOD */
    cinematic_unload();
    puts("ok");
    return 0;
}
'''


class CinematicResidencyTests(unittest.TestCase):
    def test_shared_textures_survive_bsp_cleanup_and_final_exit_frees_them(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        source = (ROOT / "src/level.c").read_text()
        functions = "\n".join(re.search(
            rf"^static void {name}\(void\) \{{.*?^\}}", source, re.M | re.S
        ).group() for name in ("trim_scene_textures", "unload_bsp", "unload_assets"))
        fixture = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dce_mem.h"
typedef struct { uint32_t tag; } pak_texture;
typedef struct { void *mem; int tried; uint16_t hslot; } gpu_texture;
static void texhdr_clear(gpu_texture *t) { (void)t; }   /* level.c F-BITMAP-HDR-LAZY: the header slab (no slots here) */
static void texhdr_reset(void) {}
typedef struct { unsigned shaders; int *tex; uint8_t *num_limit; uint32_t *num_base; struct { int tex; } *detail; struct { int tex; unsigned char min_level; } *env; } model_t;
static inline int env_texture(const void *ev, unsigned level) { (void)ev; (void)level; return -1; }   /* level.c env_texture / env_resident_level (src/env_levels.h): no reflection here */
static unsigned env_resident_level(void) { return 3; }
static int chief_mask_entry(const model_t *m, unsigned shader) { (void)m; (void)shader; return -1; }   /* level.c #372: the Chief's armour mask entry (the fourth preload slot kind); no Chief here */
/* level.c tex_async.h (the reader thread and the RAM copy) and #h2-arms: none in this harness */
#define HARNESS_UNUSED __attribute__((unused))
static HARNESS_UNUSED void tex_async_stop(void) {}
static HARNESS_UNUSED void tex_async_source(unsigned src, const char *path) {
    (void)src;
    (void)path;
}
static HARNESS_UNUSED void tex_ram_end(void) {}
static HARNESS_UNUSED void tex_ram_drop(void) {}
static HARNESS_UNUSED const pak_texture *alt_arms_owner;
static HARNESS_UNUSED uint32_t alt_arms_tag, alt_arms_off, alt_arms_size, alt_arms_tex;
#define MAP_A10 0
static unsigned map_current(void) { return MAP_A10; }   /* map.h: the a10 space backdrop textures are kept */
static unsigned sun_flare_tag(unsigned map) { (void)map; return 0; }   /* sun_glow.h: no flare bitmap in these paks */
static int gsky_uses(int entry) { (void)entry; return 0; }   /* no other map's sky model resident here */
static void gsky_free(void) {}
static unsigned sky_dcmd_refused;   /* level.c: the sky DCMD blobs refused this load (unload_assets zeroes it), none here */
static void hero512_forget(void) {}   /* level.c: unload_assets clears the cutscene 512 px list, none here */
static void env_probes_forget(void) {}   /* level.c F-RAM-PROBES-HEAP: unload_assets releases the env probe blocks, none loaded here */
static void holo_flip_reset(void) {}   /* level.c: unload_assets clears the holo flipbooks' frame choice (HOLO FLIPBOOKS), none here */
static void subtitles_close(void) {}   /* subtitles.c F-SUBTITLES: unload_assets frees the level's lines, none open here */
static void lang_level_close(void) {}   /* lang.c D2: the level's text tables, none open here */
static void ja_glyphs_close(void) {}   /* level.c F-LANG-JA: unload_assets closes the ja glyph pool, none open here */
static void lang_mission(int on) { (void)on; }   /* lang.c: the mission's language lock (unload_assets releases it), none here */
static unsigned char subs_state;
static int16_t *leaf_clusters;
static uint32_t leaf_cluster_count;
static int cinema_mode,loading_bsp;
static model_t models[1];
static uint32_t model_count=1,counts[7],entry_count=7;
static pak_texture *entries;
static const pak_texture *ff_bodies_owner;   /* level.c FIREFIGHT bot bodies: unload_assets clears the owner (nothing prepared here) */
static gpu_texture *textures;
static FILE *pak;
typedef struct { void *bits; } chunkvis_t;   /* level.c chunk visibility sidecar: the harness holds none */
static chunkvis_t chunk_vis; static const uint32_t *chunk_vis_cell;
static void chunkvis_free(chunkvis_t *v) { v->bits = 0; }
static FILE *h2_pak_file;   /* level.c H2b: a FIREFIGHT Halo 2 arena's texture pak, never open here (unload_assets closes it) */
static int bsp_in_arena;   /* the BSP arena's flag (level.c unload_bsp): never set in this harness */
static void *vunpack; static const void *vpack, *cpack, *vunpack_chunk;   /* F-BSP-VPACK (#138): unload_bsp frees the unpack buffer and drops the packed views; none loaded here */
static void *bsp,*xf,*xf_out,*xf_argb,*xf_scr,*chunk_order,*pvs,*chunk_owner,*portal_adj_items,*chunk_cone,*chunk_group_first,*group_box;
static void *portal_door; static uint32_t portal_door_count, portal_door_covered, portal_door_skips;   /* the closed-door gate (portal_door.h), freed with the BSP */
static void *chunk_gate, *group_gate, *placement_gate, *door_drawn; static uint32_t placement_gate_count; static uint64_t door_gate_seen;   /* the leak rule tables (portal_door.h), freed with the BSP */
static uint32_t portal_adj_start[257], entry_epoch;   /* find_entry's cache stamp */
static int *material_texture, *material_env_texture;
static unsigned char *hud_keep;   /* level.c HUD VRAM reserve: NULL = no HUD entries kept */
static void *world_env;
static struct { int unused; } water_set; static uint32_t *water_data;   /* level.c flowing water (.dcw): none in this fixture */
static void coll_set_analytic(int on) { (void)on; }   /* level.c: FIREFIGHT's arena (firefight.h) is not under test */
static const pak_texture *alt_chief_owner; static uint32_t alt_chief_size;   /* level.c: the alternate Chief blob from gallery.pak */
static const void *flow_row(uint32_t material) { (void)material; return NULL; }   /* level.c flowing water (FLOW_ROW): no world_env rows in this fixture */
static int menu_debug_clusters, menu_debug_teleport;   /* menu.h DEBUG TELEPORT: unload_bsp clears them */
static float matcap_cap;   /* the wall matcap budget reach (level.c unload_bsp resets it) */
static float *mat_zs;   /* per BSP material depth rung (level.c unload_bsp frees it); none in this fixture */
static int cam_home_last;   /* F3: the camera's last valid home cluster (level.c unload_bsp resets it); not under test here */
#define CHEST_RESET() ((void)0)   /* level.c F-CORTANA-CHEST-LIGHT: unload_bsp zeroes Cortana's chest light state; none in this fixture */
static int (*material_detail_texture)[2];   /* DCBS v5 detail layers: none in this fixture */
#define DETAIL_LAYER_BUMP 0x80000000u
static float bump_far, detail_far;
static int bump_screens;
static struct { uint32_t func; } *detail_layers;
static void *bump_basis;
static void *detail_pool; static int32_t *detail_pool_slot; static uint32_t *detail_pool_stamp, detail_pool_used;
static unsigned chunk_order_count,pvs_count,pvs_words,max_chunk_vertices,max_part_vertices,render_buffer_verts,render_buffer_chunks;
static int sky_available,sky_index,space_stars,space_galaxy,space_nebula;
static int sky_mesh_ready[2];
static int space_threshold,space_basis,space_engine_ready;
static uint32_t space_engine_shader;
static unsigned gpu_frees,model_unloads;
static void reset_fx_headers(void) {}
static void lm_layer_free(void) {}   /* level.c per-pixel lightmap layer (src/lmlayer.h): freed with the BSP, nothing loaded here */
static void bsp_texanim_free(void) {}   /* level.c DCBS v7 texture animation table (src/texanim.h): freed with the BSP, nothing loaded here */
typedef struct { int unused; } objlight_grid_t;
static objlight_grid_t light_grid;   /* level.c: the object light grid (objlight.h); not under test */
static void objlight_free(objlight_grid_t *grid) { (void)grid; }
typedef struct { int unused; } dynlight_set_t;   /* level.c: the dynamic lights (dynlight.h); not under test */
static dynlight_set_t dyn_set;
static struct { int count; } dyn_frame, dyn_obj;
static int16_t *material_si; static int *material_si_tex;
static void dynlight_free(dynlight_set_t *s) { (void)s; }
static void lamp_bake_drop(void) {}   /* level.c lamp glow bake: freed with the BSP, nothing baked here */
static struct { int fog_count; } pfog_set;   /* level.c planar fog (planarfog.h): freed with the BSP, nothing loaded here */
static unsigned *pfog_data;
static int pfog_on;
static void att_free(void) {}   /* level.c attachment emitters (CE fidelity B1, fx.h): freed with the BSP, nothing loaded here */
#define vram_check_forget() ((void)0)   /* level.c #263 VRAM CHECK: unload_assets forgets the watched spheres (a verbose image only); none here */
typedef struct { size_t request, free_at_fail; unsigned failures; } alloc_guard_t;   /* src/alloc_guard.h (RAM ladder F1-F4, a008d35): unload_bsp resets the detail pool's guard */
static void alloc_guard_reset(alloc_guard_t *g) { g->request = 0; g->free_at_fail = 0; g->failures = 0; }
static alloc_guard_t detail_guard;
static void coll_free(void) {}
static void amove_unload(void) {}
static int extra_set=1,objcoll_clears;
static void coll_set_extra(void *fn) { extra_set=fn!=NULL; }   /* collision.h hook; the objcoll trace in the game */
static void objcoll_clear(void) { objcoll_clears++; }
static void unload_models(void) { model_unloads++; }
static void pvr_mem_free(void *p) { assert(p);gpu_frees++;free(p); }
#define tex_vram_free(t) pvr_mem_free((t)->mem)   /* level.c upload once (5db13719): no row borrows here, so the row's VRAM is freed */
'''
        cases = r'''
int main(void) {
    int shader=2; uint8_t limit=0; uint32_t base=0; models[0].shaders=1; models[0].tex=&shader; models[0].num_limit=&limit; models[0].num_base=&base;
    struct { int tex; } detail = { 3 }; models[0].detail=(void *)&detail;   /* DCMD v2 object detail layer in slot 3 */
    entries=calloc(entry_count,sizeof(*entries));
    textures=calloc(entry_count,sizeof(*textures));
    for(unsigned i=0;i<entry_count;i++) {
        entries[i].tag=100+i;textures[i].mem=malloc(4);textures[i].tried=1;
    }
    entries[0].tag=5; /* shared sky, even across a windowless shot */
    free(textures[4].mem); textures[4].mem=NULL; /* failed upload */
    material_texture=malloc(2*sizeof(int));
    material_texture[0]=1; material_texture[1]=4; counts[0]=2;
    void *sky=textures[0].mem,*shared=textures[1].mem,*actor=textures[2].mem,*detail_map=textures[3].mem;
    pak=tmpfile(); assert(pak); FILE *archive=pak;
    trim_scene_textures();
    assert(gpu_frees==2); /* outgoing BSP-only slots 5,6; slot 3 is a model's detail layer */
    assert(textures[0].mem==sky && textures[1].mem==shared && textures[2].mem==actor && textures[3].mem==detail_map);
    assert(!textures[4].tried); /* retry failure, don't poison next shot */
    cinema_mode=1; loading_bsp=8;
    trim_scene_textures();
    assert(gpu_frees==4 && !textures[2].mem && !textures[2].tried && !textures[3].mem); /* model textures, detail layers too */
    assert(textures[0].mem==sky && textures[1].mem==shared);
    textures[2].mem=actor=malloc(4); /* mesh fallback reload */
    bsp=malloc(4);xf=malloc(4);xf_out=malloc(4);xf_argb=malloc(4);xf_scr=malloc(4);chunk_order=malloc(4);
    pvs=malloc(4);chunk_owner=malloc(4);portal_adj_items=malloc(4);max_part_vertices=99;
    unload_bsp();
    assert(!bsp && !xf && !xf_out && !xf_argb && !xf_scr && !chunk_order && !pvs && !chunk_owner && !portal_adj_items);
    assert(!extra_set && objcoll_clears==1);   /* scenery collision goes with the BSP */
    assert(!material_texture && !model_unloads && pak==archive);
    assert(textures[0].mem==sky && textures[1].mem==shared && textures[2].mem==actor);
    assert(max_part_vertices==99 && sky_index==-1);
    /* Partial next-BSP failure must still clean retained resources exactly once. */
    bsp=malloc(4);
    unload_assets();
    assert(gpu_frees==7 && model_unloads==1);
    assert(!pak && !entries && !textures && !bsp && !entry_count);
    unload_assets();
    assert(gpu_frees==7);
    return 0;
}
'''
        (ROOT / "build").mkdir(exist_ok=True)   # a fresh clone has no build/ (gitignored); the scratch stays off C:
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
            folder = Path(folder)
            c = folder / "residency.c"
            exe = folder / "residency.exe"
            c.write_text(fixture + functions + cases)
            subprocess.run([cc, "-std=c99", "-fasm", "-Wall", "-Wextra", "-I", str(ROOT / "src"), str(c), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_real_load_cards_and_load_motion_cards(self):
        """The real level.c load_cards and load_motion_cards over synthetic impostors.pak / scripted_impostors.pak files
        (fopen, VRAM and the loading reader stubbed): failure reasons, the NO_PAK sweep, most-used-first ordering
        under VRAM pressure, no atlas for an unrequested model (vehicles included) and no scripted-clip VRAM for a model whose static atlas is missing."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        source = (ROOT / "src/level.c").read_text()
        macros = "\n".join(re.search(rf"^#define {name} .*$", source, re.M).group()
                           for name in ("CARD_VRAM_RESERVE", "CARD_VRAM_RESERVE_HELD", "CARD_VRAM_MAX", "MOTION_CARD_RAM_MAX"))
        motion_type = re.search(r"^typedef struct motion_card \{.*?^\} motion_card_t;", source, re.M | re.S).group()
        functions = "\n".join(extract_static(source, name) for name in
                              ("read_at", "model_card_requested", "load_cards", "load_motion_cards"))

        def blob(tex_size):   # DCIM: one cel, 64 px, 1x1 grid, texture at 96
            head = struct.pack("<4sHHHHBBBBfff3fII", b"DCIM", 1, 1, 64, 1, 0, 0, 0, 0, 1.0, 1.0, 0.0, 0, 0, 0, 96, tex_size)
            return (head + bytes(36)).ljust(96, b"\0") + bytes(tex_size)
        rows = {2: blob(64), 1: blob(64), 6: bytes(16), 8: blob(64)}   # tag 5: no row at all
        table, data, offset = b"", b"", 8 + 12 * len(rows)
        for tag, body in rows.items():
            table += struct.pack("<III", tag, offset + len(data), len(body))
            data += body
        static_pak = b"DCIP" + struct.pack("<I", len(rows)) + table + data
        scripted_pak = b"DCSP" + struct.pack("<I", 0)
        harness = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dce_mem.h"
#include "impostor.h"
#include "ram32.h"   /* MOTION_CARD_RAM_MAX: 256 KB on a stock console (KOS HW_MEMSIZE below) */
#define HW_MEMSIZE (16u << 20)
typedef void *pvr_ptr_t;
typedef struct { int tag; } pvr_poly_hdr_t;
typedef struct { unsigned anim_count; } anim_set_t;
''' + motion_type + r'''
typedef struct {
    uint32_t tag;
    uint8_t hero, distant, card_tried, card_only, cinematic_card_requested, cinematic_mesh_requested,
            placement_card, placement_mesh, card_fail, scene_actor_model, motion_tried, held_card, held_mesh, machine, far_card, cortana, enemy_ship;
    void *xquad, *xfar;   /* level.c XFAR forms (OUTPOST / FIREFIGHT models are never drawn as their mesh) */
    uint8_t *cinema_blob; uint32_t cinema_crc, model_crc; anim_set_t cinema_set;
    impostor_t *card; pvr_ptr_t card_mem; uint32_t card_bytes; pvr_poly_hdr_t card_hdr; motion_card_t *motion_cards;
    pvr_ptr_t motion_slot; uint32_t motion_slot_bytes; struct motion_card *motion_slot_owner;
} model_t;
typedef struct { uint16_t model; } placement_t;
static int far_scenery(const placement_t *pl) { (void)pl; return 0; }   /* level.c: gameplay far scenery; none in these cutscene fixtures */
typedef struct { uint8_t side, fmt, flags, mips; } pak_texture;
typedef struct { pvr_ptr_t mem; pvr_poly_hdr_t tr, add_full; } gpu_texture;
static model_t *models; static uint32_t model_count, placement_count, card_vram, motion_card_ram;
static placement_t *placements;
static uint8_t motion_copy_fails __attribute__((unused));   /* level.c: clip card copy stops */
static uint16_t motion_waits;   /* level.c: frames a clip card waited for its copy */
static int cinema_mode; static unsigned stats_scene;
static int firefight_mode;   /* FIREFIGHT: its held weapons are sprites (level.c ff_held_weapon_model); the campaign cards here are not */
static int ff_held_weapon_model(uint32_t i) { (void)i; return 0; }
static int campaign_gun_model(const model_t *m) { (void)m; return 0; }   /* level.c NO GUN CARDS: no gun here */
static int dbg_all_cards, dbg_ship_cards;   /* level.c DEBUG (dev images): off here */
#define IMPOSTORS_DEPRECATED 0   /* this harness runs the legacy loader over synthetic paks; level.c sets 1 (tests/test_no_auto_cards.py pins it) */
static void upfail_note(const char *what, const char *why, uint32_t tag, int entry, uint32_t asked) { (void)what; (void)why; (void)tag; (void)entry; (void)asked; }
static const char *path_static, *path_scripted;
static FILE *fake_fopen(const char *path, const char *mode) {
    const char *real = strstr(path, "scripted_impostors") ? path_scripted : path_static;
    return real ? fopen(real, mode) : NULL;
}
#define fopen(p, m) fake_fopen(p, m)
static const char *map_file(const char *rel) { return rel; }   /* level.c: <map>/rel; fake_fopen keys on the name */
#define memalign(a, n) malloc(n)
static uint32_t vram_left; static unsigned grants;
static int vram_free(void *p) { free(p); return 1; }
static uint32_t pvr_mem_available(void) { return vram_left; }
static pvr_ptr_t pvr_mem_malloc(uint32_t n) {
    if (n > vram_left) return NULL;
    vram_left -= n;
    grants++;
    return malloc(n);
}
static void pvr_txr_load(const void *s, pvr_ptr_t d, uint32_t n) { memcpy(d, s, n); }
static pvr_ptr_t vram_copy_load(pvr_ptr_t d, const void *s, uint32_t n, const char *what,
                                uint32_t tag) {   /* level.c: the PVR DMA copy; it always lands here */
    (void)what;
    (void)tag;
    memcpy(d, s, n);
    return d;
}
static void pvr_mem_free(pvr_ptr_t p) { free(p); }
static void load_motion_cards(void);
static int loading_read(FILE *f, uint32_t off, void *dst, size_t n);
static void loading_show(const char *a, const char *b) { (void)a; (void)b; }
static const char *asset_tag_name(uint32_t t) { (void)t; return "x"; }
static int anim_frame_count(const anim_set_t *s, int a) { (void)s; (void)a; return 0; }
static void make_headers(gpu_texture *t, const pak_texture *e) { t->tr.tag = e->side; }
typedef struct { pvr_ptr_t mem; pvr_poly_hdr_t tr, add_full; } texhdr_work_t;   /* level.c F-BITMAP-HDR-LAZY: the cards build their headers on the stack */
static void make_headers_work(texhdr_work_t *t, const pak_texture *e) { t->tr.tag = e->side; }
''' + macros + "\n#define LAZY_EXTRA 0u\n" + functions + r'''
static int loading_read(FILE *f, uint32_t off, void *dst, size_t n) { return read_at(f, off, dst, n); }
static uint8_t cin_graph[4];
static void build(const uint32_t *tags, const int *flag, unsigned count) {   /* flag: card-requested */
    model_count = count; placement_count = count;
    models = calloc(count, sizeof(*models)); placements = calloc(count, sizeof(*placements));
    for (unsigned i = 0; i < count; i++) {
        models[i].tag = tags[i];
        if (cinema_mode) { models[i].cinematic_card_requested = (uint8_t)flag[i]; models[i].cinema_blob = cin_graph; models[i].cinema_set.anim_count = 3; }
        else { models[i].placement_card = (uint8_t)flag[i]; models[i].cinematic_card_requested = (uint8_t)flag[i]; }   /* the flag stands for an editor card override (her ruling 2026-10-29: gameplay placement_card alone requests nothing, see tests/test_no_auto_cards.py) */
        placements[i].model = (uint16_t)i;
    }
    card_vram = 0; motion_card_ram = 0; grants = 0;
}
static void teardown(void) {
    for (uint32_t i = 0; i < model_count; i++) { free(models[i].card); free(models[i].card_mem); }
    free(models); free(placements); models = NULL; placements = NULL; model_count = placement_count = 0;
}
int main(int argc, char **argv) {
    assert(argc == 3);
    /* No impostors.pak: every requested model gets NO_PAK; unrequested (a vehicle on Default too) and distant models are
     * left alone. */
    path_static = NULL; path_scripted = NULL; vram_left = 8u << 20;
    { uint32_t tags[] = {1, 2, 3, 4}; int req[] = {1, 1, 0, 1};
      build(tags, req, 4); models[3].distant = 1;
      load_cards();
      assert(models[0].card_fail == IMPOSTOR_ATLAS_NO_PAK && models[1].card_fail == IMPOSTOR_ATLAS_NO_PAK);
      assert(models[0].card_tried && models[1].card_tried && !models[0].card_mem && !models[1].card_mem);
      assert(models[2].card_fail == 0 && !models[2].card_tried && models[3].card_fail == 0);
      teardown(); }
    /* Gameplay with a pak: the most used request takes the VRAM first (one pass, no vehicle priority); each failure has its
     * reason. Model 1 has two placements, model 0 none. */
    path_static = argv[1]; path_scripted = argv[2]; vram_left = 768u * 1024u + 64 + 32;
    { uint32_t tags[] = {1, 2, 5, 6}; int req[] = {1, 1, 1, 1};
      build(tags, req, 4); placements[0].model = 1;
      load_cards();
      assert(models[1].card_mem && models[1].card && models[1].card_bytes == 64 && card_vram == 64 && grants == 1);
      assert(models[0].card_fail == IMPOSTOR_ATLAS_VRAM && !models[0].card_mem && models[0].card_only);   /* less used: after it */
      assert(models[2].card_fail == IMPOSTOR_ATLAS_NO_ROW && !models[2].card_only);
      assert(models[3].card_fail == IMPOSTOR_ATLAS_BAD && !models[3].card_mem);
      assert(models[1].card_fail == 0 && !models[0].motion_cards && !models[1].motion_cards);   /* gameplay: no scripted clips */
      assert(!models[0].motion_tried && !models[1].motion_tried);
      teardown(); }
    /* Gameplay: a weapon an armed actor holds (held_card, M2) gets NO atlas any more (her ruling 2026-10-29: cards only where she placed one for a cutscene): its mesh. */
    vram_left = 8u << 20;
    { uint32_t tags[] = {1, 2}; int req[] = {0, 0};
      build(tags, req, 2); models[1].held_card = 1;
      load_cards();
      assert(!models[1].card_mem && !models[1].card && !models[1].card_tried && !models[0].card_tried && grants == 0);
      teardown(); }
    /* ... but not in a cutscene, where actors do not hold cards */
    cinema_mode = 1; stats_scene = 0;
    { uint32_t tags[] = {1, 2}; int req[] = {0, 0};
      build(tags, req, 2); models[1].held_card = 1;
      load_cards();
      assert(!models[1].card_mem && grants == 0);
      teardown(); }
    cinema_mode = 0;
    /* Cutscene: the scripted pass runs after the static one and spends nothing on a model without its static atlas. */
    cinema_mode = 1; stats_scene = 0; vram_left = 8u << 20;
    { uint32_t tags[] = {1, 2, 5, 6, 8}; int req[] = {1, 1, 1, 1, 0};
      build(tags, req, 5);
      load_cards();
      assert(models[0].card_mem && models[1].card_mem && !models[2].card_mem && !models[3].card_mem);
      assert(models[0].motion_tried && models[1].motion_tried);         /* requested models with an atlas */
      assert(!models[4].card_tried && !models[4].card_mem && !models[4].motion_tried);   /* a row but no request: a mesh */
      assert(!models[2].motion_tried && !models[3].motion_tried);       /* requested, atlas NO_ROW / BAD: no clips attempted */
      assert(models[2].card_fail == IMPOSTOR_ATLAS_NO_ROW && models[3].card_fail == IMPOSTOR_ATLAS_BAD);
      teardown(); }
    /* Cutscene without any pak: the sweep marks them, load_motion_cards finds no scripted pak and returns. */
    path_static = NULL; path_scripted = NULL;
    { uint32_t tags[] = {1, 2}; int req[] = {1, 1};
      build(tags, req, 2);
      load_cards();
      assert(models[0].card_fail == IMPOSTOR_ATLAS_NO_PAK && models[1].card_fail == IMPOSTOR_ATLAS_NO_PAK);
      assert(!models[0].motion_tried && !models[1].motion_tried);
      teardown(); }
    puts("ok");
    return 0;
}
'''
        (ROOT / "build").mkdir(exist_ok=True)   # a fresh clone has no build/ (gitignored); the scratch stays off C:
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
            folder = Path(folder)
            (folder / "impostors.pak").write_bytes(static_pak)
            (folder / "scripted.pak").write_bytes(scripted_pak)
            c, exe = folder / "real_cards.c", folder / "real_cards.exe"
            c.write_text(harness)
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-I", str(ROOT / "src"), str(c),
                            str(ROOT / "src/impostor.c"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "third_party/SH4DER-PVR/include"),
                            "-lm", "-o", str(exe)], check=True)
            result = subprocess.run([str(exe), str(folder / "impostors.pak"), str(folder / "scripted.pak")],
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("ok", result.stdout)

    def test_mixed_card_and_mesh_model_never_aborts_scene_load(self):
        """level.c preload_scene_models over a synthetic cinematics.bin where a crewman-like model is both a card and a mesh
        in one BSP (the x10-alt a10b abort): every card request that cannot be met degrades, nothing returns -1.
        load_cards is a stand-in here (see MIXED_CASES); the real one is covered by the test above."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        source = (ROOT / "src/level.c").read_text()
        self.assertIn("placement_representation(r[29]", source)   # the DCPL byte the profile writes
        names = ("placement_representation", "free_cards", "model_card_requested", "model_mesh_requested",
                 "model_card_state", "resolve_card_requests", "cinematic_card_complete", "preload_model_textures",
                 "preload_scene_models")
        functions = "\n".join(extract_static(source, name) for name in names)
        (ROOT / "build").mkdir(exist_ok=True)   # a fresh clone has no build/ (gitignored); the scratch stays off C:
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
            folder = Path(folder)
            bin_path, c, exe = folder / "cinematics.bin", folder / "mixed.c", folder / "mixed.exe"
            bin_path.write_bytes(mixed_fixture_bin())
            c.write_text(MIXED_HARNESS + functions + MIXED_CASES)
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(c),
                            str(ROOT / "src/cinematic.c"), str(ROOT / "src/impostor.c"), str(ROOT / "src/map.c"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-lm", "-o", str(exe)], check=True)
            result = subprocess.run([str(exe), str(bin_path)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("ok", result.stdout)
            self.assertIn("Card request degraded to mesh", result.stdout)   # the log names what degraded and why


if __name__ == "__main__":
    unittest.main()

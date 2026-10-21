/* a10 BSP viewer: CPU transform, PVR rasteriser. Formats are documented in tools/assets/convert_bsp.py and convert_bitmaps.py. */
#include <kos.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>
#include <kos/mm.h>
#include <arch/stack.h>
#include <string.h>
#include "level.h"
#include "hud_game.h"
#include "texcap.h"
#include "aim_tags.h"
#include "ai.h"
#include "autosave.h"
#include "savegame.h"
#include "save_world.h"
#include "controls_dc.h"
#include "frame_profile.h"
#include "audio.h"
#include "collision.h"
#include "actor_mover.h"
#include "sfx.h"
#include "footstep.h"
#include "matfx.h"
#include "ambient.h"
#include "vehsound.h"
#include "aivox.h"
#include "assets.h"
#include "map.h"
#include "sun_glow.h"
#include "weapon.h"
#include "fx.h"
#include "anim.h"
#include "corpse.h"
#include "deadcam.h"
#include "death_timer.h"
#include "fp_weapon.h"
#include "campaign.h"
#include "gameplay.h"
#include "devices.h"
#include "objcoll.h"
#include "dialogue.h"
#include "hud.h"
#include "settings.h"
#include "cinematic.h"
#include "loading.h"
#include "impostor.h"
#include "placement_lod.h"
#include "model_tier.h"
#include "flashlight.h"
#include "detail_fade.h"
#include "env_reflect.h"
#include "objlight.h"
#include "dynlight.h"
#include "atmofog.h"
#include "shadow.h"
#include "shadow_volume.h"
#include "env_probe.h"
#include "matcap.h"
#include "lmlayer.h"
#include "texanim.h"
#include <sh4zam/shz_sh4zam.h>
#include "vmu.h"
#include "rumble.h"
#include "perf_counters.h"
#include "portal_adj.h"
#include "portal_door.h"
#include "model_bounds.h"
#include "asset_stats.h"
#include "vehicle.h"
#include "vehweapon.h"

#define NEAR_Z_WORLD 0.0625f   /* rasterizer_global_defaults.near_clip_distance */
static float near_z = NEAR_Z_WORLD;   /* the first-person rig lowers it: it is built around the eye, parts are within 0.1 wu */
/* The world's near plane of this frame: NEAR_Z_WORLD, or a cutscene's cinematic_set_near_clip_distance (OpenCE rasterizer_cinematics.c:485
 * rasterizer_get_near_clip_distance, read each frame by rasterizer_xbox.c:2203). play_campaign_scene sets it from cinematic_frame_t.near_clip;
 * draw_viewmodel restores near_z to it. The clipper (clip_emit, outcodes, guard band) takes any positive near distance; the floor is the
 * smallest a10 asks for (x10 / x20: 0.01), the same order as the first-person rig's VM_NEAR 0.0117 that already draws through it. */
#define NEAR_Z_CINEMATIC_MIN 0.01f
static float world_near_z = NEAR_Z_WORLD;
/* Exterior x10 shots span the ship and ring. Keep their distant geometry in
 * the frustum; the interior/gameplay limits still bound PVR list work. */
static float map_far = 90.0f;        /* map.bin far clip (an Alpha map's sky fog distance), else a10's 90 */
/* VIDEO draw distance (video_apply_options), Dreamcast fill/vertex option, not OpenCE: scales the gameplay far clip and the
 * object ranges (MODEL_FAR, CARD_FAR). 1.0, the default, is the behaviour before the option. Per-placement .pl cull distances
 * stay absolute (the map maker's choice). */
static float draw_scale = 1.0f;
static objlight_grid_t light_grid;   /* bsp/<name>.dcl, the object light grid (tools/assets/export_object_lights.py, src/objlight.h); empty without the file */
/* Dynamic lights (src/dynlight.h, docs/CAMPAIGN_PRESENTATION.md "Dynamic lights"): bsp/<name>.dyl, the ligh attachments of the placed objects.
 * OBJECT LIGHTING value 2 (LIGHTMAP + LIGHTS) draws them on objects (dyn_obj, two per object) and on the BSP within their radius (dyn_chunk, a vertex
 * budget per frame); dyn_set's lit shader list also picks the unlit screens (sotr / schi without the transparent-lit bit, draw_part). */
static dynlight_set_t dyn_set;
static dynlight_frame_t dyn_frame;
static dynlight_draw_t dyn_obj;          /* the object being drawn: its lights in view space (dyn_object_prepare); count 0 for every other draw */
static int dyn_lights_on;                /* OBJECT LIGHTING value 2 and the BSP has lights this frame */
static uint32_t dyn_world_left;          /* BSP vertices the dynamic lights may still touch this frame */
#define DYN_WORLD_BUDGET 3000u           /* Dreamcast adaptation: BSP vertices lit per frame (chunks past it keep the lightmap alone) */
static int16_t *material_si;             /* per material: the dyn_set.si self-illumination row, -1 none (draw_self_illum) */
static int *material_si_tex;             /* per material: its RED mask's bitmaps.pak entry, -1 none */
static void dyn_bind(void);
/* Attachment emitters (CE fidelity plan B1, src/fx.h, docs/CAMPAIGN_PRESENTATION.md "Attachment emitters"): bsp/<name>.att, the pctl / effe
 * attachments of the placed objects and the gameplay vehicles, run through fx.c into the particle pool (att_update, draw_fx). */
static void att_load(const char *name);
static void att_bind(void);
static void att_free(void);
static void att_update(float dt);
static float far_gameplay = 90.0f;   /* map_far x draw_scale */
static float frame_far_z = 90.0f;   /* far clip of this frame: render_world sets it from cinema_mode / far_gameplay (was a per-use macro) */
#define FAR_Z frame_far_z
#define XF_STRIDE 8                /* transformed vertex: x y z u v r g b */
#define LIST_VERTEX_BUDGET 30000   /* 32-byte vertices per list; the 2 MB vertex buffer is 1 MB per list */

/* The default PVR setup has no punch-through list and only a 512 KB vertex buffer (about 5k triangles). */
static const pvr_init_params_t level_pvr = {
    /* opaque tiles hold 32 primitives: busy views overflowed 16 and dropped triangles. Translucent 16 -> 32 for the detail pass
     * (DETAIL_PASS): each ground tile gains up to two TR primitives per chunk. */
    .opb_sizes = { PVR_BINSIZE_32, PVR_BINSIZE_0, PVR_BINSIZE_32, PVR_BINSIZE_0, PVR_BINSIZE_0 },
    .vertex_buf_size = 2 * 1024 * 1024,
    .opb_overflow_count = 6,
    /* Double-buffered vertex buffer: KOS pvr_buffers.c pvr_allocate_buffers lays out BOTH TA banks (vertex, OPBs, tile matrix,
     * frame buffer at 0x0 and 0x400000) whatever this flag says, and texture_base = 2 x the per-bank size (:249-310). Disabling
     * only made pvr_scene.c:102 wait for the previous render at the first pvr_list_begin (7.5-10 ms of FP_WAIT per frame,
     * PERF_NOTES.md Boot B) while bank 1 sat allocated and unused. Enabling costs no VRAM. The CPU now submits frame N+1
     * while N renders, so every VRAM free goes through render_drain (pvr_wait_render_done). */
    .vbuf_doublebuf_disabled = 0
};
/* ANTI-ALIASING 2X (VIDEO EFFECTS; OpenCE port display.anti_aliasing, port/linux/src/d3d8_gl.c:90-131, "off" by default: the Xbox drew
 * without any). The PVR's one supersample is KOS fsaa: tiles twice the frame buffer's width (pvr_buffers.c:180), the scaler averaging
 * each horizontal pixel pair on write-back (PVR_SCALER_CFG_FSAA, pvr_init_shutdown.c:117); the frame buffer stays 640 (or 320) wide.
 * Dreamcast departure: horizontal only (OpenCE ssaa2x doubles both axes; no MSAA / FXAA on the PVR), and the HUD is drawn in the same
 * render, so it is supersampled too (OpenCE antialiases the 3D view before the HUD, render.c:415). Every vertex X goes through rscale_x /
 * hud_scale_x. VRAM: the OPBs scale with the tile count (pvr_buffers.c:221), so 32 / 32 bins over twice the tiles would take ~1 MiB of
 * texture memory; a half-width tile holds about half the primitives, so 16 / 16 keeps the OPB area at the 1x size (only the tile
 * matrix grows, 7 KB a bank). */
static const pvr_init_params_t level_pvr_fsaa = {
    .opb_sizes = { PVR_BINSIZE_16, PVR_BINSIZE_0, PVR_BINSIZE_16, PVR_BINSIZE_0, PVR_BINSIZE_0 },
    .vertex_buf_size = 2 * 1024 * 1024,
    .opb_overflow_count = 6,
    .vbuf_doublebuf_disabled = 0,
    .fsaa_enabled = 1
};
static uint32_t verts_left;
static campaign_t campaign;
static gameplay_t gameplay;
/* game_team_is_enemy(player team, actor team) (game/game_allegiance.c:192) through the allegiance table a mission script edits (ai_allegiance,
 * gameplay_set_allegiance): the one enemy test of the level glue. gameplay.c reads the same table (hostile). Covenant, Flood and sentinel are enemies of
 * the player until a script allies them; the player and the marines are GP_HUMAN; GP_NEUTRAL (monitor, cinematic wounded) is nobody's enemy. */
static int faction_hostile_to_player(unsigned faction) {
    return gameplay_factions_hostile(&gameplay, faction, GP_HUMAN);
}
static devices_t devices;
static device_controls_t device_controls;   /* campaign/controls.bin: the ctrl placements' behaviour (devices.h); empty when the map has none */
static int control_offer = -1;              /* device_controls index the player's aim offers this frame (players.c touch_device action result), -1 none */
static int control_latch;                   /* the action key that touched a control is still down: it must not reload */
_Static_assert(DEVICE_NAMES==CAMPAIGN_MAX_OBJECTS,"devices and campaign object tables must match");
static weapon_t weapon;
static void bind_projectile_tables(void);
static void resolve_fx_sheets(void);
static fx_t fx_pool;   /* cosmetic particles (muzzle flash, impacts, explosions): not part of checkpoints */
static unsigned particle_cap = FX_MAX;   /* VIDEO MORE particles (video_apply_options), re-applied after fx_init */
static int decal_quality = 1;            /* VIDEO particles row / presets: 0 Performance, 1 Balanced, 2 Fidelity */
static int campaign_mode, cinema_mode, campaign_armed, loading_bsp;
static int god_mode;
/* A file of the current map: map_root()/rel. Several may be in use in one expression, so it rotates four buffers. */
static const char *map_file(const char *rel) {
    static char paths[4][96];
    static unsigned next;
    char *p = paths[next++ & 3];
    snprintf(p, sizeof(paths[0]), "%s/%s", map_root(), rel);
    return p;
}
static int campaign_valid, checkpoint_valid;
static char campaign_error[128];
static float air_time;   /* seconds the player has been airborne: bipeds.c airborne_ticks, past 15 of them a melee blow scales 1.5 (units.c:9254) */
/* M4 player death (docs/WEAPON_AUDIT.md M4, player death). death_clock: the 92 game tick wait to the revert (src/death_timer.h,
 * main/main.c:main_lost_map_private), started on the tick of the death. dead_cam / dead_view: the OpenCE dead camera (src/deadcam.c), its
 * seed is the LOCAL render seed (dead_camera_new draws with real_local_random_range, never the gameplay stream). dead_view_on: render()
 * draws this frame from dead_view. All reset together by player_death_reset (a revert, a revive, a BSP unload, the level exit). */
static death_timer_t death_clock;
static deadcam_t dead_cam;
static uint32_t dead_cam_seed = 0x2545F491u;
static deadcam_view_t dead_view;
static int dead_view_on;
static void player_death_reset(void);
static float player_head=COLL_HEAD,player_fall;
static int player_grounded;
/* mission_a10 shows each objective as a help banner: show_hud_help_text true, hud_set_help_text N, sleep 120, show_hud_help_text false.
 * hud_set_objective_text itself draws nothing in a10 (its hudg objective colour has no up time, hud_messaging.c:1406). */
#define OBJECTIVE_BANNER_TICKS 120
static int objective_banner_index = -1, objective_banner_until;
static int scenario_help_pending = -1;
static autosave_t autosave;   /* the pending checkpoint request (autosave.h) */
static float autosave_acc;
static ai_data_t ai_data;     /* campaign/ai.bin: command lists, squads, firing positions (src/ai.h); empty when the file is absent */
static ai_state_t ai_state;
static void vehicle_combat_register(void);   /* CE fidelity F: the vehicles in the combat world and the AI pilots (defined by vehicle_pilot_die) */
static aivox_t aivox;   /* enemy and ally vocals of the loaded BSP (src/aivox.c); empty without sfx/aivox.bin */
static float ai_acc;   /* display_scenario_help: the screen to open before the next frame */
static int loading_error;
static struct { uint32_t tag; int volume; } voice_queue[32];
static unsigned voice_read,voice_write;
static int voice_started;
static int controller_missing;
static int hud_trigger, hud_throw;   /* held fire / grenade controls for the HUD crosshair states (OpenCE unit control flags) */
/* OpenCE aim (aim.c): zoom, aim assist target, look acceleration and autocenter state. docs/HUD.md */
static int zoom_level = -1, aim_has;
static aim_target_t aim_cur;
static aim_tracker_t aim_track;
static float aim_yaw_accel, aim_pitch_held, aim_yaw_held, aim_autolevel_held;
static uint32_t last_hit_serial;   /* gameplay.player.hit_serial already shown to the HUD; resynced on level entry */
static int aim_mouse_last;         /* OpenCE halo_linux_mouse_aiming: the mouse moved after the look stick last did (sticky) */
#define MOUSE_RADIANS_PER_PIXEL 0.0022f   /* OpenCE port/linux/src/xinput_sdl.c halo_linux_mouse_look, at look speed 5 */
/* Script flags of the HUD (hud_game.h HUD_PIECE_*): what the a10 tutorial script switches on and off. Part of checkpoints. */
static uint8_t hud_hide, hud_blink;
static const controls_map_t *hud_controls;   /* the bindings of the scheme in use, for the help text */
/* Scripted player state: player_enable_input (players.c:893: only the look stays), cinematic_start / _stop (cinematics.c:188, :242: input off, letterbox,
 * no HUD), unit_set_maximum_vitality (unit_scripting_commands.c:21), player0_look_invert_pitch, and camera_control / camera_set (camera_scripting.c:277:
 * a camera at a cutscene camera point of campaign/cameras.bin, DCCM, eased to the next point over the transition by the observer's quintic). */
typedef struct { char name[32]; float pos[3], yaw, pitch, roll, fov; } camera_point_t;
typedef struct {
    int on, have;                    /* camera_control, a pose exists */
    float cur[7], from[7], to[7];    /* x y z yaw pitch roll fov */
    float timer, total;              /* seconds left of the transition, its length */
    uint32_t rel_name;               /* P-C5 camera_set_relative: the scenario object name + 1 of the vehicle the pose is an offset from, 0 = an absolute pose */
    float rel_off[3];                /* the camera point's position, added to the vehicle's centre each frame */
    /* A2 camera_set_first_person (camera_scripting.c scripted_camera_set_first_person, first_person_camera.c first_person_camera_fake) of a unit that exists only as the
     * camera: it sits in seat fp_seat of the vehicle named fp_name - 1 (0 = off), its aim is the baked recording path row fp_row (-1 none) from gameplay tick fp_start */
    uint32_t fp_name, fp_start;
    int fp_seat, fp_row;
} script_camera_t;
static camera_point_t *camera_points;
static uint32_t camera_point_count;
static int player_input_off, cinematic_on, look_invert_script = -1, look_inverted_now, joystick_normal_now;
/* The unscaled maxima the scripts divide by (unit_scripting_commands.c:93 unit_scripting_set_current_vitality_of divides by
 * object.maximum_body/shield_vitality, the tag value before the difficulty rows). The cyborg's own 75 / 75 (weapons.bin player body,
 * gameplay_set_player_max(-1,-1)) is the default everywhere; only a script (the a10 Normal tutorial: 100 / 75) changes it. */
static float player_max_body = 75.0f, player_max_shield = 75.0f;
static script_camera_t scam;
#define BASE_HALF_FOV 0.61086524f   /* 35 degrees: the horizontal half field of view, tan 0.70020753821 */
static uint32_t campaign_music=CAMPAIGN_NONE;
static int campaign_music_volume=255, campaign_music_alt;   /* the playing looping sound is on its alternate (sound_looping_set_alternate) */
static struct {
    campaign_snapshot_t script;
    gameplay_t combat;
    devices_t doors;
    weapon_t weapon;
    ai_state_t ai;
    float eye[3], yaw, pitch;
    int armed;
    uint32_t music;
    int music_volume, music_alt;
    float head,fall;
    int grounded;
    uint8_t hud_hide,hud_blink;
    int player_input_off,cinematic_on,look_invert_script;
    float player_max_body,player_max_shield;
    script_camera_t scam;
    vehicles_t vehicles;                /* P-B6 (vehicles spec D11): the vehicle table, bit for bit (poses, seats, riders), valid only when vehicles_valid */
    int vehicles_valid, vehicles_bsp;   /* the table was saved by a living campaign in this BSP; 0 = a saved game (Continue): the vehicles come from the object bits */
    int vehicle_seat, vehicle_seat_slot;   /* the player's seat when saved: the vehicles.v[] slot and the seat index, -1 on foot */
} checkpoint;

typedef struct { float x, y, z, u, v, lu, lv; uint32_t argb; } bsp_vertex;
typedef struct { uint32_t shader; int16_t lightmap; uint16_t flags; uint32_t base; uint16_t kind, two_sided; } bsp_material;
/* DCBS v6 world_env side row (convert_bsp.py): OpenCE senv bumped-cube inputs. */
typedef struct { uint32_t cube; float perp[3], para[3], perp_brightness, para_brightness; uint32_t flags; } bsp_world_env;
#define GLASS_ROW 8u        /* flags bit 3: a glass material (convert_bsp.py glass_env_row; level.c glass_row) */
#define GLASS_TINT_ROW 16u  /* bit 4: its tint pass, rgb888 in bits 8..31 */
typedef struct { uint32_t first_chunk, chunk_count, first_portal, portal_count; int16_t sky, fog, sound_env, bg_sound; uint32_t pad[2]; } bsp_cluster;
typedef struct {
    uint16_t cluster, material;
    uint32_t first_index, index_count, first_vertex, vertex_count;
    float lo[3], hi[3];
    uint32_t pad;
} bsp_chunk;
typedef struct { int16_t front, back; uint32_t first_vert, vert_count; float centroid[3]; uint32_t pad; } bsp_portal;
typedef struct {
    uint32_t tag, offset, size;
    uint16_t w, h, side;
    uint8_t fmt, flags, mips, data_index;
    uint16_t height;   /* 0: side x side; else side x height, a rectangle without mips (sky clouds keep their aspect) */
    uint8_t pad[8];
} pak_texture;

#define TEX_H(e) ((e)->height ? (e)->height : (e)->side)
#define TEX_FMT_BUMP 3

typedef struct {
    pvr_ptr_t mem;
    pvr_poly_hdr_t op, tr, add, add_full;
    pvr_poly_hdr_t detail_mul2, detail_mul;   /* detail map layer: double biased multiply, multiply (make_headers) */
    int tried;
    uint8_t shrink_ok;    /* a landscape or model base map: fit_shrink_one may halve it while a load is short of VRAM */
    uint32_t fail_free;   /* tried and failed: pvr_mem_available() then; texture_for_scope retries once more VRAM is free */
} gpu_texture;

/* ---- detail maps (docs/DETAIL_MAPS.md) ----
 * OpenCE rasterizer_xbox_environment.c _rasterizer_environment_diffuse_texture_draw: base x primary/secondary detail x micro
 * detail in one multitexture pass, DESTCOLOR/ZERO over the lightmap, ZFUNC EQUAL, no z write. Dreamcast adaptation: the PVR has
 * no multitexture, so each layer is its own TR-list pass over the chunk with the base pass's exact positions (same z). DCBS v5
 * side blob (convert_bsp.py): per material 2 layers, 0 = primary or secondary detail, 1 = micro detail. */
#define DETAIL_PASS 1                /* 0 drops the pass (A/B profiling) */
#define DETAIL_FAR 12.0f             /* world units: default detail distance (menu.h video_detail_distance default) */
/* VIDEO MORE detail distance (video_apply_options; 0 = off), a Dreamcast fill-rate option on top of the converter's grey-mip
 * distance: draw_detail stops here, and the layer fades to neutral over its last 30% (detail_fade.h). Native bump has its own
 * range because its P8 fallback covers most PoA interior material. */
static float detail_far = DETAIL_FAR;
#define BUMP_FAR 6.0f                /* world units: default PoA native PVR bump distance (menu.h) */
static float bump_far = BUMP_FAR;
#define FX_VERTEX_RESERVE 1800       /* TR list vertices the translucent world never takes: cards, projectiles, tracers, particles */
#define DETAIL_RESERVE 2000          /* TR list vertices the detail pass never takes */
#define DETAIL_VERTEX_BUDGET 8000    /* most TR list vertices the detail pass spends per frame */
#define DETAIL_NONE 0xFFFFFFFFu
#define DETAIL_FUNC_MUL2 0           /* double biased multiply 2ab: blend DESTCOLOR / SRCCOLOR */
#define DETAIL_FUNC_MUL 1            /* multiply ab: blend DESTCOLOR / ZERO */
#define DETAIL_LAYER_BUMP 0x80000000u /* converter native PVR bump fallback; low bits remain the OpenCE detail function */
#define DETAIL_LAYER_FUNC_MASK 0x7fffffffu
/* KOS names PVR blend code 2 DESTCOLOR only; as the destination factor the hardware reads it as the source colour. */
#define DETAIL_BLEND_SRCCOLOR PVR_BLEND_DESTCOLOR
typedef struct { uint32_t tag; float su, sv, far_sq; uint32_t func; } bsp_detail_layer;

static uint8_t *bsp;
static int bsp_wound;   /* version 3: triangles wound front = (b-a)x(c-a) along the normal, back faces are culled (back_facing) */
static int bsp_strips;  /* version 4: chunk indices are strips (convert_bsp.py strip_indices, after halo-64), drawn as PVR strips */
static uint32_t counts[7], offsets[7];
static float start_pos[4];
static bsp_material *materials;
static bsp_cluster *clusters;
static bsp_chunk *chunks;
static bsp_vertex *vertices;
static uint16_t *indices;
typedef struct { shz_vec3_t tangent, bitangent, normal; int state; } bump_basis_t;
static bump_basis_t *bump_basis;   /* lazy UV frame per chunk; no per-vertex light calculations */
/* View-space positions and outcodes of this frame's detail-capable chunks, kept by the base pass (draw_chunk) for the detail pass: the
 * layer-0 transform of a chunk the base pass already transformed was the same ftrv and outcode again (PERF_NOTES 2026-10-20). Both
 * passes of a frame share view_mat, near and far, so the values are the ones the detail pass would have computed. A chunk that does
 * not fit (pool full) is transformed as before. detail_pool_stamp is light_frame of the store, so a chunk the base pass skipped (budget,
 * culled) is never read stale; render_world resets the pool. */
static uint32_t light_frame;   /* defined below, with the object lighting */
typedef struct { float x, y, z; uint32_t out; } detail_pos_t;
#define DETAIL_POOL_VERTICES 8192
static detail_pos_t *detail_pool;
static int32_t *detail_pool_slot;
static uint32_t *detail_pool_stamp, detail_pool_used;
static bsp_portal *portals;
static float cluster_lo[256][3], cluster_hi[256][3];

static FILE *pak;
static pak_texture *entries;
static uint32_t entry_count;
static gpu_texture *textures;          /* per pak entry */
static int *material_texture;   /* pak entry index, -1 none */
static bsp_detail_layer *detail_layers;   /* DCBS v5: 2 per material, aliases the file; NULL before v5 */
static int (*material_detail_texture)[2];   /* pak entry per material and layer, -1 none; NULL without detail_layers */
static bsp_world_env *world_env;           /* DCBS v6: one per material, aliases the file; NULL before v6 */
/* DCBS v7 texture animation (texanim.h, tools/assets/texanim.py bsp_table; CE fidelity Phase C): @128 offset, @132 record count, 80 B records each
 * naming its material. bsp_texanim_of: per material the record index, TEXANIM_NONE none (NULL: no table). bsp_texanim_xf: this frame's transform per
 * record, evaluated once a list by texanim_clock (a BSP has no render animation, rasterizer_xbox_environment.c:3184, so no object values and no fade). */
static texanim_rec_t *bsp_texanim;
static uint8_t *bsp_texanim_of;
static texanim_xf_t *bsp_texanim_xf;
static uint32_t bsp_texanim_count;
static void bsp_texanim_free(void) {
    free(bsp_texanim); free(bsp_texanim_of); free(bsp_texanim_xf);
    bsp_texanim = NULL; bsp_texanim_of = NULL; bsp_texanim_xf = NULL; bsp_texanim_count = 0;
}
static void bsp_texanim_load(uint32_t size) {
    bsp_texanim_free();
    uint32_t off, count;
    if (*(uint32_t *)(bsp + 4) < 7 || size < 136) return;
    memcpy(&off, bsp + 128, 4);
    memcpy(&count, bsp + 132, 4);
    if (!count || count >= TEXANIM_NONE || off < 160 || (off & 3) || off > size || (size - off) / TEXANIM_RECORD_BYTES < count) return;
    bsp_texanim = malloc(count * sizeof(*bsp_texanim));
    bsp_texanim_xf = malloc(count * sizeof(*bsp_texanim_xf));
    bsp_texanim_of = malloc(counts[0] ? counts[0] : 1);
    if (!bsp_texanim || !bsp_texanim_xf || !bsp_texanim_of) { bsp_texanim_free(); return; }
    memset(bsp_texanim_of, TEXANIM_NONE, counts[0] ? counts[0] : 1);
    for (uint32_t i = 0; i < count; i++) {
        texanim_read(bsp + off + i * TEXANIM_RECORD_BYTES, &bsp_texanim[i]);
        if (bsp_texanim[i].index < counts[0] && (bsp_texanim[i].flags & TEXANIM_UV)) bsp_texanim_of[bsp_texanim[i].index] = (uint8_t)i;
    }
    bsp_texanim_count = count;
}
static int *material_env_texture;          /* sphere-map pak entry per material, -1 none */
static int sky_available, sky_index = -1, space_exterior;
static int space_stars = -1, space_galaxy = -1, space_nebula = -1;
static int space_threshold = -1, space_basis = -1;
static uint8_t sky_mesh_ready[2];   /* sky model geometry per scenario sky (load_sky_mesh) */
static pvr_poly_hdr_t space_stars_header, space_galaxy_header;
static uint32_t space_engine_shader = UINT32_MAX;
static pvr_poly_hdr_t space_engine_header;
static int space_engine_ready;
static pvr_poly_hdr_t glass_header;
/* Glass (CE fidelity Phase D1, docs/CAMPAIGN_PRESENTATION.md "Glass"): OpenCE's tint pass, the frame times the background tint colour
 * (rasterizer_xbox_transparent_geometry.c:2868-2944, SRCBLEND ZERO / DESTBLEND SRCCOLOR; here DESTCOLOR / ZERO, the same product), flat
 * vertex colour. glass_rgb: XF_GLASS's and the model glass base pass's colour (the record's tint; the old invented wash without a record). */
static pvr_poly_hdr_t glass_tint_header;
static float glass_rgb[3] = { .68f, .78f, .88f };
static int glass_tint_on;   /* draw_chunk: the chunk is being drawn as the glass tint pass (XF_GLASS whatever its kind) */
static uint8_t draw_alpha = 255;
static uint8_t draw_kind;
/* draw_regions: > 0 while a fading body (corpse_fade_alpha) is drawn: every part goes on the translucent list at this opacity. */
static float draw_fade;
/* part_vertices: the placement being drawn ignores the far plane (a shooter or sniper past the far clip, placement_shooter). */
static int draw_no_far;
static float *xf;                       /* transformed chunk vertices: x y z u v */
static uint8_t *xf_out;                 /* per transformed vertex: which view planes it is outside of (see outcode) */
static uint32_t *xf_argb;               /* per transformed vertex: the packed colour draw_chunk's base pass submits (pack_rgb) */
static float *xf_scr;                 /* draw_part: per vertex screen x, y, 1/z and a pad (4 floats), so a triangle sends precomputed vertices */
typedef struct { float d; uint16_t i; } chunk_key_t;
static chunk_key_t *chunk_order;        /* this frame's visible chunks, nearest first */
static uint32_t chunk_order_count;
static uint32_t max_chunk_vertices, max_part_vertices;
static uint8_t visible[256];
static uint32_t vis_bits[8];             /* the same set as bits, for objects */
/* The BSP's own potentially visible sets (bsp/<name>.dcv, from the sbsp's cluster data): row = the cluster the eye is in, bit = a
 * cluster it can see. Bungie computed them from the real geometry, so what is behind a wall is not drawn (halo-64 culls with them). */
static uint32_t *pvs, pvs_count, pvs_words;
/* bsp/<name>.dco: per chunk, every cluster that lists any of its surfaces (a surface where clusters meet is listed by several, a chunk has
 * one home): drawn when any of them is visible (after halo-64's surface_homes: the home alone left holes at cluster borders). */
/* bsp/<name>.dcn (convert_bsp.py chunk_cone, chunks split by facing): per chunk the normal cone axis xyz, tan of its half angle (-1: never
 * skipped), min over its vertices of p . axis, bounding sphere centre xyz and radius. build_chunk_order skips a chunk whose every triangle faces
 * away from the eye before transforming anything (draw_chunk's back_facing would drop them one by one after the transform). */
static float (*chunk_cone)[10];   /* [9]: the chunk's cell group (consecutive chunks share it) */
static uint16_t *chunk_group_first;   /* per chunk: the first chunk of its cell group; its group box is group_box[that index] */
static float (*group_box)[6];
static uint32_t prof_cone_skipped, cone_skipped_f;
static uint32_t (*chunk_owner)[8];   /* 256 cluster bits per chunk (bit c of word c >> 5): DCO2, or a DCOW mask in word 0 and 1 */
/* Portal rectangles (Xbox Halo's structure_visibility_traverse_cluster): from the eye's cluster through each portal into the next,
 * the part of the screen a cluster can be seen through is the portal's screen rectangle cut by the one it was reached through.
 * A chunk is drawn only when its own screen rectangle meets the rectangle of a cluster that owns it. Rectangles are in view
 * units: x / (kx z), y / (ky z), the screen is [-1, 1]. */
static const float *portal_verts;   /* x y z per portal vertex (DCBS portal_verts) */
static float cluster_rect[256][4];
static uint8_t has_rect[256];
static uint32_t portal_adj_start[257];   /* per cluster, the first index into portal_adj_items (portal_adj.h); all zero without adjacency */
static uint16_t *portal_adj_items;
static int portal_cull = 1, portal_rects_on;
static uint32_t portal_walks;
static uint32_t vis_pvs_f, vis_portal_f;   /* VERBOSE VIS row: clusters in the home cluster's PVS (PVS), and left after the portal rectangles (clu) */
static int vis_home_f = -1;
static int portal_incomplete;
/* Closed-door gate (portal_door.h, docs/CULLING.md "Closed doors"; a Dreamcast departure from OpenCE's flood through closed doors): per portal, the door machine
 * placement that covers it, found once per BSP load (portal_doors_build). portal_walk skips the portal while door_gates_portal says that door is shut. */
typedef struct { int16_t placement, device; int8_t slot; uint8_t hit; float lo[3], hi[3]; portal_door_plane_t plane; } portal_door_t;   /* placement -1: no covering door; slot: its two leak bits; hit: counted this frame */
static portal_door_t *portal_door;
static uint32_t portal_door_count, portal_door_covered, portal_door_skips;   /* portals in the BSP, of them with a covering door, skipped this frame (VERBOSE VIS) */
/* The leak rule (portal_door.h): per chunk, per cell group (at its first chunk) and per static placement the bits slot * 2 + side of the gateable portals whose plane
 * the thing reaches on the camera's side. door_gate_seen: the (slot, side) pairs the gate skipped this frame. build_chunk_order and draw_models keep what the flood dropped
 * when the two meet. door_drawn: per placement the door_stamp of the last opaque pass that drew the door whole (a gate needs the previous pass's stamp). */
#define PORTAL_DOOR_SLOTS 32
static uint64_t *chunk_gate, *group_gate, *placement_gate, door_gate_seen;
static uint32_t placement_gate_count, *door_drawn, door_stamp = 1, door_leak_chunks;
static int draw_part_missing;   /* draw_regions skipped an opaque part for want of a texture (the door gate treats such a door as not drawn) */
static uint32_t vis_pvs_bits[8];   /* the home cluster's PVS as bits, before the portal rectangles narrow it (the leak rule stays inside it) */
static int door_gates_portal(uint32_t portal);
static void door_gate_frame(void);
static void portal_doors_build(void);
#define PORTAL_DEPTH 16
#define PORTAL_WALK_MAX 4096

static float cam[3], yaw, pitch, focal = 320.0f / 0.70020753821f;   /* tan(35 degrees) horizontal half fov */
static float camera_roll;
/* Video options. xsq 0.75 = widescreen: 16:9 content squeezed into the 4:3 frame (same vertical fov, wider horizontal one).
 * rscale 0.5 is the 320x240 video mode (VIDEO resolution): world and HUD both draw in 320x240 pixels, the video hardware doubles
 * them. HUD code keeps 640x480 coordinates and scales through hud_scale (hud.h). */
static float xsq = 1.0f, rscale = 1.0f;
static int screen_low;   /* the 320x240 video mode is active */
/* ANTI-ALIASING 2X is active (level_pvr_fsaa): fsaa_x 2, the X scale of the PVR's tile space over the frame buffer; rscale_x = rscale *
 * fsaa_x, the X scale of every vertex sent to the PVR (y keeps rscale). focal stays in output pixels, so pixel-size LOD tests do not move. */
static int screen_fsaa;
static float fsaa_x = 1.0f, rscale_x = 1.0f;
static float frustum_x, frustum_y; /* refreshed with camera, reused per vertex */
static float right_axis[3], up_axis[3], fwd_axis[3];
static shz_mat3x4_t view_mat;   /* world -> view (x right, y up, z depth), loaded into XMTRX for every transform */
static float brightness = 1.0f;   /* multiplies baked vertex colours */

/* ---- depth cues the port did not draw (docs/CAMPAIGN_PRESENTATION.md "Depth: object lighting, fog, shadows") ----
 * Object lighting: OpenCE lights a model from the lightmap under it (object_lights.c build_distant_lights, objlight.h): ambient plus two
 * coloured distant lights per vertex instead of the fixed grey sun. VIDEO MORE OBJECT LIGHTING (video_apply_options) picks it.
 * OBJ_LIGHT_GAIN: the BSP's vertex colours are the lightmap x LM_GAIN 1.6 (tools/assets/convert_bsp.py); OpenCE multiplies world and objects
 * by the same raw lightmap, so the objects take the same gain to keep OpenCE's object-to-world brightness ratio (Dreamcast adaptation). */
#define OBJ_LIGHT_GAIN 1.6f
static int object_lighting_mode = VIDEO_LIGHTING_DEFAULT;
/* Atmospheric fog (atmofog.h): this frame's fog is on the PVR fog table; fog_on marks the headers that take it (prim_fogged). */
static atmofog_state_t fog_state;
static int fog_on;
static atmofog_params_t fog_sent;
static float fog_sent_clip;
static int fog_sent_valid;
/* Object shadows (shadow.h): VIDEO MORE OBJECT SHADOWS, the casters per frame (0 off). */
static unsigned shadow_cap = 8;
static uint8_t shadow_cast;   /* OBJECT SHADOWS "16 CAST": the round shadow leans along OpenCE's shadow vector; else straight down (menu.h video_shadow_cast) */
/* Shadow volumes (shadow_volume.h, draw_shadow_volumes; CE fidelity plan Phase H). shadow_volume_mode: menu.h video_shadow_volume of the option
 * (1 heroes, 2 also every caster). shadow_mod_on: level_pvr_start opened the opaque modifier list (OBJECT SHADOWS above 0 there; a change in the
 * pause menu applies at the next level load, like the resolution). shadow_mod_cmd: PVR_TA_CMD_MODIFIER (cheap shadow mode: bit 6 clear, the
 * 32 B vertex kept) while volumes draw, else 0. prim_mod_cmd: what prim_world ORs into a header now (the opaque BSP walk, a hero's opaque parts).
 * mod_vertex_charge: vertex buffer units the modifier list took this frame, off the translucent list's budget (the lists share one TA buffer). */
static uint8_t shadow_volume_mode, shadow_mod_on;
static uint32_t shadow_mod_cmd, prim_mod_cmd, mod_vertex_charge;
static uint32_t shadow_mod_kb;   /* the texture RAM the modifier bins took (level_pvr_start, VERBOSE VOL row) */
/* VIDEO MORE reflection levels (menu.h VIDEO_REFL_OFF / BASIC / MEDIUM / FULL), set by video_apply_options:
 *   env_refl      walls, floors, pipes (senv bumped cube): BASIC / MEDIUM the chrome matcap pass (matcap.h), FULL the real pass
 *   vehicle_refl  scenario vehicles: BASIC the one the player rides, MEDIUM those within REFLECTION DISTANCE, FULL all
 *   armour_refl   characters (the Chief): BASIC the visor on its base mesh, MEDIUM its 4x mesh, FULL its 16x mesh and the armour (env_levels.h) */
static int env_refl = VIDEO_REFL_MEDIUM, vehicle_refl = VIDEO_REFL_MEDIUM, armour_refl = VIDEO_REFL_MEDIUM;
static const env_probe_t *env_probe_for(int entry);   /* the matcap's reflection map copies (defined with the world reflection) */
static float matcap_cap = 1e30f;   /* the wall matcap pass's reach the vertex budget allows (draw_world_reflections) */

/* A world or model header with this frame's atmospheric fog: OpenCE fogs the BSP and models (structure_render_fog, the model fog constant).
 * The PVR applies the table per pixel when the header's fog type is TABLE (mode2 bits 22-23, value 0). Additive headers (blend dst ONE: add,
 * add_full, the space engine glow) stay unfogged: the PVR would add the fog colour with them. The sky, backdrop, FX, decals, detail and
 * reflection layers never come here. */
static inline void prim_world(const pvr_poly_hdr_t *h) {
    const int fog = fog_on && ((h->mode2 >> 26) & 7u) != PVR_BLEND_ONE && ((h->mode2 >> 29) & 7u) != PVR_BLEND_DESTCOLOR;   /* multiply: fog would tint the factor */
    if (fog || prim_mod_cmd) {
        pvr_poly_hdr_t f = *h;
        if (fog) f.mode2 &= ~(3u << 22);   /* PVR_FOG_TABLE */
        f.cmd |= prim_mod_cmd;   /* shadow volumes: the cheap-shadow modifier bit (draw_shadow_volumes), an opaque header only */
        pvr_prim(&f, sizeof(f));
    } else
        pvr_prim((void *)h, sizeof(*h));
}
static inline void prim_fogged(const pvr_poly_hdr_t *h) { prim_world(h); }

/* Shader kind 5 (convert_bsp.base_map): OpenCE framebuffer blend multiply, rasterizer_xbox.c rasterizer_set_framebuffer_blend_function
 * DESTCOLOR / ZERO, frame * texel, drawn unlit (flat white vertices). The translucent header with its blend swapped: no extra
 * header per texture. Users: the x10 Halo ring's night side, Cortana's holo pedestal. */
#define KIND_MULTIPLY 5
static inline pvr_poly_hdr_t multiply_header(const pvr_poly_hdr_t *tr) {
    pvr_poly_hdr_t h = *tr;
    h.mode2 = (h.mode2 & ~(0x3Fu << 26)) | ((uint32_t)PVR_BLEND_DESTCOLOR << 29) | ((uint32_t)PVR_BLEND_ZERO << 26);
    return h;
}

/* ---- the Chief's flashlight (src/flashlight.c, docs/CAMPAIGN_RUNTIME.md "Flashlight") ----
 * Power ramp, automatic switch, beam term and ambient floor live in flashlight.c (portable, host tested). Here: the one instance
 * and the vertex-colour hooks in draw_chunk / draw_part. */
static flashlight_t flash;
static uint64_t flash_last_ms;       /* 0 after load / pause so the first dt is 0 (OpenCE power only advances on game ticks) */
/* The regular flashlight term is evaluated at BSP vertices. Big, dark floor and ceiling triangles can have no vertex near the
 * crosshair, so add one cheap, surface-bound splash at the ray hit. It follows the same render-camera forward that OpenCE gives
 * the first-person weapon flashlight marker (first_person_weapons.c:689-720). The ray is cached at 30 Hz: PVR needs the splash
 * because it cannot evaluate a dynamic light per pixel, but a collision trace per submitted frame would be avoidable CPU cost. */
typedef struct { float pos[3], normal[3]; int hit; } flashlight_aim_t;
static flashlight_aim_t flash_aim;
static uint64_t flash_aim_next_ms;
static int flash_models = 1;         /* lights actors and scenery; the first-person gun and arms are skipped (Dreamcast choice, see docs) */
/* VIDEO MORE flashlight on objects (video_apply_options): 0 keeps flash_models off, so the beam lights the world only. Dreamcast
 * option (OpenCE lights every object in the cone); 1, the default, is the behaviour before it. */
static int flash_objects = 1;
static menu_t *pause_menu;
static void (*pause_draw)(const menu_t *, int, uint64_t);
static int pause_active;
void level_set_pause_menu(menu_t *menu, void (*draw)(const menu_t *, int, uint64_t)) {
    pause_menu=menu;pause_draw=draw;
}
static uint64_t stats_previous_end;
static uint64_t stats_present_ns;   /* last GPU render time (VERBOSE) */
static unsigned stats_cpu, stats_gpu;
static int stats_valid;
static unsigned stats_scene;
static int walk_mode = 1, show_stats = 0;   /* walk is the normal game; fly is a hidden debug mode */
/* The flashlight and its ambient floor exist in campaign walk mode only: cinematics, the debug fly viewer and the space exterior
 * render the baked colours unchanged. */
static inline int flash_active(void) { return campaign_mode && walk_mode && !cinema_mode && !space_exterior; }
static int loading_textures;
void level_set_debug_info(int level) { show_stats=level<0?0:level>3?3:level; }   /* 0 off, 1 simple, 2 verbose, 3 assets (the per model list, asset_stats.h) */
#define STATS_ASSETS 3
static asset_stats_t asset_stats;   /* ASSETS tier: the models drawn this frame, cleared by frame_counters_reset, filled only while show_stats == STATS_ASSETS */
static uint32_t frame_triangles, frame_vertices, visible_clusters;
static float fps_shown;
/* profiling counters shown by draw_stats(): see docs/PROFILING.md for the row layout */
static uint32_t frame_transforms, frame_budget_start, frame_detail_chunks;
static uint32_t frame_chunks, prof_uploads, prof_upload_fails, prof_budget_hits, prof_peak_tris;
static uint32_t frame_upload_us, prof_submit_us, prof_wait_us, prof_worst_ms;
/* PERF_PLAN phase 0 culling counters: the *_f values are the last completed frame's, shown on the VERBOSE CULL row. */
static uint32_t prof_portal_overruns, prof_rect_rejected, prof_rect_bypassed, prof_clip_emit, prof_ai_ticks;
static uint32_t cull_walks_f, cull_ovf_f, cull_rej_f, cull_byp_f, cull_clip_f, sim_ai_f, sim_gp_f;
static amove_frame_t amove_f;   /* the last completed frame's OpenCE mover counters, VERBOSE SIM row */
static uint32_t prof_gp_tick_last;
static perf_counters_t perf_frame;   /* the sim counters of the frame before this render */
/* FP_FX is five jobs: fx_update, draw_fx, draw_projectiles, draw_weapon_effects (the tag HUD frame) and the attachment emitters (att_update,
 * slot 4, CE fidelity plan B1). Boot A read 4-5.5 ms with the HUD up and 0.2 ms with it hidden; these microsecond sums say which it is (VERBOSE FXSPLIT row). */
static uint32_t prof_fx_us[5], fx_us_f[5];
static uint32_t prof_refl_us, refl_us_f;   /* VERBOSE: the reflection passes' cost (the real wall pass or the matcap passes) */
static uint32_t prof_mc_wall, prof_mc_obj, mc_wall_f, mc_obj_f;   /* VERBOSE: vertices the matcap passes transformed (walls, models) */
/* FP_MODELS is the first person rig (both lists), draw_models opaque and draw_models translucent: microseconds and transformed model
 * vertices of each (VERBOSE MODSPLIT row), to pick between PERF_PLAN phases 9 (pose and skin once) and 10 (strips). */
static uint32_t prof_mod_us[3], prof_mod_vtx[3], mod_us_f[3], mod_vtx_f[3];
/* Inside draw_part, VERBOSE only (the timer reads cost about a microsecond a part): the vertex loop, the triangle loop, parts and triangles
 * looked at. Boot D: precomputing the triangle corners (emit_pre) did not move models' 2.0-3.2 us per vertex, so which loop it is is unknown. */
static uint32_t prof_part_vtx_us, prof_part_tri_us, prof_parts, prof_part_tris, part_f[4];
static uint32_t hud_prof_f[HUD_PROF_SLOTS], hud_pips_f;
/* Posed node-sphere cull (model_bounds.h, pose_cull_setup): per render, placements tested, skipped whole, wholly inside the view (where a per vertex outcode-free
 * path would apply), parts skipped and the vertices they hold (draw_part's `transformed` never counts them), and cutscene clip placements that reached the draw.
 * pcull_f: the render before (VERBOSE POSE row). */
static uint32_t prof_pcull[6], pcull_f[6];
enum { PCULL_TESTED, PCULL_SKIPPED, PCULL_INSIDE, PCULL_PARTS, PCULL_VERTS, PCULL_CINEMA };
#define MOD_TIMED(slot, statement) do { uint64_t mod_t0 = timer_us_gettime64(); uint32_t mod_v0 = frame_transforms; statement;     prof_mod_us[slot] += (uint32_t)(timer_us_gettime64() - mod_t0); prof_mod_vtx[slot] += frame_transforms - mod_v0; } while (0)
#define FX_TIMED(slot, statement) do { uint64_t fx_t0 = timer_us_gettime64(); statement; prof_fx_us[slot] += (uint32_t)(timer_us_gettime64() - fx_t0); } while (0)
static coll_stats_t coll_frame;
/* Resource high-water marks for one campaign run. AICA counts tracked SFX and
 * stream buffers; the KOS driver and allocator overhead are outside this sum. */
static size_t resource_peak_ram, resource_peak_vram;
static size_t vram_pool;   /* texture pool after pvr_init (level_pvr_start): the VRAM % of the overlay and the VMU */
static unsigned upload_fail_logged;   /* failed uploads printed since the last load_assets (UPLOAD_FAIL_LOG) */
#define UPLOAD_FAIL_LOG 16
static uint32_t resource_peak_audio;
static frame_profile_t frame_profile;
static void sample_resource_peaks(void);
#define PROFILE_JOB(job, statement) do { \
    unsigned saved_job = frame_profile_enter(&frame_profile, job, timer_us_gettime64()); \
    statement; \
    frame_profile_enter(&frame_profile, saved_job, timer_us_gettime64()); \
} while (0)

static int use_lighting = 1;   /* baked vertex colours (X toggles) */

static int read_at(FILE *f, uint32_t off, void *dst, size_t n) {
    return fseek(f, (long)off, SEEK_SET) == 0 && fread(dst, 1, n, f) == n;
}

static void preload_sound(uint32_t tag) {
    char fallback[32];
    const char *name = asset_tag_name(tag);
    if (!name) {
        snprintf(fallback, sizeof(fallback), "sound tag %lu", (unsigned long)tag);
        name = fallback;
    }
    loading_show("Loading sound effect", name);
    sfx_preload(tag);
}

static pvr_ptr_t upload_texture(const pak_texture *e) {
    void *tmp = memalign(32, (e->size + 31) & ~31u);
    if (!tmp)
        return NULL;
    pvr_ptr_t mem = NULL;
    int read_ok = loading_textures ? loading_read(pak, e->offset, tmp, e->size)
                                   : read_at(pak, e->offset, tmp, e->size);
    if (read_ok && (mem = pvr_mem_malloc((e->size + 31) & ~31u)))
        pvr_txr_load(tmp, mem, (e->size + 31) & ~31u);
    free(tmp);
    return mem;
}

static uint32_t pvr_format(const pak_texture *e) {
    static const uint32_t colour[3] = { PVR_TXRFMT_ARGB1555, PVR_TXRFMT_RGB565, PVR_TXRFMT_ARGB4444 };
    uint32_t f = e->fmt == TEX_FMT_BUMP ? PVR_TXRFMT_BUMP : colour[e->fmt > 2 ? 2 : e->fmt];
    f |= (e->flags & 1) ? PVR_TXRFMT_TWIDDLED : PVR_TXRFMT_NONTWIDDLED;
    if (e->flags & 2)
        f |= PVR_TXRFMT_VQ_ENABLE;
    return f;
}

static void make_headers(gpu_texture *t, const pak_texture *e) {
    pvr_poly_cxt_t c;
    int filter = PVR_FILTER_BILINEAR;
    uint32_t fmt = pvr_format(e);
    if (e->fmt == TEX_FMT_BUMP) {
        /* Native bump returns white RGB + computed brightness alpha. DECAL against
         * the vertex fade colour yields brightness near, white at the far limit.
         * Multiply the existing lit base; K1/K2/K3/Q live in vertex oargb. */
        pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, fmt, e->side, TEX_H(e), t->mem, PVR_FILTER_NEAREST);
        c.gen.culling = PVR_CULLING_NONE;
        c.gen.fog_type = PVR_FOG_DISABLE;
        c.gen.specular = PVR_SPECULAR_ENABLE;
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
        c.depth.comparison = PVR_DEPTHCMP_GEQUAL;
        c.txr.env = PVR_TXRENV_DECAL;
        c.blend.src = PVR_BLEND_DESTCOLOR;
        c.blend.dst = PVR_BLEND_ZERO;
        pvr_poly_compile(&t->detail_mul, &c);
        return;
    }
    pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, fmt, e->side, TEX_H(e), t->mem, filter);
    c.gen.culling = PVR_CULLING_NONE;
    c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;
    pvr_poly_compile(&t->op, &c);
        pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, fmt, e->side, TEX_H(e), t->mem, filter);
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;
    pvr_poly_compile(&t->tr, &c);
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = PVR_BLEND_ONE;
    c.txr.env = PVR_TXRENV_MODULATEALPHA;
    pvr_poly_compile(&t->add, &c);
    /* OpenCE distinguishes add from alpha_multiply_add. Cortana uses add. */
    c.blend.src = PVR_BLEND_ONE;
    pvr_poly_compile(&t->add_full, &c);
    /* Detail layers (OpenCE rasterizer_xbox_environment.c :1447-1462: no z write, blend over the frame). The TR list sorts by
     * depth and draws equal z, so the layer lands exactly on the base pass. Unfogged: the base pass carries the fog (prim_fogged). */
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, fmt, e->side, TEX_H(e), t->mem, filter);
    c.gen.culling = PVR_CULLING_NONE;
    c.gen.fog_type = PVR_FOG_DISABLE;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;
    c.txr.env = PVR_TXRENV_MODULATE;
    /* Offset colour on (Dreamcast departure, detail_fade.h): MODULATE + offset = tex * colour + oargb fades the layer to its
     * neutral value at the detail distance. KOS pvr_prim.c pvr_poly_compile puts gen.specular in PVR_TA_CMD_SPECULAR. */
    c.gen.specular = PVR_SPECULAR_ENABLE;
    c.blend.src = PVR_BLEND_DESTCOLOR;
    c.blend.dst = DETAIL_BLEND_SRCCOLOR;   /* src*dst + dst*src = 2ab, OpenCE double biased multiply */
    pvr_poly_compile(&t->detail_mul2, &c);
    c.blend.dst = PVR_BLEND_ZERO;          /* ab, OpenCE multiply */
    pvr_poly_compile(&t->detail_mul, &c);
}

static void make_glass_header(void) {
    pvr_poly_cxt_t c;
    pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = PVR_BLEND_INVSRCALPHA;
    pvr_poly_compile(&glass_header, &c);
    c.blend.src = PVR_BLEND_DESTCOLOR;   /* glass tint: frame x vertex colour */
    c.blend.dst = PVR_BLEND_ZERO;
    pvr_poly_compile(&glass_tint_header, &c);
}

/* A linear scan of every texture of the pak. The HUD asks twice per sprite every frame (level_hud_texture, level_hud_size: about 100 asks,
 * each walking thousands of 28 byte records and flushing the data cache), which was the whole 4-6 ms of FP_FX (Boot B FXSPLIT: hud 3.9-6.1 ms,
 * the other three jobs 0.0-0.1). Answers, misses included, are kept in a direct mapped cache; entry_epoch changes whenever the entries array does. */
#define ENTRY_CACHE 256
static struct { uint32_t tag, epoch; int data_index, entry; } entry_cache[ENTRY_CACHE];
static uint32_t entry_epoch = 1;

static int find_entry(uint32_t tag, int data_index) {
    uint32_t slot = (tag * 31u + (uint32_t)data_index) & (ENTRY_CACHE - 1);
    if (entry_cache[slot].epoch == entry_epoch && entry_cache[slot].tag == tag && entry_cache[slot].data_index == data_index)
        return entry_cache[slot].entry;
    int found = -1;
    for (uint32_t i = 0; i < entry_count; i++)
        if (entries[i].tag == tag && entries[i].data_index == data_index) { found = (int)i; break; }
    entry_cache[slot].tag = tag; entry_cache[slot].data_index = data_index; entry_cache[slot].entry = found; entry_cache[slot].epoch = entry_epoch;
    return found;
}

/* PERFORMANCE preset texture cap (src/texcap.h, docs/ASSETS.md "Performance texture cap"): actors (characters\ models) and the landscape
 * (BSP material base maps) upload at 128 px at most, by dropping the top mip. Everything else keeps its baked size: skies, sky objects
 * and the space backdrop, vehicles, weapons, scenery, effects, HUD, detail layers. Which caller touches a texture first decides, since
 * one pak entry is one upload: a map shared by an actor and a vehicle follows whoever asked first (counted in tex_cap_stats). Set by
 * video_apply_options; textures already resident keep their size until they are uploaded again. */
static int tex_cap_on;
static struct { uint32_t capped, kept_no_mips, saved_bytes; } tex_cap_stats;

/* pvr_mem_available() walks the KOS free-bin list. A failed texture asks for it on every lookup (per chunk, per model part), so the
 * lookups read a copy refreshed once a frame (render) and after every free here; a stale copy only delays a retry by a frame. */
static size_t pvr_free_cache;
static int pvr_free_valid;
static size_t vram_free_now(void) {
    if (!pvr_free_valid) { pvr_free_cache = pvr_mem_available(); pvr_free_valid = 1; }
    return pvr_free_cache;
}

/* Serial diagnosis of a full texture pool: printed at the first failed upload of a load. Totals by kind and the largest residents, so a
 * 1.8 MB pool (640x480: both TA banks sit below it) can be read instead of guessed. hud_keep marks the HUD sprite sheets. */
static uint8_t *hud_keep;
static uint32_t card_vram;   /* bytes of impostor atlases resident (defined below) */
static void vram_report(void) {
    unsigned long total = 0, hud = 0, bump = 0, other = 0, count = 0;
    for (uint32_t i = 0; i < entry_count; i++) {
        if (!textures[i].mem) continue;
        unsigned long b = (entries[i].size + 31) & ~31u;
        total += b; count++;
        if (hud_keep && hud_keep[i]) hud += b;
        else if (entries[i].fmt == TEX_FMT_BUMP) bump += b;
        else other += b;
    }
    printf("VRAM report: %lu textures, %lu KB resident (HUD %lu KB, bump %lu KB, other %lu KB), cards %lu KB, %lu KB free\n", count, total / 1024,
           hud / 1024, bump / 1024, other / 1024, (unsigned long)(card_vram / 1024), (unsigned long)(pvr_mem_available() / 1024));
    uint8_t shown[16384 / 8] = { 0 };   /* the 12 largest */
    for (int n = 0; n < 12; n++) {
        int pick = -1;
        for (uint32_t i = 0; i < entry_count && i < 16384; i++)
            if (textures[i].mem && !(shown[i >> 3] & (1u << (i & 7))) && (pick < 0 || entries[i].size > entries[pick].size)) pick = (int)i;
        if (pick < 0) break;
        shown[pick >> 3] |= (uint8_t)(1u << (pick & 7));
        const char *name = asset_tag_name(entries[pick].tag);
        printf("  %lu KB %ux%u fmt %u%s %s (tag %lu)\n", (unsigned long)(entries[pick].size / 1024), entries[pick].w, entries[pick].h, entries[pick].fmt,
               hud_keep && hud_keep[pick] ? " HUD" : "", name ? name : "?", (unsigned long)entries[pick].tag);
    }
}

/* The last failed uploads, for the VERBOSE VRAM rows (the serial line above is out of reach without a console). */
static uint32_t fit_levels, fit_saved;   /* fit_shrink_one: levels dropped and bytes saved this load */
static char fail_recent[3][40];
static unsigned fail_recent_n;

/* VERBOSE rows: what the texture pool holds (totals, the three largest residents) and the last failures. Refreshed with the overlay cache. */
static int vram_rows(char out[][96]) {
    unsigned long total = 0, hud = 0, bump = 0, other = 0, count = 0;
    int top[3] = { -1, -1, -1 };
    for (uint32_t i = 0; i < entry_count; i++) {
        if (!textures[i].mem) continue;
        unsigned long b = (entries[i].size + 31) & ~31u;
        total += b; count++;
        if (hud_keep && hud_keep[i]) hud += b;
        else if (entries[i].fmt == TEX_FMT_BUMP) bump += b;
        else other += b;
        for (int k = 0; k < 3; k++)
            if (top[k] < 0 || entries[i].size > entries[top[k]].size) {
                for (int j = 2; j > k; j--) top[j] = top[j - 1];
                top[k] = (int)i;
                break;
            }
    }
    int n = 0;
    snprintf(out[n++], 96, "TEX %lu resident %lu KB: HUD %lu bump %lu other %lu  cards %lu  free %lu KB  shrunk %lu lvl -%lu KB", count, total / 1024,
             hud / 1024, bump / 1024, other / 1024, (unsigned long)(card_vram / 1024), (unsigned long)(pvr_mem_available() / 1024),
             (unsigned long)fit_levels, (unsigned long)(fit_saved / 1024));
    (void)top;   /* the three largest residents are in the serial VRAM report; the screen keeps the rows for what is drawn (VIS, HOT) */
    snprintf(out[n++], 96, "  failed: %.40s | %.40s | %.40s", fail_recent[0], fail_recent[1], fail_recent[2]);
    return n;
}

/* Fit by shrinking (Dreamcast resource adaptation, not an OpenCE change: the Xbox has 64 MB, the PVR texture pool is ~1.8 MB at 640x480 and an
 * outdoor map wants about 4 MB of VQ maps). While a load is short of VRAM, the largest landscape or model base map is uploaded again one mip
 * level smaller (texcap.h: the top mip is the last bytes of the chain, so the entry stays valid at the same offset) until the next texture fits,
 * instead of that texture, a gun or a particle sheet failing to upload at all. Load time only: nothing frees a map a frame is using. Nothing
 * below 64 px, nothing without a mip chain, never a HUD sheet, bump or sky map. Counted for the VERBOSE TEX row. */
#define FIT_MIN_SIDE 64
#define FIT_SLACK (192u * 1024u)   /* left free at the end of a load: weapons picked up later upload lazily */
static void render_drain(void);
static int fit_shrink_one(void) {
    int pick = -1;
    for (uint32_t i = 0; i < entry_count; i++) {
        const pak_texture *e = &entries[i];
        if (!textures[i].mem || !textures[i].shrink_ok || e->height || !(e->flags & 4) || e->mips < 2 || e->side <= FIT_MIN_SIDE) continue;
        if (pick < 0 || e->size > entries[pick].size) pick = (int)i;
    }
    if (pick < 0) return 0;
    pak_texture *e = &entries[pick];
    gpu_texture *t = &textures[pick];
    uint32_t before = e->size;
    render_drain();   /* the loading screen may still be rendering: wait before a VRAM free */
    pvr_mem_free(t->mem);
    t->mem = NULL;
    pvr_free_valid = 0;
    if (!texcap_drop(&e->size, &e->side, &e->mips, &e->pad[0], e->flags, e->height, (unsigned)(e->side / 2))) {
        t->mem = upload_texture(e);   /* nothing to drop after all: put it back as it was */
        if (t->mem) make_headers(t, e);
        t->shrink_ok = 0;
        return t->mem != NULL;
    }
    t->mem = upload_texture(e);
    if (t->mem) make_headers(t, e);
    else t->tried = 0;   /* lost (a fragmented pool): the next lookup tries again */
    fit_levels++;
    fit_saved += before - e->size;
    return 1;
}

/* Frees room for `bytes` by shrinking; 0 when nothing more can shrink. */
static int fit_room(uint32_t bytes) {
    for (int guard = 0; guard < 64; guard++) {
        if (pvr_mem_available() >= bytes) return 1;
        if (!fit_shrink_one()) return 0;
    }
    return 0;
}

static gpu_texture *texture_for_scope(int entry, int scope) {
    if (entry < 0)
        return NULL;
    if (entries[entry].fmt == TEX_FMT_BUMP && bump_far <= 0.0f)
        return NULL;   /* OFF never allocates, including indirect/preload callers */
    gpu_texture *t = &textures[entry];
    /* A failed upload is retried once VRAM has been freed (a card release, a bump free, a trim) and the texture fits: one compare per
     * frame while the pool stays full, no disc read loop. Without this a full VRAM left a floor or a gun undrawn for the whole BSP. */
    if (t->tried && !t->mem && vram_free_now() > t->fail_free && vram_free_now() >= ((entries[entry].size + 31) & ~31u))
        t->tried = 0;
    if (!t->tried) {
        t->tried = 1;
        pak_texture *e = &entries[entry];
        uint32_t baked = e->size;
        const unsigned side_limit = texcap_limit(tex_cap_on, scope);
        texcap_prepare_limit(&e->size, &e->side, &e->mips, &e->pad[0], e->flags, e->height, side_limit);
        if (e->size != baked)
            tex_cap_stats.capped++;
        else if (e->side > side_limit)
            tex_cap_stats.kept_no_mips++;   /* no chain to halve: uploaded as baked */
        if (baked > e->size)
            tex_cap_stats.saved_bytes += baked - e->size;
        uint64_t t0 = timer_us_gettime64();
        PROFILE_JOB(FP_UPLOAD, t->mem = upload_texture(&entries[entry]));
        if (!t->mem && loading_textures && entries[entry].fmt != TEX_FMT_BUMP && fit_room((entries[entry].size + 31) & ~31u))
            t->mem = upload_texture(&entries[entry]);   /* shrunk the biggest maps to make room (fit_shrink_one) */
        frame_upload_us += (uint32_t)(timer_us_gettime64() - t0);
        prof_uploads++;
        if (t->mem)
            make_headers(t, &entries[entry]);
        else {
            prof_upload_fails++;
            pvr_free_valid = 0;
            t->fail_free = (uint32_t)vram_free_now();
            if (upload_fail_logged == 0) vram_report();
            {
                const char *fname = asset_tag_name(entries[entry].tag);
                memmove(fail_recent[1], fail_recent[0], sizeof(fail_recent[0]) * 2);
                snprintf(fail_recent[0], sizeof(fail_recent[0]), "%.24s %luKB", fname ? fname : "?", (unsigned long)(entries[entry].size / 1024));
                fail_recent_n++;
            }
            if (upload_fail_logged++ < UPLOAD_FAIL_LOG) {
                const char *name = asset_tag_name(entries[entry].tag);
                printf("Texture upload failed: %s (tag %lu), %lu KB, %lu KB VRAM free\n", name ? name : "?",
                       (unsigned long)entries[entry].tag, (unsigned long)(entries[entry].size / 1024), (unsigned long)(t->fail_free / 1024));
            }
        }
    }
    return t->mem ? t : NULL;
}

static gpu_texture *texture_for(int entry) { return texture_for_scope(entry, TEXCAP_SCOPE_NONE); }
static gpu_texture *texture_land(int entry) { return texture_for_scope(entry, TEXCAP_SCOPE_LANDSCAPE); }

/* HUD bitmaps (hud_game.c): the bitmaps.pak texture of (tag, bitmap data index), uploaded on first use. add is OpenCE's
 * alpha_multiply_add: source colour times source alpha, added to the frame. */
const pvr_poly_hdr_t *level_hud_texture(uint32_t tag, unsigned data_index, unsigned *width, unsigned *height) {
    int entry = find_entry(tag, (int)data_index);
    gpu_texture *t = texture_for(entry);   /* HUD: never capped */
    if (!t)
        return NULL;
    *width = entries[entry].w;
    *height = entries[entry].h;
    return &t->add;
}

/* HUD VRAM reserve. The HUD's sprite bitmaps (crosshair, ammo and grenade counts, backgrounds, icons) used to upload on first use, after the
 * world had filled VRAM; a failed upload is final (tried stays set), so the HUD silently lost whatever came last. Dreamcast adaptation of
 * resource lifecycle, not an OpenCE behaviour change: OpenCE draws every HUD bitmap it names. load_assets now uploads these entries
 * (about 0.8 MB: hud_game_each_texture skips the flat-pip meters) before any world texture, and trim_scene_textures keeps them. */
/* hud_keep: per bitmaps.pak entry, 1 = a HUD sprite draws it; allocated per entries array */

static void hud_keep_mark(uint32_t tag, unsigned data_index, void *user) {
    (void)user;
    /* hud_sprites.pak lists every ui\\ bitmap (export_hud_sprites.py wanted()), the menu screens of ui\\shell\\bitmaps included: loading, carnage
     * report, alert, xdemos, menu backgrounds, pause and help boxes, 634 KB on a10 of a 1.8 MB pool at 640x480 (VERBOSE TEX row, Performance, a10 bridge:
     * HUD 992 KB, the three largest residents all shell bitmaps). No in-game HUD element draws them (the Dreamcast pause menu and loading
     * screen are its own); one that ever did would still upload on first use (texture_for). */
    const char *name = asset_tag_name(tag);
    if (name && !strncmp(name, "ui\\shell\\", 9)) return;
    /* Nothing draws the scope screen effect or the motion sensor sweep either (docs/HUD.md: the PVR has no convolution, no sweep pass, no mask), yet
     * their bitmaps are in the sprite list: the pistol and sniper scope masks and the sweeper, 52 KB on a10 and about 308 KB on the maps with a sniper. */
    if (name && (strstr(name, "scope_mask") || strstr(name, "sweeper"))) return;
    int entry = find_entry(tag, (int)data_index);
    if (entry >= 0) hud_keep[entry] = 1;
}

static void hud_keep_build(void) {
    free(hud_keep);
    hud_keep = NULL;
    if (cinema_mode || !entry_count) return;   /* cutscenes draw no HUD */
    hud_game_ready();                          /* idempotent: the tag and sprite tables the list comes from */
    hud_keep = calloc(entry_count, 1);
    if (hud_keep) hud_game_each_texture(hud_keep_mark, NULL);
}

static void hud_keep_upload(void) {
    if (!hud_keep) return;
    unsigned wanted = 0, failed = 0;
    size_t before = pvr_mem_available();
    for (uint32_t i = 0; i < entry_count; i++) {
        if (!hud_keep[i]) continue;
        wanted++;
        if (textures[i].mem) continue;
        loading_show("Loading HUD texture", asset_tag_name(entries[i].tag) ? asset_tag_name(entries[i].tag) : "hud bitmap");
        textures[i].tried = 0;
        if (!texture_for(i)) failed++;
    }
    size_t after = pvr_mem_available();
    printf("HUD textures: %u wanted, %u failed, %lu KB taken, %lu KB VRAM free\n", wanted, failed,
           (unsigned long)((before > after ? before - after : 0) / 1024), (unsigned long)(after / 1024));
}

/* A HUD bitmap's pixel size without uploading it (the meters are flat pips, they need no texture). 0 when the bitmap is not in the pak. */
int level_hud_size(uint32_t tag, unsigned data_index, unsigned *width, unsigned *height) {
    int entry = find_entry(tag, (int)data_index);
    if (entry < 0)
        return 0;
    *width = entries[entry].w;
    *height = entries[entry].h;
    return 1;
}

/* Untextured additive header for the HUD meters (hud_game.c): vertex colour times vertex alpha, added to the frame. */
const pvr_poly_hdr_t *level_hud_flat(void) {
    static pvr_poly_hdr_t header;
    static int built;
    if (!built) {
        pvr_poly_cxt_t c;
        pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
        c.gen.culling = PVR_CULLING_NONE;
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
        c.blend.src = PVR_BLEND_SRCALPHA;
        c.blend.dst = PVR_BLEND_ONE;
        pvr_poly_compile(&header, &c);
        built = 1;
    }
    return &header;
}

static void make_space_additive(pvr_poly_hdr_t *header, int entry) {
    const pak_texture *e = &entries[entry];
    gpu_texture *t = &textures[entry];
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, pvr_format(e), e->side, TEX_H(e),
                     t->mem, PVR_FILTER_BILINEAR);
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.blend.src = PVR_BLEND_ONE;
    c.blend.dst = PVR_BLEND_ONE;
    c.txr.env = PVR_TXRENV_MODULATE;
    c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;
    pvr_poly_compile(header, &c);
}

static int load_models(const char *name);
static void load_sky_mesh(int sky, const char *name);
static void gsky_free(void);
static int gsky_uses(int entry);
static int sky_mesh_backdrop(void);
static int sky_mesh_detail(void);
static void load_cards(void);
static void resolve_card_requests(void);
static void preload_model_textures(int heroes_only);
static int cluster_at(const float p[3]);
static int16_t *leaf_clusters;
static uint32_t leaf_cluster_count;
static void reset_fx_headers(void);
static void trim_scene_textures(void);
static void lm_layer_load(const char *name);   /* per-pixel lightmap layer (src/lmlayer.h), defined with draw_chunk */
static void lm_layer_upload(void);
static void lm_layer_free(void);
static int preload_scene_model_data(unsigned scene, unsigned bsp);

static int actor_move_slot(void *user,int slot,float pos[3],const float delta[3]);   /* below, with actor_move */
static float ai_body_trace_actor(void *user,const gameplay_actor_t *actor,const float a[3],const float b[3]);
/* Free RAM now: the malloc arena's free blocks plus the heap that was never taken (sys_usage_now's number; amove_load declines the mover when this is short). */
static size_t sys_free_ram(void) {
    struct mallinfo mi=mallinfo();
    uintptr_t heap_end=(uintptr_t)mm_sbrk(0);
    size_t heap_top=_arch_mem_top-THD_KERNEL_STACK_SIZE;
    return mi.fordblks+(heap_end<heap_top?heap_top-heap_end:0);
}
static int load_assets(const char *name) {
    char path[96];
    snprintf(path, sizeof(path), "%s/bsp/%s.dcb", map_root(), name);
    loading_show("Loading level geometry",path);
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    bsp = memalign(32, (size_t)n);
    if (!bsp || !loading_read(f, 0, bsp, (size_t)n) || memcmp(bsp, "DCBS", 4) || *(uint32_t *)(bsp + 4) < 2 || *(uint32_t *)(bsp + 4) > 7) {
        fclose(f);
        return -1;
    }
    fclose(f);
    bsp_wound = *(uint32_t *)(bsp + 4) >= 3;
    bsp_strips = *(uint32_t *)(bsp + 4) >= 4;
    memcpy(counts, bsp + 8, sizeof(counts));
    memcpy(offsets, bsp + 64, sizeof(offsets));
    memcpy(start_pos, bsp + 92, sizeof(start_pos));
    materials = (bsp_material *)(bsp + offsets[0]);
    clusters = (bsp_cluster *)(bsp + offsets[1]);
    chunks = (bsp_chunk *)(bsp + offsets[2]);
    vertices = (bsp_vertex *)(bsp + offsets[3]);
    indices = (uint16_t *)(bsp + offsets[4]);
    portals = (bsp_portal *)(bsp + offsets[5]);
    portal_verts = (const float *)(bsp + offsets[6]);
    if (counts[1] > 256)
        return -1;
    free(portal_adj_items);
    portal_adj_items = NULL;
    memset(portal_adj_start, 0, sizeof(portal_adj_start));
    if (counts[5] && counts[5] < 0x8000u && (portal_adj_items = malloc(2 * (size_t)counts[5] * sizeof(uint16_t))))
        portal_adj_build(portals, sizeof(bsp_portal), counts[5], counts[1], portal_adj_start, portal_adj_items);
    {
        /* v5 detail layer blob: offset at byte 108, count (= materials) at 112, 40 bytes per material. Older files, or a blob that
         * does not fit, draw no detail. */
        uint32_t detail_off, detail_count;
        memcpy(&detail_off, bsp + 108, 4);
        memcpy(&detail_count, bsp + 112, 4);
        detail_layers = NULL;
        if (*(uint32_t *)(bsp + 4) >= 5 && detail_off && !(detail_off & 3) && detail_count == counts[0] &&
            detail_off <= (uint32_t)n && (uint32_t)n - detail_off >= detail_count * 2 * sizeof(bsp_detail_layer))
            detail_layers = (bsp_detail_layer *)(bsp + detail_off);
    }
    {
        /* v6 world reflection blob: offset @116, count (= materials) @120, 40 bytes each. */
        uint32_t env_off, env_count;
        memcpy(&env_off, bsp + 116, 4);
        memcpy(&env_count, bsp + 120, 4);
        world_env = NULL;
        if (*(uint32_t *)(bsp + 4) >= 6 && env_off && !(env_off & 3) && env_count == counts[0] &&
            env_off <= (uint32_t)n && (uint32_t)n - env_off >= env_count * sizeof(*world_env))
            world_env = (bsp_world_env *)(bsp + env_off);
    }
    bsp_texanim_load((uint32_t)n);   /* v7 texture animation table (texanim.h) */

    if (!pak) {
        loading_show("Loading texture index","bitmaps.pak");
        pak = fopen(map_file("bitmaps.pak"), "rb");
        uint32_t head[2];
        if (!pak || !read_at(pak, 0, head, 8) || memcmp(head, "DCBM", 4))
            return -1;
        entry_count = head[1];
        entry_epoch++;   /* find_entry's cache describes the old array */
        entries = malloc(entry_count * sizeof(pak_texture));
        textures = calloc(entry_count, sizeof(gpu_texture));
        if (!entries || !textures || !loading_read(pak, 8, entries, entry_count * sizeof(pak_texture)))
            return -1;
    }
    make_glass_header();

    material_texture = malloc(counts[0] * sizeof(int));
    if(!material_texture && counts[0]) return -1;
    for (uint32_t i = 0; i < counts[0]; i++) {
        material_texture[i] = materials[i].base == 0xFFFFFFFFu ? -1 : find_entry(materials[i].base, 0);
    }
    if (detail_layers && counts[0]) {
        material_detail_texture = malloc(counts[0] * sizeof(*material_detail_texture));
        if (!material_detail_texture) return -1;
        for (uint32_t i = 0; i < counts[0]; i++)
            for (int l = 0; l < 2; l++) {
                const bsp_detail_layer *d = &detail_layers[i * 2 + l];
                material_detail_texture[i][l] = d->tag == DETAIL_NONE || (d->func & DETAIL_LAYER_FUNC_MASK) > DETAIL_FUNC_MUL ? -1 :
                                                find_entry(d->tag & 0xFFFFu, (int)(d->tag >> 16));   /* bits 16..23: a derived entry of the tag (a water ripple, convert_bsp.py RIPPLE_DATA_INDEX) */
            }
    }
    if (world_env && counts[0]) {
        material_env_texture = malloc(counts[0] * sizeof(*material_env_texture));
        if (!material_env_texture) return -1;
        for (uint32_t i = 0; i < counts[0]; i++)
            material_env_texture[i] = !(world_env[i].flags & 1) || world_env[i].cube == DETAIL_NONE ? -1 : find_entry(world_env[i].cube, 0);
    }
    for (uint32_t c = 0; c < counts[1]; c++) {
        for (int k = 0; k < 3; k++) { cluster_lo[c][k] = 1e30f; cluster_hi[c][k] = -1e30f; }
    }
    for (uint32_t i = 0; i < counts[2]; i++) {
        if (chunks[i].vertex_count > max_chunk_vertices)
            max_chunk_vertices = chunks[i].vertex_count;
        if (chunks[i].cluster >= counts[1])
            continue;
        for (int k = 0; k < 3; k++) {
            if (chunks[i].lo[k] < cluster_lo[chunks[i].cluster][k]) cluster_lo[chunks[i].cluster][k] = chunks[i].lo[k];
            if (chunks[i].hi[k] > cluster_hi[chunks[i].cluster][k]) cluster_hi[chunks[i].cluster][k] = chunks[i].hi[k];
        }
    }
    snprintf(path, sizeof(path), "%s/bsp/%s.dcv", map_root(), name);
    {
        FILE *pf = fopen(path, "rb");
        uint32_t head[3];   /* 'DCPV' | count | words (convert_collision.py); reading 16 bytes here left every PVS unloaded */
        if (pf && fread(head, 4, 3, pf) == 3 && !memcmp(head, "DCPV", 4) && head[1] == counts[1] && head[1] <= 256 && head[2] == (head[1] + 31) / 32 &&
            (pvs = malloc((size_t)head[1] * head[2] * 4)) && fread(pvs, 4, (size_t)head[1] * head[2], pf) == (size_t)head[1] * head[2]) {
            pvs_count = head[1];
            pvs_words = head[2];
            uint32_t leaf_head[2];
            if (fread(leaf_head, 4, 2, pf) == 2 && !memcmp(leaf_head, "DCLF", 4) &&
                leaf_head[1] > 0 && leaf_head[1] <= 65536 &&
                (leaf_clusters = malloc((size_t)leaf_head[1] * 2)) &&
                fread(leaf_clusters, 2, leaf_head[1], pf) == leaf_head[1]) {
                leaf_cluster_count = leaf_head[1];
                for (uint32_t i = 0; i < leaf_cluster_count; i++)
                    if (leaf_clusters[i] < -1 || leaf_clusters[i] >= (int)counts[1]) {
                        leaf_cluster_count = 0;
                        break;
                    }
            }
            if (!leaf_cluster_count) { free(leaf_clusters); leaf_clusters = NULL; }
        } else {
            free(pvs);
            pvs = NULL;
        }
        if (pf) fclose(pf);
    }
    snprintf(path, sizeof(path), "%s/bsp/%s.dco", map_root(), name);
    {
        FILE *of = fopen(path, "rb");
        uint32_t head[2];
        /* DCO2: 'DCO2' | count u32 | count x 4 x u64 (256 clusters). DCOW (older files, clusters 0..63 only): 'DCOW' | count | count x u64;
         * loaded into the first two words, but a BSP with more than 64 clusters keeps the home cluster rule (its masks are cut short) */
        int ok = 0;
        if (of && fread(head, 4, 2, of) == 2 && head[1] == counts[2] && (chunk_owner = calloc(head[1] ? head[1] : 1, 32))) {
            if (!memcmp(head, "DCO2", 4)) ok = fread(chunk_owner, 32, head[1], of) == head[1];
            else if (!memcmp(head, "DCOW", 4) && counts[1] <= 64) {
                ok = 1;
                for (uint32_t i = 0; i < head[1] && ok; i++) ok = fread(chunk_owner[i], 8, 1, of) == 1;
            }
        }
        if (!ok) {
            free(chunk_owner);
            chunk_owner = NULL;
        }
        if (of) fclose(of);
    }
    snprintf(path, sizeof(path), "%s/bsp/%s.dcn", map_root(), name);
    {
        FILE *cf = fopen(path, "rb");
        uint32_t head[2];
        free(chunk_cone);
        chunk_cone = NULL;
        free(chunk_group_first); chunk_group_first = NULL;
        free(group_box); group_box = NULL;
        if (cf && fread(head, 4, 2, cf) == 2 && !memcmp(head, "DCNC", 4) && head[1] == counts[2] && head[1] && head[1] <= 0xFFFF &&
            (chunk_cone = malloc((size_t)head[1] * sizeof(*chunk_cone))) && fread(chunk_cone, sizeof(*chunk_cone), head[1], cf) != head[1]) {
            free(chunk_cone);
            chunk_cone = NULL;
        }
        if (cf) fclose(cf);
        /* the cell groups: consecutive chunks with one group number, their union box at the group's first chunk */
        if (chunk_cone && (chunk_group_first = malloc(counts[2] * sizeof(uint16_t))) && (group_box = malloc(counts[2] * sizeof(*group_box)))) {
            uint32_t first = 0;
            for (uint32_t i = 0; i < counts[2]; i++) {
                if (i == 0 || chunk_cone[i][9] != chunk_cone[i - 1][9]) {
                    first = i;
                    memcpy(group_box[i], chunks[i].lo, 12); memcpy(group_box[i] + 3, chunks[i].hi, 12);
                }
                chunk_group_first[i] = (uint16_t)first;
                for (int k = 0; k < 3; k++) {
                    if (chunks[i].lo[k] < group_box[first][k]) group_box[first][k] = chunks[i].lo[k];
                    if (chunks[i].hi[k] > group_box[first][3 + k]) group_box[first][3 + k] = chunks[i].hi[k];
                }
            }
        } else {
            free(chunk_group_first); chunk_group_first = NULL;
            free(group_box); group_box = NULL;
        }
    }
    lm_layer_load(name);   /* bsp/<name>.dlu: the per-pixel lightmap layer's uv (a10_space), optional */
    snprintf(path, sizeof(path), "%s/bsp/%s.dcc", map_root(), name);
    loading_show("Loading collision",path);
    coll_load(path);   /* optional: without it walk mode falls back to the render triangles for floors */
    gameplay_set_move_actor(actor_move_slot);ai_set_body_trace_actor(ai_body_trace_actor);   /* the walking actors on OpenCE's mover when this BSP has one (actor_move_slot falls back to actor_move) */
    vehicle_combat_register();   /* CE fidelity F: hull hits, vehicle damage, the AI pilots of the fighters */
    snprintf(path, sizeof(path), "%s/bsp/%s.dcl", map_root(), name);
    objlight_load(&light_grid, path);   /* optional: without it objects get default_object_lighting (the Chief visor reflection tint 0.5, 1, 1, 1) */
    snprintf(path, sizeof(path), "%s/bsp/%s.dyl", map_root(), name);
    dynlight_load(&dyn_set, path);   /* optional: without it no dynamic lights, and every sotr / schi is drawn unlit */
    att_load(name);   /* bsp/<name>.att, optional: without it no attachment emitters (steam, fire, smoke) */
    if (!asset_tag_count()) asset_tagindex_open(map_file("tagindex.bin"));
    resolve_fx_sheets();
    if (!map_data()->loaded && map_data_load() == 0 && map_data()->hud_sounds[0] != WPN_NONE)
        hud_sound_set_tags(map_data()->hud_sounds);   /* this map's warning sounds (map.bin) */
    map_far = map_data()->loaded && map_data()->far_clip > 0.0f ? map_data()->far_clip : 90.0f;
    far_gameplay = map_far * draw_scale;
    /* weapon, grenade, actor variant and pickup tables (tools/assets/export_weapons.py); without the file the built-in a10
     * pistol and rifle stand in. Before load_models: the first-person models are found by weapons.bin's tags. */
    if (!weapon_defs_loaded() && weapon_defs_load_file(map_file("weapons.bin")) < 0) {
        /* v4 carries the difficulty, damage and collision-body tables the combat chain reads (gameplay.c); without it every actor
         * would fight on the legacy numbers (the Normal-feels-like-Legendary bug), so a campaign refuses to start. The test maps
         * keep the built-in pistol and rifle. */
        printf("weapons.bin missing or not v4 (restage assets): %s\n", campaign_mode ? "campaign refused" : "built-in pistol and rifle only");
        if (campaign_mode) {
            snprintf(campaign_error, sizeof(campaign_error), "weapons.bin missing or outdated: restage the assets");
            return -1;
        }
    }
    bind_projectile_tables();
    if (load_models(name) < 0)
        return -1;
    dyn_bind();   /* the dynamic lights' placements and creation poses (the static placements exist now) */
    att_bind();   /* the attachment emitters' owner placements (the static placements exist now) */
    if (cinema_mode && preload_scene_model_data(stats_scene, (unsigned)loading_bsp) < 0) return -1;
    sky_available = 0;
    space_exterior = !strcmp(name, "a10_space");
    for (uint32_t c = 0; c < counts[1]; c++)
        if (clusters[c].sky >= 0) sky_available = 1;
    hud_keep_build();   /* before the trim, which keeps these, and before any world texture takes the VRAM */
    prof_upload_fails = upload_fail_logged = 0;   /* UPFAIL counts this load */
    fit_levels = fit_saved = 0;
    trim_scene_textures();
    space_engine_shader = UINT32_MAX;
    space_engine_ready = 0;
    if (!strcmp(name, "a10_space")) {
        for (uint32_t i = 0; i < counts[0]; i++) {
            const char *shader = asset_tag_name(materials[i].shader);
            if (shader && !strcmp(shader, "scenery\\vehicles\\poa\\shaders\\poa engine exhaust")) {
                space_engine_shader = materials[i].shader;
                break;
            }
        }
    }
    loading_textures = 1;
    hud_keep_upload();   /* the HUD first: whatever VRAM is short comes out of the world, not the crosshair and counters */
    for (uint32_t i = 0; i < counts[0]; i++) {
        int entry = material_texture[i];
        if (entry < 0 || textures[entry].tried) continue;
        char fallback[32];
        const char *name = asset_tag_name(entries[entry].tag);
        if (!name) {
            snprintf(fallback, sizeof(fallback), "texture tag %lu", (unsigned long)entries[entry].tag);
            name = fallback;
        }
        loading_show("Loading level texture", name);
        texture_land(entry);
        textures[entry].shrink_ok = 1;
    }
    for (uint32_t i = 0; material_detail_texture && i < counts[0]; i++)   /* detail layers: uploaded now, not when first seen */
        for (int l = 0; l < 2; l++) {
            const int bump = (detail_layers[i * 2 + l].func & DETAIL_LAYER_BUMP) != 0;
            if ((bump ? bump_far : detail_far) <= 0.0f) continue;
            int entry = material_detail_texture[i][l];
            if (entry < 0 || textures[entry].tried) continue;
            const char *name = asset_tag_name(entries[entry].tag);
            loading_show("Loading detail texture", name ? name : "detail map");
            texture_for(entry);
        }
    lm_layer_upload();   /* the lightmap pages, only when OBJECT DETAIL draws the layer */
    for (uint32_t i = 0; material_env_texture && i < counts[0]; i++) {
        int entry = material_env_texture[i];
        if (entry < 0) continue;
        if (env_refl == VIDEO_REFL_BASIC || env_refl == VIDEO_REFL_MEDIUM ||
            (env_refl != VIDEO_REFL_FULL && (world_env[i].flags & GLASS_ROW))) {   /* the matcap's colour reads a 2 KB RAM copy, no sphere map VRAM (a later FULL uploads lazily); glass has its matcap at OFF too */
            env_probe_for(entry);
            continue;
        }
        if (env_refl != VIDEO_REFL_FULL || textures[entry].tried) continue;
        const char *name = asset_tag_name(entries[entry].tag);
        loading_show("Loading reflection map", name ? name : "reflection map");
        texture_for(entry);
    }
    if (space_engine_shader != UINT32_MAX) {
        for (uint32_t i = 0; i < counts[0]; i++) {
            if (materials[i].shader != space_engine_shader) continue;
            int entry = material_texture[i];
            gpu_texture *t = texture_for(entry);
            if (t) {
                const pak_texture *e = &entries[entry];
                pvr_poly_cxt_t c;
                pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, pvr_format(e), e->side, TEX_H(e),
                                 t->mem, PVR_FILTER_BILINEAR);
                c.gen.culling = PVR_CULLING_NONE;
                c.depth.write = PVR_DEPTHWRITE_DISABLE;
                c.blend.src = PVR_BLEND_SRCALPHA;
                c.blend.dst = PVR_BLEND_ONE;
                c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;
                pvr_poly_compile(&space_engine_header, &c);
                space_engine_ready = 1;
            }
            break;
        }
    }
    /* Both interior window clusters and exterior shots reference scenario skies. */
    space_stars = space_galaxy = space_nebula = -1;
    space_threshold = space_basis = -1;
    if (sky_available && map_current() == MAP_A10) {   /* a10's space backdrop: its own tag numbers */
        loading_show("Loading space backdrop", "sky\\sky_x10\\sky_x10");
        load_sky_mesh(0, "sky\\space\\space");
        load_sky_mesh(1, "sky\\sky_x10\\sky_x10");
        space_stars = find_entry(5, 0);   /* sky\space\bitmaps\stars */
        space_threshold = find_entry(7, 0); /* sky\planets\threshold space */
        space_basis = find_entry(9, 0);     /* sky\planets\basis space */
        space_galaxy = find_entry(11, 0); /* sky\sky_x10\bitmaps\galaxy */
        space_nebula = space_exterior ? find_entry(17, 0) : -1; /* sky\sky_x10\bitmaps\space */
        if (space_nebula >= 0) {
            loading_show("Loading space backdrop", "sky\\sky_x10\\bitmaps\\space");
            if (!texture_for(space_nebula)) space_nebula = -1;
        }
        if (space_stars >= 0) {
            loading_show("Loading space backdrop", "sky\\space\\bitmaps\\stars");
            if (texture_for(space_stars)) make_space_additive(&space_stars_header, space_stars);
            else space_stars = -1;
        }
        if (space_galaxy >= 0) {
            loading_show("Loading space backdrop", "sky\\sky_x10\\bitmaps\\galaxy");
            if (texture_for(space_galaxy)) make_space_additive(&space_galaxy_header, space_galaxy);
            else space_galaxy = -1;
        }
        if (space_threshold >= 0) {
            loading_show("Loading space planet", "sky\\planets\\threshold space");
            if (!texture_for(space_threshold)) space_threshold = -1;
        }
        if (space_basis >= 0) {
            loading_show("Loading space planet", "sky\\planets\\basis space");
            if (!texture_for(space_basis)) space_basis = -1;
        }
    }
    if (!cinema_mode) {
        preload_model_textures(0);   /* before the cards take VRAM: these would otherwise upload when first seen */
        load_cards();
        resolve_card_requests();
    }
    if (!cinema_mode) fit_room(FIT_SLACK);   /* weapons and effects picked up or fired later upload lazily, mid-game, and nothing may free then */
    loading_textures = 0;

    if (max_part_vertices > max_chunk_vertices)
        max_chunk_vertices = max_part_vertices;
    xf = memalign(32, (size_t)max_chunk_vertices * XF_STRIDE * sizeof(float));   /* 32 B records: one per cache line */
    xf_out = malloc(max_chunk_vertices);
    xf_argb = memalign(32, (size_t)max_chunk_vertices * sizeof(uint32_t));
    xf_scr = memalign(32, (size_t)max_chunk_vertices * 4 * sizeof(float));
    chunk_order = malloc((counts[2] + 1) * sizeof(chunk_key_t));
    if(xf && xf_out && xf_argb && xf_scr && chunk_order && coll_loaded() && !cinema_mode) {   /* the OpenCE biped mover's collision features (bsp/<name>.dcm), the gameplay actors' and the player's mover; a cutscene moves neither. LAST of the loads: when the heap is short it is the mover that is declined (amove_load checks the free heap), never a model, animation or texture. Missing or refused: amove_load says why and the old mover runs */
        amove_set_heap_probe(sys_free_ram);
        snprintf(path, sizeof(path), "%s/bsp/%s.dcm", map_root(), name);   /* DC (RAM, docs/PERF_NOTES.md): ~0.3-0.5 MB per BSP, the player walks in every one of them (it used to load only where a walking unit is placed); a short heap declines it and the old mover runs */
        if(objcoll_part_count() && !objcoll_features_loaded()) printf("OpenCE mover off: %s has scenery collision but no usable objfeat.pak (rebuild with tools/assets/convert_object_collision.py) - old mover\n",path);   /* the props are features of the mover (stage 6): without them it would walk through every rock */
        else amove_load(path);
    }
    if(xf && xf_out && xf_argb && xf_scr && chunk_order && campaign_mode) sample_resource_peaks();
    return xf && xf_out && xf_argb && xf_scr && chunk_order ? 0 : -1;
}

static void unload_models(void);
/* M4 (defined with the actor animation code): empties the corpse pool and the deferred weapon drops and resyncs the animator clock;
 * drops != 0 spawns the deferred drops first (the BSP unloads), 0 discards them (the game state reverts). */
static void actor_death_reset(int drops);

static void unload_bsp(void) {
    lm_layer_free();
    free(bump_basis); bump_basis = NULL;
    free(detail_pool); free(detail_pool_slot); free(detail_pool_stamp); detail_pool = NULL; detail_pool_slot = NULL; detail_pool_stamp = NULL; detail_pool_used = 0;
    reset_fx_headers();
    objlight_free(&light_grid);
    dynlight_free(&dyn_set);
    att_free();
    dyn_frame.count = 0;
    dyn_obj.count = 0;
    amove_unload();   /* borrows the collision tables: before coll_free */
    coll_free();
    coll_set_extra(NULL);   /* scenery instances belong to this BSP's placements (load_models builds them) */
    objcoll_clear();
    bsp_texanim_free();
    free(bsp); free(material_texture); free(xf); free(xf_out); free(xf_argb); free(xf_scr); free(chunk_order);
    free(pvs); free(chunk_owner); free(chunk_cone); free(material_detail_texture); free(material_env_texture); free(portal_adj_items);
    free(material_si); free(material_si_tex); material_si = NULL; material_si_tex = NULL;
    matcap_cap = 1e30f;   /* the matcap pass's budget reach belongs to this BSP's chunks */
    free(portal_door); portal_door = NULL; portal_door_count = portal_door_covered = portal_door_skips = 0;   /* its portal indices belong to this BSP */
    free(chunk_gate); free(group_gate); free(placement_gate); free(door_drawn);
    chunk_gate = group_gate = placement_gate = NULL; door_drawn = NULL; placement_gate_count = 0; door_gate_seen = 0;
    chunk_cone = NULL; free(chunk_group_first); chunk_group_first = NULL; free(group_box); group_box = NULL;
    portal_adj_items = NULL; memset(portal_adj_start, 0, sizeof(portal_adj_start));
    free(leaf_clusters); leaf_clusters = NULL; leaf_cluster_count = 0;
    bsp = NULL; material_texture = NULL; xf = NULL; xf_out = NULL; xf_argb = NULL; xf_scr = NULL;
    material_detail_texture = NULL; material_env_texture = NULL; detail_layers = NULL; world_env = NULL;
    chunk_order = NULL; chunk_order_count = 0;
    pvs = NULL; pvs_count = pvs_words = 0; chunk_owner = NULL;
    max_chunk_vertices = 0;
    sky_available = 0; sky_index = -1;
    gsky_free();   /* its texture headers point into the textures this unload frees */
    sky_mesh_ready[0] = sky_mesh_ready[1] = 0;
    space_stars = space_galaxy = space_nebula = -1;
    space_threshold = space_basis = -1;
    space_engine_shader = UINT32_MAX;
    space_engine_ready = 0;
}

static void unload_assets(void) {
    unload_bsp();
    unload_models();
    if (textures)
        for (uint32_t i = 0; i < entry_count; i++)
            if (textures[i].mem) pvr_mem_free(textures[i].mem);
    if (pak) fclose(pak);
    free(entries); free(textures); free(hud_keep);
    hud_keep = NULL; entries = NULL; textures = NULL; pak = NULL; entry_count = 0; entry_epoch++;
    max_part_vertices = 0;
}

/* Halo-64/OpenCE: collision BSP leaf -> authored structure leaf cluster.
 * Legacy assets without DCLF retain the old bounding-box approximation. */
static int cluster_at(const float p[3]) {
    if (leaf_clusters) {
        int leaf = coll_point_leaf(p);
        return leaf >= 0 && (uint32_t)leaf < leaf_cluster_count ? leaf_clusters[leaf] : -1;
    }
    int home = -1;
    float best = 1e30f;
    for (uint32_t c = 0; c < counts[1]; c++) {
        int inside = 1;
        float vol = 1;
        for (int k = 0; k < 3; k++) {
            if (p[k] < cluster_lo[c][k] || p[k] > cluster_hi[c][k]) { inside = 0; break; }
            vol *= cluster_hi[c][k] - cluster_lo[c][k] + 0.01f;
        }
        if (inside && vol < best) { best = vol; home = (int)c; }
    }
    return home;
}

/* Screen rectangle (view units) of view-space points; 0 when one is in front of the near plane (the eye is at or in the opening:
 * no narrowing, as Xbox Halo keeps the whole region for a portal it cannot project). */
static int screen_rect(const float (*q)[3], int n, float r[4]) {
    float project_x = focal * xsq * (1.0f / 320.0f), project_y = focal * (1.0f / 240.0f);
    r[0] = r[1] = 1e30f; r[2] = r[3] = -1e30f;
    for (int i = 0; i < n; i++) {
        if (q[i][2] < near_z)
            return 0;
        float iz = shz_invf_fsrra(q[i][2]), x = q[i][0] * iz * project_x, y = q[i][1] * iz * project_y;
        if (x < r[0]) r[0] = x;
        if (y < r[1]) r[1] = y;
        if (x > r[2]) r[2] = x;
        if (y > r[3]) r[3] = y;
    }
    return 1;
}

static void portal_walk(int ci, const float r[4], int depth, const uint8_t *pvs_set) {
    if (portal_incomplete)
        return;
    float *cr = cluster_rect[ci];
    if (has_rect[ci] && cr[0] <= r[0] && cr[1] <= r[1] && cr[2] >= r[2] && cr[3] >= r[3])
        return;   /* already seen through at least this much */
    if (!has_rect[ci]) {
        memcpy(cr, r, sizeof(float) * 4);
        has_rect[ci] = 1;
    } else {
        if (r[0] < cr[0]) cr[0] = r[0];
        if (r[1] < cr[1]) cr[1] = r[1];
        if (r[2] > cr[2]) cr[2] = r[2];
        if (r[3] > cr[3]) cr[3] = r[3];
    }
    if (depth >= PORTAL_DEPTH || ++portal_walks > PORTAL_WALK_MAX) {
        portal_incomplete = 1;
        return;
    }
    shz_xmtrx_load_3x4(&view_mat);   /* once per visit: nothing below (this walk, screen_rect) touches XMTRX with another matrix */
    for (uint32_t li = portal_adj_start[ci]; li < portal_adj_start[ci + 1]; li++) {   /* this cluster's portals, ascending: the scan's order */
        const bsp_portal *pt = &portals[portal_adj_items[li]];
        int other = pt->front == ci ? pt->back : pt->front;
        if (other < 0 || other >= (int)counts[1] || !pvs_set[other] || pt->vert_count < 3 || pt->first_vert + pt->vert_count > counts[6])
            continue;
        float q[16][3], pr[4], nr[4];
        int n = pt->vert_count > 16 ? 16 : (int)pt->vert_count;
        for (int k = 0; k < n; k++) {
            const float *v = &portal_verts[(pt->first_vert + k) * 3];
            shz_vec3_t t = shz_xmtrx_transform_point3(shz_vec3_init(v[0], v[1], v[2]));
            q[k][0] = t.x; q[k][1] = t.y; q[k][2] = t.z;
        }
        /* A wholly rearward portal cannot reveal a forward-facing pixel.
         * Straddling the eye/near plane stays conservative. */
        if (pt->vert_count <= 16) {
            int behind = 1;
            for (int k = 0; k < n; k++)
                if (q[k][2] >= 0.0f) { behind = 0; break; }
            if (behind) continue;
        }
        if (pt->vert_count > 16 || !screen_rect((const float (*)[3])q, n, pr)) {
            memcpy(nr, r, sizeof(nr));
        } else {
            nr[0] = pr[0] > r[0] ? pr[0] : r[0];
            nr[1] = pr[1] > r[1] ? pr[1] : r[1];
            nr[2] = pr[2] < r[2] ? pr[2] : r[2];
            nr[3] = pr[3] < r[3] ? pr[3] : r[3];
            if (nr[0] >= nr[2] || nr[1] >= nr[3])
                continue;
        }
        if (door_gates_portal(portal_adj_items[li])) continue;   /* a shut opaque door covers it: nothing behind it can be seen (portal_door.h; OpenCE floods) */
        portal_walk(other, nr, depth + 1, pvs_set);
    }
}

static void compute_visibility(void) {
    memset(visible, 0, sizeof(visible));
    door_gate_frame();
    int inside_any = 0, home = -1;
    float best = 1e30f;
    if (leaf_clusters) {
        home = cluster_at(cam);
        inside_any = home >= 0;
        if (inside_any && pvs && (uint32_t)home < pvs_count) {
            visible[home] = 1;
            for (uint32_t o = 0; o < pvs_count; o++)
                if (pvs[home * pvs_words + (o >> 5)] >> (o & 31) & 1)
                    visible[o] = 1;
        }
    }
    for (uint32_t c = 0; !leaf_clusters && c < counts[1]; c++) {   /* Legacy assets only: conservative overlapping boxes. */
        int inside = 1;
        float vol = 1;
        for (int k = 0; k < 3; k++) {
            if (cam[k] < cluster_lo[c][k] - 0.02f || cam[k] > cluster_hi[c][k] + 0.02f) { inside = 0; break; }
            vol *= cluster_hi[c][k] - cluster_lo[c][k] + 0.01f;
        }
        if (!inside)
            continue;
        inside_any = 1;
        if (vol < best) { best = vol; home = (int)c; }
        if (pvs && c < pvs_count) {
            visible[c] = 1;
            for (uint32_t o = 0; o < pvs_count; o++)
                if (pvs[c * pvs_words + (o >> 5)] >> (o & 31) & 1)
                    visible[o] = 1;
        }
    }
    if (!inside_any) {   /* outside the level (fly mode): all of it */
        for (uint32_t c = 0; c < counts[1]; c++) visible[c] = 1;
    } else if (!pvs) {   /* no visibility data on the disc: the old guess, the home cluster and what its portals reach in three hops */
        visible[home] = 1;
        for (int hop = 0; hop < 3; hop++) {
            uint8_t next[256];
            memcpy(next, visible, sizeof(next));
            for (uint32_t p = 0; p < counts[5]; p++) {
                int a = portals[p].front, b = portals[p].back;
                if (a < 0 || b < 0 || a >= 256 || b >= 256)
                    continue;
                if (visible[a]) next[b] = 1;
                if (visible[b]) next[a] = 1;
            }
            memcpy(visible, next, sizeof(visible));
        }
    }
    vis_home_f = home;
    vis_pvs_f = 0;
    for (uint32_t c = 0; c < counts[1] && c < 256; c++) vis_pvs_f += visible[c];
    /* narrow the PVS (from anywhere in the cluster) to what the portals let through from here and this way */
    portal_rects_on = portal_cull && pvs && inside_any && counts[5] && counts[6] && portal_adj_items;
    if (portal_rects_on) {
        static const float screen[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
        uint8_t pvs_set[256];
        memcpy(pvs_set, visible, sizeof(pvs_set));
        memset(vis_pvs_bits, 0, sizeof(vis_pvs_bits));
        for (uint32_t c = 0; c < counts[1] && c < 256; c++)
            if (pvs_set[c]) vis_pvs_bits[c >> 5] |= 1u << (c & 31);
        memset(has_rect, 0, sizeof(has_rect));
        portal_walks = 0;
        portal_incomplete = 0;
        if (leaf_clusters)
            portal_walk(home, screen, 0, pvs_set);
        for (uint32_t c = 0; !leaf_clusters && c < counts[1]; c++) {
            int inside = 1;
            for (int k = 0; k < 3 && inside; k++)
                inside = cam[k] >= cluster_lo[c][k] - 0.02f && cam[k] <= cluster_hi[c][k] + 0.02f;
            if (inside)
                portal_walk((int)c, screen, 0, pvs_set);
        }
        if (portal_incomplete) {
            prof_portal_overruns++;
            /* Keep the original PVS and disable rectangle rejection this frame.
             * A traversal budget is not evidence that unexplored rooms are hidden. */
            portal_rects_on = 0;
        } else {
            memcpy(visible, has_rect, sizeof(visible));
        }
    }
    memset(vis_bits, 0, sizeof(vis_bits));
    vis_portal_f = 0;
    for (uint32_t c = 0; c < counts[1] && c < 256; c++)
        if (visible[c]) {
            vis_bits[c >> 5] |= 1u << (c & 31);
            vis_portal_f++;
        }
}

static int chunk_in_view(const bsp_chunk *c, uint32_t index, int leak) {
    /* View-space bounds of the AABB corners against near/far and the four side planes. */
    int out[6] = { 0 };
    float lx = frustum_x, ly = frustum_y;
    float q[8][3];
    shz_xmtrx_load_3x4(&view_mat);
    for (int i = 0; i < 8; i++) {
        shz_vec3_t v = shz_xmtrx_transform_point3(shz_vec3_init(i & 1 ? c->hi[0] : c->lo[0], i & 2 ? c->hi[1] : c->lo[1], i & 4 ? c->hi[2] : c->lo[2]));
        q[i][0] = v.x; q[i][1] = v.y; q[i][2] = v.z;
        float limit_x = v.z * lx, limit_y = v.z * ly;
        out[0] += v.z < near_z; out[1] += v.z > FAR_Z;
        out[2] += v.x < -limit_x; out[3] += v.x > limit_x;
        out[4] += v.y < -limit_y; out[5] += v.y > limit_y;
    }
    for (int k = 0; k < 6; k++)
        if (out[k] == 8)
            return 0;
    float r[4];
    if (!portal_rects_on || leak)   /* leak: seen directly past a gated portal (portal_door.h), no portal rectangle applies */
        return 1;
    if (!screen_rect((const float (*)[3])q, 8, r)) {
        prof_rect_bypassed++;
        return 1;   /* the box reaches the eye: drawn (it is next to the camera, so mostly in view; a tighter rectangle would need the
                     * rays through the sliver nearer than near_z, which fill the whole screen) */
    }
    uint32_t single[8] = { 0 };
    const uint32_t *own = chunk_owner ? chunk_owner[index] : single;
    if (!chunk_owner) single[c->cluster >> 5] = 1u << (c->cluster & 31);
    for (int w = 0; w < 8; w++)
        for (uint32_t bits = own[w]; bits; bits &= bits - 1) {   /* the owner clusters, lowest bit first */
            uint32_t k = (uint32_t)w * 32 + (uint32_t)__builtin_ctz(bits);
            if (k >= counts[1] || !has_rect[k])
                continue;
            const float *cr = cluster_rect[k];
            if (r[0] < cr[2] && r[2] > cr[0] && r[1] < cr[3] && r[3] > cr[1])
                return 1;
        }
    prof_rect_rejected++;
    return 0;
}

/* Detail layer fade (draw_detail, detail_fade.h): detail_offset_n is the current layer's neutral value while draw_detail runs
 * (0.5 for 2ab, 1.0 for ab) and 0 otherwise; emit and strip_put then write oargb = n (1 - colour). detail_fade_p maps eye
 * distance to the fade, set from detail_far each frame. */
static float detail_offset_n;
static detail_fade_t detail_fade_p;
static uint32_t bump_parameters;   /* zero outside native bump draws; constant even across near-plane clipping */

/* alpha is draw_alpha << 24, hoisted by the caller. */
static inline __attribute__((always_inline)) uint32_t pack_rgb(uint32_t alpha, float r, float g, float b) {
    r = r > 1 ? 1 : r; g = g > 1 ? 1 : g; b = b > 1 ? 1 : b;
    return alpha | ((uint32_t)(r * 255.0f) << 16) | ((uint32_t)(g * 255.0f) << 8) | (uint32_t)(b * 255.0f);
}

static inline __attribute__((always_inline)) uint32_t pack_color(const float *v) {
    if (bump_parameters) {
        float fade = 1.0f - v[5];
        return pack_rgb(0xff000000u, fade, fade, fade);
    }
    return pack_rgb((uint32_t)draw_alpha << 24, v[5], v[6], v[7]);
}

/* view -> screen: x = scr_cx + vx / vz * scr_sx, y = scr_cy - vy / vz * scr_sy. Set once per frame (render_world) from focal, xsq and
 * rscale / rscale_x, which only change between frames; the per-vertex products were recomputed on every vertex. */
static float scr_cx, scr_cy, scr_sx, scr_sy;
static void screen_consts(void) {
    scr_cx = 320.0f * rscale_x;
    scr_cy = 240.0f * rscale;
    scr_sx = focal * xsq * rscale_x;
    scr_sy = focal * rscale;
}

/* Direct rendering: write the vertex into the store queue pair and flush it to the TA. Replaces pvr_prim per vertex (an out-of-line call
 * with KOS debug checks and a staged sq_fast_cpy). Safe in this KOS: pvr_list_begin sq_locks the TA input for a non-DMA list
 * (pvr_scene.c:198) and pvr_prim itself writes through the same store queues, so the two interleave (headers still use pvr_prim). */
static inline __attribute__((always_inline)) void ta_vertex(const pvr_vertex_t *v) {
    pvr_vertex_t *d = pvr_dr_target();
    d->flags = v->flags; d->x = v->x; d->y = v->y; d->z = v->z;
    d->u = v->u; d->v = v->v; d->argb = v->argb; d->oargb = v->oargb;
    pvr_dr_commit(d);
}

static void emit(const float *a, const float *b, const float *c) {
    const float *v[3] = { a, b, c };
    for (int i = 0; i < 3; i++) {
        float inv = shz_invf_fsrra(v[i][2]);   /* fsrra: 1/sqrt(z^2) */
        pvr_vertex_t *out = pvr_dr_target();
        out->flags = i == 2 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        out->argb = pack_color(v[i]);
        out->oargb = bump_parameters ? bump_parameters : detail_offset_n > 0.0f ? detail_fade_offset(v[i][5], detail_offset_n) : 0;
        out->x = scr_cx + v[i][0] * inv * scr_sx;
        out->y = scr_cy - v[i][1] * inv * scr_sy;
        out->z = inv;
        out->u = v[i][3];
        out->v = v[i][4];
        pvr_dr_commit(out);
    }
    verts_left = verts_left > 3 ? verts_left - 3 : 0;
    frame_vertices += 3;
    frame_triangles++;
}

/* Model strips (PERF_NOTES 2026-10-19, PERF_PLAN phase 10 without a format change): draw_part sends a triangle that shares an edge with
 * the last two vertices sent as ONE more vertex of the running PVR strip instead of three. The model headers do no PVR culling (the CPU
 * culls back faces), so a strip's alternating winding does not matter. The parts keep the source's strip order (convert_models.py turns
 * Halo's strips into lists in order), so most triangles chain. A vertex is held back until the next is known so the strip's last one can
 * carry the end-of-strip flag, as strip_put does for the world. */
static uint32_t mstrip_pending;
static int mstrip_open;

/* Cortana's code rain (docs/CAMPAIGN_PRESENTATION.md): Halo's shader slides two stream maps over her additive body (a10 cortana_body: particle_stream
 * x5 every 3 s and x4 every 7 s; Halo 2 plasma_alpha the same with trace_a / trace_b) and the retail shader does it per pixel in its combiner. The PVR
 * has no UV transform, so the second pass is the same strips with the UVs scaled and slid: draw_part records the vertex order it sent (rain_seq) and
 * rain_replay sends it again under the tile's header. Vertices are NOT transformed again (xf / xf_scr / xf_argb are still this part's): the cost is
 * the strip walk, about a vertex write per vertex, and the PVR does the texturing (one more additive layer on her pixels). One stream, not two.
 * A triangle the base pass sent through clip_emit (a corner at the near plane or past the guard band) is not recorded: it shows no rain. */
#define RAIN_SEQ_MAX 6144
#define RAIN_BREAK 0xFFFFu
#define RAIN_TILE 5.0f          /* uv repeats over her texture (a10 cortana_body map 3, Halo 2 trace_a) */
#define RAIN_PERIOD 3.0f        /* seconds for one slide (the same) */
static const pvr_poly_hdr_t *rain_hdr;   /* set by draw_regions around one draw_part: the tile's header (add_full), NULL no rain */
static float rain_phase;                  /* v offset of this frame, 0..1 */
static uint16_t rain_seq[RAIN_SEQ_MAX];

static inline void mstrip_send(uint32_t i, uint32_t flags) {
    const float *s = &xf_scr[i * 4], *o = &xf[i * XF_STRIDE];
    pvr_vertex_t *out = pvr_dr_target();
    out->flags = flags;
    out->argb = xf_argb[i];
    out->oargb = 0;
    out->x = s[0]; out->y = s[1]; out->z = s[2];
    out->u = o[3]; out->v = o[4];
    pvr_dr_commit(out);
}

static inline void mstrip_close(void) {
    if (mstrip_open) {
        mstrip_send(mstrip_pending, PVR_CMD_VERTEX_EOL);
        mstrip_open = 0;
    }
}

static inline void mstrip_put(uint32_t i) {
    if (mstrip_open)
        mstrip_send(mstrip_pending, PVR_CMD_VERTEX);
    mstrip_pending = i;
    mstrip_open = 1;
    verts_left = verts_left > 1 ? verts_left - 1 : 0;
    frame_vertices++;
}

/* Clip a convex polygon (view space vertices, XF_STRIDE floats each) against one side plane of a widened frustum: keeps the part with
 * k*z - sgn*v[axis] >= 0. Attributes interpolate linearly in view space, which is exact for perspective. */
static int clip_side(float in[][XF_STRIDE], int n, float out[][XF_STRIDE], int axis, float sgn, float k) {
    int m = 0;
    const float *last = in[n - 1];
    float dl = k * last[2] - sgn * last[axis];
    for (int j = 0; j < n; j++) {
        const float *cur = in[j];
        float dc = k * cur[2] - sgn * cur[axis];
        if ((dl >= 0) != (dc >= 0)) {
            float t = dl * shz_invf(dl - dc);
            for (int c = 0; c < XF_STRIDE; c++)
                out[m][c] = last[c] + (cur[c] - last[c]) * t;
            m++;
        }
        if (dc >= 0)
            memcpy(out[m++], cur, XF_STRIDE * sizeof(float));
        last = cur;
        dl = dc;
    }
    return m;
}

/* Near plane clip, then a guard band: a vertex far outside the screen has coordinates the PVR cannot take (a wall beside the
 * camera at the near plane lands thousands of pixels away and the triangle draws wrong), so anything beyond GUARD times the view
 * is cut at those planes too. */
#define GUARD 2.0f
static void clip_emit(const float *p0, const float *p1, const float *p2) {
    prof_clip_emit++;
    const float *in[3] = { p0, p1, p2 };
    float poly[8][XF_STRIDE], tmp[8][XF_STRIDE];
    int count = 0;
    const float *last = in[2];
    for (int j = 0; j < 3; j++) {
        const float *cur = in[j];
        int last_in = last[2] >= near_z, cur_in = cur[2] >= near_z;
        if (last_in != cur_in) {
            float t = (near_z - last[2]) * shz_invf(cur[2] - last[2]);
            for (int k = 0; k < XF_STRIDE; k++)
                poly[count][k] = last[k] + (cur[k] - last[k]) * t;
            poly[count][2] = near_z;
            count++;
        }
        if (cur_in)
            memcpy(poly[count++], cur, XF_STRIDE * sizeof(float));
        last = cur;
    }
    if (count < 3)
        return;
    float kx = GUARD * frustum_x, ky = GUARD * frustum_y;
    int inside = 1;
    for (int i = 0; i < count; i++) {
        float z = poly[i][2];
        if (fabsf(poly[i][0]) > kx * z || fabsf(poly[i][1]) > ky * z)
            inside = 0;
    }
    if (!inside) {
        count = clip_side(poly, count, tmp, 0, 1.0f, kx);
        if (count >= 3) count = clip_side(tmp, count, poly, 0, -1.0f, kx);
        if (count >= 3) count = clip_side(poly, count, tmp, 1, 1.0f, ky);
        if (count >= 3) count = clip_side(tmp, count, poly, 1, -1.0f, ky);
        if (count < 3)
            return;
    }
    for (int i = 1; i + 1 < count; i++)
        emit(poly[0], poly[i], poly[i + 1]);
}

/* Cohen-Sutherland outcode of a view-space vertex against the six planes of the view (near, far, left, right, bottom, top). A triangle
 * whose three vertices share a bit is entirely outside the view and is not submitted: the chunk test is coarse, and every triangle
 * sent to the PVR that nobody sees spends the list's vertex budget (30000 vertices, ~10000 triangles), after which whatever is drawn
 * last, objects and far floor, is simply missing. */
#define OUT_PLANES 63   /* the six view planes; a triangle with one of them shared by all three corners is not drawn */
#define OUT_NEAR 1
#define OUT_GUARD 64    /* past the guard band: the triangle needs clip_emit */
static inline __attribute__((always_inline)) uint8_t outcode_k(float x, float y, float z, float kx, float ky, float gkx, float gky, float nz, float fz) {
    return (uint8_t)((z < nz) | ((z > fz) << 1) | ((x < -kx * z) << 2) | ((x > kx * z) << 3) | ((y < -ky * z) << 4) | ((y > ky * z) << 5) |
                     ((fabsf(x) > gkx * z || fabsf(y) > gky * z) << 6));
}
static inline __attribute__((always_inline)) uint8_t outcode(float x, float y, float z) {
    return outcode_k(x, y, z, frustum_x, frustum_y, GUARD * frustum_x, GUARD * frustum_y, near_z, FAR_Z);
}

/* PVR strips: a vertex is held back until the next one is known, so the last of a strip can be sent with the end of strip flag.
 * A strip of n triangles costs n + 2 vertices of the list's budget instead of 3n (halo-64 draws the level as strips too). */
static pvr_vertex_t strip_pending __attribute__((aligned(32)));
static int strip_open;

static void strip_end(void) {
    if (strip_open) {
        strip_pending.flags = PVR_CMD_VERTEX_EOL;
        ta_vertex(&strip_pending);
        strip_open = 0;
    }
}

/* argb and oargb are the vertex's packed colours: the base pass reads xf_argb (filled where the colour is computed), the detail pass
 * packs its fade colour from the float record. */
static inline void strip_put(const float *v, uint32_t argb, uint32_t oargb) {
    if (strip_open)
        ta_vertex(&strip_pending);
    float inv = shz_invf_fsrra(v[2]);
    strip_pending.flags = PVR_CMD_VERTEX;
    strip_pending.argb = argb;
    strip_pending.oargb = oargb;
    strip_pending.x = scr_cx + v[0] * inv * scr_sx;
    strip_pending.y = scr_cy - v[1] * inv * scr_sy;
    strip_pending.z = inv;
    strip_pending.u = v[3];
    strip_pending.v = v[4];
    strip_open = 1;
    verts_left = verts_left > 1 ? verts_left - 1 : 0;
    frame_vertices++;
}

/* Back-face test in view space (eye at the origin; x right, y up, z forward is left-handed, the world is right-handed): a triangle
 * wound front = (b-a)x(c-a) along its normal (convert_bsp.py / convert_models.py orient()) faces the eye when a.(b x c) > 0.
 * Halo culls back faces (Xbox D3D, and halo-64 on the RSP); the PVR would cull them too, but only after they took vertex buffer
 * space, so they are dropped here, before the list budget is spent on them. */
static inline int back_facing(const float *a, const float *b, const float *c) {
    /* SH4ZAM's SH4 triple backend currently has the opposite sign to its SW
     * backend; cross + dot keeps the source winding on both targets. */
    shz_vec3_t normal=shz_vec3_cross(shz_vec3_init(b[0],b[1],b[2]),
                                     shz_vec3_init(c[0],c[1],c[2]));
    return shz_vec3_dot(shz_vec3_init(a[0],a[1],a[2]),normal) <= 0.0f;
}

/* Detail mode (draw_detail): the chunk again under a detail layer header. UVs are the base UVs times the layer scale, less the
 * whole texels of the chunk's first vertex (floats lose UV precision at scale 300; the map repeats, so the offset is invisible).
 * Vertex colour 1 - f (detail_fade.h: white up to 0.7 x detail_far, then fading to the offset), no flashlight (the base pass
 * already lit it: sampling again would double-count the light around the player). Positions and clipping are the base pass's,
 * so z matches it exactly. detail_xf_chunk: xf already holds this chunk's view-space vertices (the second layer only rewrites
 * the UVs; the fade colour depends on distance alone, so it stays, and the layer's n goes in through detail_offset_n). */
static int detail_mode;
static float detail_su, detail_sv;
static uint8_t detail_mask;   /* draw_part detail mode: the layer's ShaderModelDetailMask (0 none, MODEL_DETAIL_MASK_RED*: the vertex pad byte) */
static const bsp_chunk *detail_xf_chunk;


/* DCBS v6 world reflection. OpenCE senv's bumped-cube path reflects from the source normal; the PowerVR gets the same cube baked as
 * a sphere map and one additive GEQUAL pass. The P8 bump vector cannot be sampled together with a cube on this hardware, so BUMP MAP
 * uses a separate native normal-lighting pass while this supplies the reflected image. */
#define WORLD_ENV_VERTEX_BUDGET 6000
static int world_env_mode;
static const bsp_world_env *draw_world_env;
static env_shade_t world_env_shade;
/* VIDEO MORE REFLECTION DISTANCE (Dreamcast departure, as the detail distance: OpenCE draws the environment reflection at every
 * distance): the world reflection (the real pass and the matcap) stops at reflection_reach and fades to 0 over the last 30% (detail_fade.h),
 * so the stop leaves no seam. MEDIUM vehicle reflections use it too. The visor and armour keep OpenCE's own falloff / cutoff. reflection_reach is
 * reflection_far times the scope's zoom (reflection_zoom, set per frame): a zoomed view shows far surfaces as big as near ones. */
static float reflection_far = 12.0f, reflection_reach = 12.0f;
static detail_fade_t world_env_fade;

/* The matcap's colour (matcap.h, env_probe.h): per sphere map a 32 x 32 RAM copy of its own mip level, read from bitmaps.pak (no VRAM). The
 * matcap passes tint the shared chrome picture by it: its mean (BASIC, the enemies, the ridden vehicle) or a sample in the reflected world
 * direction (wall MEDIUM). */
#define ENV_PROBES 16   /* 12 + the glass maps (a10: 4 glass cubes) */
static struct { int entry; uint32_t tag; uint8_t state; env_probe_t probe; } env_probes[ENV_PROBES];   /* state 0 free, 1 ready, 2 unreadable */
static unsigned env_probe_next;   /* round robin slot when the table is full */

/* The RAM copy of sphere map `entry` (env_probe.h), read from bitmaps.pak on first use (2 KB); NULL when it cannot be (not a twiddled
 * mipmapped RGB565 square, a failed read). Keyed by entry and tag, so another map's pak (other entries) never reads a stale copy; a full
 * table reuses its slots in turn. */
static const env_probe_t *env_probe_for(int entry) {
    if (entry < 0 || (uint32_t)entry >= entry_count || !pak)
        return NULL;
    const pak_texture *e = &entries[entry];
    int slot = -1;
    for (int i = 0; i < ENV_PROBES; i++) {
        if (env_probes[i].state && env_probes[i].entry == entry && env_probes[i].tag == e->tag)
            return env_probes[i].state == 1 ? &env_probes[i].probe : NULL;
        if (!env_probes[i].state && slot < 0)
            slot = i;
    }
    if (slot < 0)
        slot = (int)(env_probe_next++ % ENV_PROBES);
    static uint8_t level[ENV_PROBE_BYTES] __attribute__((aligned(32)));
    long off = env_probe_level_offset(e->side, e->fmt, e->flags, e->height, e->size);
    env_probes[slot].entry = entry;
    env_probes[slot].tag = e->tag;
    env_probes[slot].state = 2;
    if (off < 0 || !read_at(pak, e->offset + (uint32_t)off, level, sizeof(level)))
        return NULL;
    env_probe_build(&env_probes[slot].probe, level);
    env_probes[slot].state = 1;
    return &env_probes[slot].probe;
}


static inline shz_vec3_t world_oct_normal(float x, float y) {
    shz_vec3_t n = shz_vec3_init(x, y, 1.0f - fabsf(x) - fabsf(y));
    if (n.z < 0.0f) {
        float ox = n.x, oy = n.y;
        n.x = (1.0f - fabsf(oy)) * (ox >= 0.0f ? 1.0f : -1.0f);
        n.y = (1.0f - fabsf(ox)) * (oy >= 0.0f ? 1.0f : -1.0f);
    }
    return shz_vec3_normalize(n);
}

static inline __attribute__((always_inline)) void xform_world_env_chunk(const bsp_chunk *c, const bsp_vertex *src) {
    static const shz_vec3_t axes[3] = { { .x = 1.0f, .y = 0.0f, .z = 0.0f }, { .x = 0.0f, .y = 1.0f, .z = 0.0f },
                                        { .x = 0.0f, .y = 0.0f, .z = 1.0f } };
    const float kx = frustum_x, ky = frustum_y, gkx = GUARD * frustum_x, gky = GUARD * frustum_y, nz = near_z, fz = frame_far_z;
    const uint32_t alpha = 0xff000000u;
    shz_xmtrx_load_3x4(&view_mat);
    for (uint32_t i = 0; i < c->vertex_count; i++) {
        SHZ_PREFETCH(&src[i + 2]);
        float *o = &xf[i * XF_STRIDE];
        shz_vec3_t wp = shz_vec3_init(src[i].x, src[i].y, src[i].z);
        shz_vec3_t p = shz_xmtrx_transform_point3(wp);
        shz_vec3_t eye = shz_vec3_sub(shz_vec3_init(cam[0], cam[1], cam[2]), wp);
        env_vertex_t ev = env_vertex(world_oct_normal(src[i].lu, src[i].lv), eye, axes, &world_env_shade, 255);
        const float keep = 1.0f - detail_fade_at(world_env_fade, shz_sqrtf(shz_vec3_dot(p, p)));   /* REFLECTION DISTANCE fade */
        ev.r *= keep; ev.g *= keep; ev.b *= keep;
        o[0] = p.x; o[1] = p.y; o[2] = p.z;
        xf_out[i] = outcode_k(p.x, p.y, p.z, kx, ky, gkx, gky, nz, fz);
        o[3] = ev.u; o[4] = ev.v; o[5] = ev.r; o[6] = ev.g; o[7] = ev.b;
        xf_argb[i] = pack_rgb(alpha, ev.r, ev.g, ev.b);
    }
}

/* The wall matcap pass (WALL REFLECTIONS BASIC / MEDIUM, matcap.h): draw_world_reflections's walk with world_env_mode 2. The base pass's exact
 * transform (z bit for bit, so GEQUAL lands on its own pixels as the FULL pass), the normal to view space by the same rotation, then matcap_vertex:
 * the chrome uv from the view space reflection and OpenCE's tints and Fresnel (world_env_shade) times the reflection map's colour (matcap_probe:
 * its mean at BASIC, at MEDIUM the map in the reflected world direction), MATCAP_GAIN, the REFLECTION DISTANCE fade and the chunk's fog keep.
 * A vertex with no colour is marked OUT_DARK: a triangle dark at all three corners is not sent. */
#define OUT_DARK 128   /* xf_out bit 7 (outcode uses 0-6): a matcap vertex that adds nothing */
static const env_probe_t *matcap_probe;
static int matcap_fog;   /* this frame's fog applies: the unfogged layer is scaled per vertex by what the fog leaves (the base pass is fogged per pixel) */
static inline __attribute__((always_inline)) void xform_world_matcap_chunk(const bsp_chunk *c, const bsp_vertex *src, const int sample) {
    const float kx = frustum_x, ky = frustum_y, gkx = GUARD * frustum_x, gky = GUARD * frustum_y, nz = near_z, fz = frame_far_z;
    const uint32_t alpha = 0xff000000u;
    const float *ve = view_mat.elem;   /* column major: the view's right, up and forward in world space (env_vertices) */
    const shz_vec3_t world[3] = { shz_vec3_init(ve[0], ve[3], ve[6]), shz_vec3_init(ve[1], ve[4], ve[7]), shz_vec3_init(ve[2], ve[5], ve[8]) };
    const env_probe_t *pr = matcap_probe;
    const float k = MATCAP_GAIN;
    const int fog = matcap_fog;
    const float mr = pr->mean[0] * k, mg = pr->mean[1] * k, mb = pr->mean[2] * k;
    shz_xmtrx_load_3x4(&view_mat);
    for (uint32_t i = 0; i < c->vertex_count; i++) {
        SHZ_PREFETCH(&src[i + 2]);
        float *o = &xf[i * XF_STRIDE];
        shz_vec3_t p = shz_xmtrx_transform_point3(shz_vec3_init(src[i].x, src[i].y, src[i].z));
        shz_vec3_t n = shz_xmtrx_transform_vec3(world_oct_normal(src[i].lu, src[i].lv));   /* a rotation: still unit */
        matcap_vertex_t mv = matcap_vertex(n, p, sample ? world : NULL, &world_env_shade, 255);
        float keep = 1.0f - detail_fade_at(world_env_fade, mv.len);   /* REFLECTION DISTANCE fade */
        if (fog && keep > 0.0f)
            keep *= 1.0f - shz_saturatef(atmofog_density_clipped(&fog_sent, fog_sent_clip, p.z));   /* the PVR fog table's view depth */
        float r, g, b;
        if (sample) {
            float m[3];
            env_probe_sample(pr, mv.wu, mv.wv, m);
            r = mv.r * m[0] * k * keep; g = mv.g * m[1] * k * keep; b = mv.b * m[2] * k * keep;
        } else {
            r = mv.r * mr * keep; g = mv.g * mg * keep; b = mv.b * mb * keep;
        }
        o[0] = p.x; o[1] = p.y; o[2] = p.z;
        xf_out[i] = outcode_k(p.x, p.y, p.z, kx, ky, gkx, gky, nz, fz) | (r + g + b > 0.004f ? 0 : OUT_DARK);
        o[3] = mv.u; o[4] = mv.v; o[5] = r; o[6] = g; o[7] = b;
        xf_argb[i] = pack_rgb(alpha, r, g, b);
    }
}

/* The level's glass reflection (draw_glass_chunk, docs/CAMPAIGN_PRESENTATION.md "Glass"): the base pass's exact transform, then glass_colour
 * (env_reflect.h: OpenCE's perpendicular / parallel lerp by max(N . -forward, 0)^2, times the lerped alpha) per vertex. sphere 1 (FULL): the
 * sphere map uv of the WORLD reflection (glass_sphere_uv) and its -Z cap fade; sphere 0: the chrome matcap uv of the VIEW reflection
 * (matcap_glass_uv) and its rim fade, the colour times the sphere map's mean (matcap_probe) and MATCAP_GAIN. Both unfogged layers scaled by what
 * the fog leaves (matcap_fog). No REFLECTION DISTANCE fade: glass reads at every distance (the user's ruling). */
static glass_shade_t glass_shade;
/* The glass shade of a BSP glass row or a model glass record: OpenCE's perpendicular / parallel view tints and their alphas (the tag's "brightness"). */
static void glass_shade_set(const float perp[3], float perp_a, const float para[3], float para_a) {
    for (int k = 0; k < 3; k++) { glass_shade.perp[k] = perp[k]; glass_shade.para[k] = para[k]; }
    glass_shade.perp[3] = perp_a;
    glass_shade.para[3] = para_a;
}
/* Transformed vertices the glass reflections (the level's and the models') may spend per frame, reset by draw_list; past it a pane keeps its tint and
 * base passes. The a10 bridge and cryo bay hold the most glass in view. */
#define GLASS_VERTEX_BUDGET 3000
static uint32_t glass_left = GLASS_VERTEX_BUDGET;
static int draw_glass_vehicle;   /* the placement being drawn is a vehicle: its glass follows VEHICLE REFLECTIONS, all other glass WALL REFLECTIONS */
static inline __attribute__((always_inline)) void xform_glass_chunk(const bsp_chunk *c, const bsp_vertex *src, const int sphere) {
    static const shz_vec3_t axes[3] = { { .x = 1.0f, .y = 0.0f, .z = 0.0f }, { .x = 0.0f, .y = 1.0f, .z = 0.0f },
                                        { .x = 0.0f, .y = 0.0f, .z = 1.0f } };
    const float kx = frustum_x, ky = frustum_y, gkx = GUARD * frustum_x, gky = GUARD * frustum_y, nz = near_z, fz = frame_far_z;
    const uint32_t alpha = 0xff000000u;
    const float *ve = view_mat.elem;
    const shz_vec3_t fwd = shz_vec3_init(ve[2], ve[5], ve[8]);   /* the view's forward in world space */
    const shz_vec3_t eye = shz_vec3_init(cam[0], cam[1], cam[2]);
    const int fog = matcap_fog;
    const float mr = sphere ? 1.0f : matcap_probe->mean[0] * MATCAP_GAIN, mg = sphere ? 1.0f : matcap_probe->mean[1] * MATCAP_GAIN,
                mb = sphere ? 1.0f : matcap_probe->mean[2] * MATCAP_GAIN;
    shz_xmtrx_load_3x4(&view_mat);
    for (uint32_t i = 0; i < c->vertex_count; i++) {
        SHZ_PREFETCH(&src[i + 2]);
        float *o = &xf[i * XF_STRIDE];
        const shz_vec3_t wp = shz_vec3_init(src[i].x, src[i].y, src[i].z);
        const shz_vec3_t p = shz_xmtrx_transform_point3(wp);
        const shz_vec3_t n = world_oct_normal(src[i].lu, src[i].lv);
        float u, v, keep, len, rgb[3];
        if (sphere) {
            keep = glass_sphere_uv(n, shz_vec3_sub(eye, wp), axes, &u, &v);
            glass_colour(&glass_shade, -shz_vec3_dot(n, fwd), rgb);
        } else {
            const shz_vec3_t nv = shz_xmtrx_transform_vec3(n);   /* a rotation: still unit */
            keep = matcap_glass_uv(nv, p, MATCAP_POLE_START, MATCAP_POLE_SLOPE, &u, &v, &len);
            glass_colour(&glass_shade, -nv.z, rgb);
        }
        if (fog && keep > 0.0f)
            keep *= 1.0f - shz_saturatef(atmofog_density_clipped(&fog_sent, fog_sent_clip, p.z));   /* the PVR fog table's view depth */
        const float r = rgb[0] * mr * keep, g = rgb[1] * mg * keep, b = rgb[2] * mb * keep;
        o[0] = p.x; o[1] = p.y; o[2] = p.z;
        xf_out[i] = outcode_k(p.x, p.y, p.z, kx, ky, gkx, gky, nz, fz) | (r + g + b > 0.004f ? 0 : OUT_DARK);
        o[3] = u; o[4] = v; o[5] = r; o[6] = g; o[7] = b;
        xf_argb[i] = pack_rgb(alpha, r, g, b);
    }
}

/* Reflection mode (draw_env_part, draw_part): the Chief visor's OpenCE cube map reflection, one more additive pass of the part over its own base
 * pass (src/env_reflect.h, docs/CAMPAIGN_PRESENTATION.md "Chief visor reflection"). env_shade: the part's tints after OpenCE's multiplications;
 * draw_env_distance: the placement's distance along the camera forward (OpenCE's camera_distance, rasterizer_xbox_models.c:1736). */
static int env_mode;   /* draw_part: 1 the reflection pass (draw_env_part), 2 the x10 ring sheen (draw_ring_part), 3 the matcap pass (draw_matcap_part) */
static const env_probe_t *ring_probe;   /* env_mode 2: the sphere map's RAM copy, sampled along R per vertex */
static env_shade_t env_shade;
static float draw_env_distance;
static int draw_env_vehicle;
static int draw_env_on;   /* the placement being drawn gets its reflection pass (VEHICLE / ARMOUR REFLECTIONS, draw_models) */
/* Reflection quality (src/env_levels.h): BASIC is the base visor, FULL unlocks selected high-cost passes. draw_env_level is the
 * placement level (env_level_for: every cutscene keeps its mesh level, but the player option still gates whether a pass exists). */
static unsigned env_level = ENV_LEVELS, draw_env_level = ENV_LEVELS;
static unsigned hero_tier = MODEL_TIER_XTREME;   /* OBJECT DETAIL: the near geometry of a model with tiers (model_tier.h), cutscenes too */
static unsigned draw_tier = MODEL_TIER_XTREME;   /* draw_regions: the near tier of the model being drawn: hero_tier, or the cinematic Chief's (model_tier_cinematic) */
/* The level whose textures stay resident / are preloaded: a gameplay Chief is a seated driver (armor reflection off) or a corpse, so the armor sphere map
 * uploads lazily; a cutscene preloads everything. */
static unsigned env_resident_level(void) {
    /* a vehicle's reflection pass is drawn at the full level (it has no tessellations), but only from MEDIUM up: at BASIC the ridden vehicle takes
     * the matcap (draw_veh_matcap: the shared chrome and the map's RAM copy, never the sphere map) and no vehicle gets a pass (draw_models draw_env_on), so BASIC and OFF vehicles
     * need no sphere maps. A map a custom mix still wants uploads lazily (texture_for). */
    if (vehicle_refl >= VIDEO_REFL_MEDIUM) return ENV_LEVEL_FULL;
    if (armour_refl == VIDEO_REFL_OFF) return 0;
    return env_level_for(env_level, cinema_mode, 1);
}

/* Base pass of draw_chunk: transform a chunk into xf (view space x y z u v r g b) with its outcode and packed colour. Vertex colour
 * modes (loop-invariant per chunk, so each gets its own loop through the forced inline):
 *   XF_GLASS   reflection-only glass has no 2D texture; its faint tint lets the bridge beyond the window remain visible
 *   XF_ENGINE  Halo's volumetric engine exhaust is self-lit, not baked BSP light
 *   XF_ADD     additive surfaces keep their baked colour (black adds nothing): no flashlight
 *   XF_LIT     baked colour, brightness, flashlight luminance probe and ambient floor
 *   XF_BEAM    XF_LIT plus the flashlight beam term (the light tag colour is white)
 *   XF_FLAT    lighting off (X toggle): white
 * Same arithmetic as the single loop it replaces (tests/test_flashlight.py pins the flashlight numerics). */
/* Self-lit glows that were a flat, harsh full-bright (the user's ruling 2026-10-19): the Autumn's engine exhaust in the space shots and the white
 * glow of Cortana's chip stand and hologram effects. Not OpenCE: the retail shaders animate through their own functions / maps; these are
 * vertex-colour scale only (no polygons, no passes). fx_time is seconds of wall clock, advanced once a list (update_glow_time). */
/* Cortana's additive colour (mesh and card): scaled down (the user asked for a darker texture) and given the same gentle fade and flicker as the
 * stand and the engines (the user liked it): a breath and a faint shimmer, no dips. No extra polygons: the retail shaders are one additive pass
 * (docs/CAMPAIGN_PRESENTATION.md) and so is this. */
#define CORTANA_DIM 0.72f
static float cortana_level = CORTANA_DIM;
static float fx_time, holo_flicker = 0.45f, engine_gain = 0.6f;
/* Texture animation clock (texanim.h): OpenCE's game_time_sec is the game tick count / 30 (rasterizer_xbox.c:2204, render.c:611; retail steps at
 * 30 Hz). DREAMCAST ADAPTATION: the port's simulation does not tick in every mode (cutscene shots, loads), so the clock is the frame time with the
 * pause menu left out, stepped to whole ticks. Once a list (update_glow_time); also evaluates this frame's BSP transforms. */
static uint64_t texanim_last_ms;
static uint32_t texanim_ms, texanim_ticks;
static float texanim_t;
static void texanim_clock(void) {
    const uint64_t now = timer_ms_gettime64();
    if (texanim_last_ms && !pause_active) {
        uint64_t d = now - texanim_last_ms;
        texanim_ms += (uint32_t)(d > 100u ? 100u : d);   /* a load or a hitch is not a jump in the animation */
    }
    texanim_last_ms = now;
    texanim_ticks = (uint32_t)((uint64_t)texanim_ms * 30u / 1000u);
    texanim_t = (float)texanim_ticks * (1.0f / 30.0f);
    for (uint32_t i = 0; i < bsp_texanim_count; i++) texanim_eval(&bsp_texanim[i], NULL, texanim_t, &bsp_texanim_xf[i]);
}
static void update_glow_time(void) {
    fx_time =(float)(timer_ms_gettime64() & 0xFFFFFFu) * 0.001f;   /* wraps every 4.6 h: the sines below are wrapped as well */
    float t = shz_fmodf(fx_time, 628.3185f);
    /* the stand: dimmer than full white, a slow breath, a fast shimmer and now and then a quick dip, as a failing light does */
    float f = 0.42f + 0.06f * shz_sinf(shz_fmodf(t * 1.9f, 6.2831853f)) + 0.045f * shz_sinf(shz_fmodf(t * 6.3f + 1.7f, 6.2831853f)) +
              0.03f * shz_sinf(shz_fmodf(t * 17.0f + 0.4f, 6.2831853f));
    float dip = shz_sinf(shz_fmodf(t * 1.1f, 6.2831853f)) * shz_sinf(shz_fmodf(t * 2.7f + 0.9f, 6.2831853f));
    if (dip > 0.9f) f *= 0.55f + 0.45f * (1.0f - dip) * 10.0f;
    holo_flicker = f < 0.12f ? 0.12f : f;
    engine_gain = 0.58f + 0.07f * shz_sinf(shz_fmodf(t * 3.1f, 6.2831853f));
    cortana_level = CORTANA_DIM * (0.93f + 0.05f * shz_sinf(shz_fmodf(t * 2.3f, 6.2831853f)) + 0.025f * shz_sinf(shz_fmodf(t * 8.7f + 0.6f, 6.2831853f)));
    texanim_clock();
}

enum { XF_GLASS, XF_ENGINE, XF_ADD, XF_LIT, XF_BEAM, XF_FLAT, XF_WATER, XF_SURF };

/* Water (swat, OpenCE rasterizer_xbox_water.c :690-1027; convert_bsp.py water_env): a material whose world_env row has WATER_ROW set. OpenCE draws it as
 * two passes: the dest alpha = the base map's alpha (the mask) x the view tints' alphas (perpendicular = looking straight down, 0.1 on b30, to parallel
 * = grazing, 1.0), then an ADDITIVE reflection (SRCBLEND DESTALPHA, DESTBLEND ONE) of the sky cube map, offset by the scrolling ripple normals, times the
 * view blended tint colour. The row holds the two tints and alphas (perp / para, perp_brightness / para_brightness), its flags bits 8..31 the sky
 * cube's mean colour (rgb888) and its cube field the ripple scroll (angle in the high 16 bits, 65535 = 2 pi, speed in 1/10000 repeats per second in
 * the low 16; OpenCE :948-953 offsets the ripple uv by cos / sin(angle) x velocity x game time). XF_WATER makes the one PVR pass of it: the mask
 * texture drawn additive (t->add), vertex colour = sky x tint, vertex alpha = the tint alphas, both blended by a per vertex view angle where OpenCE
 * uses the camera's pitch against the water plane for the tint (:997-1006). The ripples are a detail layer (draw_detail, within DETAIL DISTANCE)
 * scrolled by detail_scroll. Dreamcast departures: the sky is its mean colour, not the cube map's pixels per ripple normal; the ripples shade the
 * frame (2ab) rather than bend the reflection. */
#define WATER_ROW 2u
static const bsp_world_env *draw_water;
static float water_sky[3];
static float detail_scroll_u, detail_scroll_v;   /* added to a detail layer's uv: the water ripple's scroll (draw_detail), 0 for every other layer */
static inline const bsp_world_env *water_row(uint32_t material) {
    return world_env && (world_env[material].flags & WATER_ROW) ? &world_env[material] : NULL;
}

/* Scrolling surf (b30's beach `waves`, convert_bsp.py surf_scroll): a material whose world_env row has SURF_ROW set. OpenCE multiplies a soft mask
 * into two copies of the wave picture that slide at their own speeds (shader_texture_animation_evaluate, shaders.c:563: frac((phase + t) / period)
 * x scale added to the map uv; rasterizer_xbox_transparent_geometry.c :2619). The PVR has one texture per pass: the mask is in the vertices (alpha
 * byte of the baked colour = mask alpha, rgb = mask luma), the picture is drawn once per layer with that layer's slide added to the uv, layer B
 * on the same transformed chunk (draw_chunk reuses xf). The row holds layer A's u / v speed in perp[0..1], layer B's u speed in perp[2] and v
 * speed in para[0], in texture repeats per second. SURF LAYERS is 1 on the Performance preset (layer A only), else 2. Dreamcast departures: the
 * OpenCE detail map (18 x, 4 s slide) is not drawn, and two blended layers stand for OpenCE's sum of both. */
#define SURF_ROW 4u
static int surf_layers = 2;
static float surf_u, surf_v;                  /* the slide added to the uv of the layer being drawn */
static const bsp_chunk *surf_xf_chunk;        /* layer B draws from the xf layer A left for this chunk */
static inline const bsp_world_env *surf_row(uint32_t material) {
    return world_env && (world_env[material].flags & SURF_ROW) ? &world_env[material] : NULL;
}
/* Glass (convert_bsp.py glass_env_row, docs/CAMPAIGN_PRESENTATION.md "Glass"): a material whose world_env row has GLASS_ROW set, any kind. GLASS_TINT_ROW:
 * OpenCE's tint pass (the frame times the background tint colour, rgb888 in flags bits 8..31) is drawn first; flags bit 0: the reflection cube's sphere map
 * (material_env_texture). The reflection pass follows the base pass (draw_glass_chunk). */
static inline const bsp_world_env *glass_row(uint32_t material) {
    return world_env && (world_env[material].flags & GLASS_ROW) ? &world_env[material] : NULL;
}
static inline void glass_rgb_set(uint32_t bgr) {   /* 0xBBGGRR, as the BSP row's bits 8..31 and the model record's ext bits 8..31 */
    glass_rgb[0] = (float)(bgr & 255u) * (1.0f / 255.0f);
    glass_rgb[1] = (float)((bgr >> 8) & 255u) * (1.0f / 255.0f);
    glass_rgb[2] = (float)((bgr >> 16) & 255u) * (1.0f / 255.0f);
}
static inline void glass_rgb_reset(void) { glass_rgb[0] = .68f; glass_rgb[1] = .78f; glass_rgb[2] = .88f; }   /* a pak without glass records: the old wash */
static inline void surf_slide(const bsp_world_env *row, int layer) {
    surf_u = shz_fmodf(fx_time * (layer ? row->perp[2] : row->perp[0]), 1.0f);   /* whole repeats dropped to keep the float small */
    surf_v = shz_fmodf(fx_time * (layer ? row->para[0] : row->perp[1]), 1.0f);
}

/* Flashlight reach gating (PERF_NOTES 2026-10-20). flashlight_term is exactly 0 past FLASHLIGHT_RADIUS and flashlight_sample counts only
 * within FLASHLIGHT_NEAR of the eye (flashlight.h), so a chunk whose nearest box point is further than that, plus the camera shake's
 * eye offset (set_camera), cannot change a colour or the auto switch: it skips both calls. Same output bit for bit. chunk_flash_d is
 * the squared box distance the world loop got from build_chunk_order; 0 (the default) keeps everything on. */
static float chunk_flash_d, flash_beam_sq = 1e30f, flash_sample_sq = 1e30f;

static inline __attribute__((always_inline)) void xform_chunk(const bsp_chunk *c, const bsp_vertex *src, const int mode, const int floor_on, const int sample) {
    const float kx = frustum_x, ky = frustum_y, gkx = GUARD * frustum_x, gky = GUARD * frustum_y, nz = near_z, fz = frame_far_z;
    const float bk = brightness / 255.0f;
    const uint32_t alpha = (uint32_t)draw_alpha << 24;
    /* Colour fast path (PERF_NOTES 2026-10-19): at brightness 1 a baked colour that the ambient floor leaves alone and no beam lights is
     * submitted as the baked bytes themselves, skipping the float clamp and pack (which could also round a channel down by one). */
    const int unit = brightness == 1.0f;
    shz_xmtrx_load_3x4(&view_mat);
    for (uint32_t i = 0; i < c->vertex_count; i++) {
        SHZ_PREFETCH(&src[i + 2]);
        float *o = &xf[i * XF_STRIDE];
        shz_dcache_alloc_line(o);   /* all eight floats of this 32 B record are written below */
        shz_vec3_t p = shz_xmtrx_transform_point3(shz_vec3_init(src[i].x, src[i].y, src[i].z));
        o[0] = p.x; o[1] = p.y; o[2] = p.z;
        xf_out[i] = outcode_k(p.x, p.y, p.z, kx, ky, gkx, gky, nz, fz);
        o[3] = src[i].u;
        o[4] = src[i].v;
        float r, g, b;
        int exact = 0;
        uint32_t va = alpha;   /* the vertex alpha: the chunk's, except water's Fresnel */
        if (mode == XF_GLASS) {
            r = glass_rgb[0]; g = glass_rgb[1]; b = glass_rgb[2];   /* the glass row's tint (the tint pass), else the old wash */
        } else if (mode == XF_ENGINE) {   /* softer than the old full-bright, and a shimmer that runs along the plume (the phase follows the vertex) */
            float k = engine_gain * (0.86f + 0.14f * shz_sinf(shz_fmodf(fx_time * 9.0f + (src[i].x + src[i].y + src[i].z) * 2.3f, 6.2831853f)));
            r = 0.56f * k; g = 0.83f * k; b = 1.0f * k;
        } else if (mode == XF_FLAT) {
            r = g = b = 1.0f;
        } else if (mode == XF_WATER) {
            const float wx = cam[0] - src[i].x, wy = cam[1] - src[i].y, wz = cam[2] - src[i].z;
            const float t = 1.0f - shz_fabsf(wz) * shz_inv_sqrtf(wx * wx + wy * wy + wz * wz + 1e-6f);   /* 1 - cos of the angle to the surface normal (up) */
            const float f = t * t;
            r = water_sky[0] * shz_lerpf(draw_water->perp[0], draw_water->para[0], f) * brightness;   /* an additive reflection: sky x tint, drawn over the frame by the header's alpha */
            g = water_sky[1] * shz_lerpf(draw_water->perp[1], draw_water->para[1], f) * brightness;
            b = water_sky[2] * shz_lerpf(draw_water->perp[2], draw_water->para[2], f) * brightness;
            va = (uint32_t)(shz_saturatef(shz_lerpf(draw_water->perp_brightness, draw_water->para_brightness, f)) * 255.0f) << 24;   /* the tints' alphas: the water's opacity */
        } else if (mode == XF_SURF) {   /* unlit: the baked rgb is the mask luma, the baked alpha the mask */
            const uint32_t bytes = src[i].argb;
            r = ((bytes >> 16) & 255) * bk;
            g = ((bytes >> 8) & 255) * bk;
            b = (bytes & 255) * bk;
            va = ((alpha >> 24) * (bytes >> 24) + 127) / 255 << 24;
        } else {
            const uint32_t bytes = src[i].argb;
            r = ((bytes >> 16) & 255) * bk;
            g = ((bytes >> 8) & 255) * bk;
            b = (bytes & 255) * bk;
            exact = unit;
            if (mode != XF_ADD) {
                if (sample) flashlight_sample(&flash, p.x, p.y, p.z, (r + g + b) * (1.0f / 3.0f));   /* how dark is it around the player */
                if (floor_on) {
                    uint32_t mx = (bytes >> 16) & 255, mg = (bytes >> 8) & 255, mb = bytes & 255;
                    mx = mx > mg ? mx : mg; mx = mx > mb ? mx : mb;
                    if (mx < 26) exact = 0;   /* under FLASHLIGHT_FLOOR (0.1 x 255): the floor lifts it */
                    flashlight_floor(&r, &g, &b);
                }
                if (mode == XF_BEAM) {
                    float f = flashlight_term(&flash, p.x, p.y, p.z);
                    if (f > 0.0f) { r += f; g += f; b += f; exact = 0; }
                }
            }
        }
        o[5] = r; o[6] = g; o[7] = b;
        xf_argb[i] = exact ? alpha | (src[i].argb & 0x00ffffffu) : pack_rgb(va, r, g, b);
    }
}

/* Squared reach of the detail pass (draw_detail's far_sq): a chunk beyond it is never detail-drawn, so it is not kept. */
static inline float detail_pool_sq(void) {
    float f = detail_far > bump_far ? detail_far : bump_far;
    return f * f;
}

static void detail_store(const bsp_chunk *c) {
    const uint32_t ci = (uint32_t)(c - chunks), n = c->vertex_count;
    if (material_detail_texture[c->material][0] < 0 && material_detail_texture[c->material][1] < 0) return;
    if (!detail_pool) {
        detail_pool = malloc(DETAIL_POOL_VERTICES * sizeof(*detail_pool));
        detail_pool_slot = malloc(counts[2] * sizeof(*detail_pool_slot));
        detail_pool_stamp = calloc(counts[2], sizeof(*detail_pool_stamp));
        if (!detail_pool || !detail_pool_slot || !detail_pool_stamp) {
            free(detail_pool); free(detail_pool_slot); free(detail_pool_stamp);
            detail_pool = NULL; detail_pool_slot = NULL; detail_pool_stamp = NULL;
            return;
        }
        detail_pool_used = 0;
    }
    if (detail_pool_used + n > DETAIL_POOL_VERTICES) return;
    detail_pos_t *d = &detail_pool[detail_pool_used];
    for (uint32_t i = 0; i < n; i++) {
        const float *o = &xf[i * XF_STRIDE];
        d[i].x = o[0]; d[i].y = o[1]; d[i].z = o[2];
        d[i].out = xf_out[i];
    }
    detail_pool_slot[ci] = (int32_t)detail_pool_used;
    detail_pool_stamp[ci] = light_frame;
    detail_pool_used += n;
}

/* Per-pixel lightmap layer (src/lmlayer.h; CE fidelity plan Phase E; docs/SPACE_RENDERING.md "Autumn hull lighting"). A material whose detail
 * slot has LMLAYER_FLAG (convert_bsp LIGHTMAP_LAYER: a10_space) and a resident page: at OBJECT DETAIL Fidelity / Xtreme its opaque chunks are
 * drawn white (lm_take, within LMLAYER_VERTEX_BUDGET, nearest first) and draw_lm_layer multiplies them by the page in the TR list, before
 * anything else of that list takes its vertices. Every other tier, and a chunk past the budget, keeps the baked vertex colour. */
#define LM_CHUNKS_MAX 1024
static uint16_t *lm_uv_data;   /* bsp/<name>.dlu: 2 per BSP vertex */
static float lm_gain = 0.8f;   /* LM_GAIN / 2 from the .dlu */
static int *lm_texture;        /* per material: the bitmaps.pak entry of its page, -1 none */
static int lm_any;             /* some material has a page entry */
static uint16_t lm_chunks[LM_CHUNKS_MAX];
static uint32_t lm_chunk_count, lm_reserved, lm_list_frame;
static int lm_uv_mode;         /* draw_chunk's detail branch takes the lightmap uv (draw_lm_layer, after draw_chunk) */

static void lm_layer_free(void) {
    free(lm_uv_data); lm_uv_data = NULL;
    free(lm_texture); lm_texture = NULL;
    lm_any = 0;
    lm_chunk_count = lm_reserved = 0;
}

static void lm_layer_load(const char *name) {
    lm_layer_free();
    if (!detail_layers || !counts[0] || !counts[3]) return;
    char path[96];
    snprintf(path, sizeof(path), "%s/bsp/%s.dlu", map_root(), name);
    FILE *f = fopen(path, "rb");
    if (!f) return;
    uint8_t head[LMLAYER_HEADER];
    float gain = 0.0f;
    if (fread(head, 1, sizeof(head), f) == sizeof(head) && lmlayer_header(head, LMLAYER_HEADER + counts[3] * 4u, counts[3], &gain) &&
        (lm_uv_data = malloc((size_t)counts[3] * 4u)) && fread(lm_uv_data, 4, counts[3], f) == counts[3] &&
        (lm_texture = malloc(counts[0] * sizeof(int)))) {
        lm_gain = gain;
        for (uint32_t i = 0; i < counts[0]; i++) {
            uint32_t tag;
            int page;
            lm_texture[i] = -1;
            for (int l = 0; l < 2 && lm_texture[i] < 0; l++)
                if (lmlayer_of(detail_layers[i * 2 + l].tag, detail_layers[i * 2 + l].func, &tag, &page))
                    lm_texture[i] = find_entry(tag, page);
            lm_any |= lm_texture[i] >= 0;
        }
        printf("Lightmap layer %s: %lu vertices, gain %.2f\n", name, (unsigned long)counts[3], (double)lm_gain);
    } else
        lm_layer_free();
    fclose(f);
    if (!lm_any) lm_layer_free();
}

static inline int lm_layer_on(void) { return lm_any && use_lighting && hero_tier >= MODEL_TIER_FIDELITY; }

static void lm_layer_upload(void) {
    if (!lm_layer_on()) return;
    for (uint32_t i = 0; i < counts[0]; i++) {
        int entry = lm_texture[i];
        if (entry < 0 || textures[entry].tried) continue;
        loading_show("Loading lightmap", asset_tag_name(entries[entry].tag) ? asset_tag_name(entries[entry].tag) : "lightmap");
        texture_for(entry);
    }
}

/* Opaque base pass of a kind 0 chunk: 1 = draw it white, the layer is reserved for it this frame. */
static int lm_take(const bsp_chunk *c) {
    if (!lm_layer_on() || lm_texture[c->material] < 0) return 0;
    if (lm_list_frame != light_frame) { lm_list_frame = light_frame; lm_chunk_count = lm_reserved = 0; }
    const uint16_t ci = (uint16_t)(c - chunks);
    for (uint32_t k = lm_chunk_count; k-- > 0;)   /* a chunk drawn twice in one opaque pass keeps one layer */
        if (lm_chunks[k] == ci) return 1;
    if (lm_chunk_count >= LM_CHUNKS_MAX || !texture_for(lm_texture[c->material]) ||
        !lmlayer_reserve(&lm_reserved, LMLAYER_VERTEX_BUDGET, c->index_count))
        return 0;
    lm_chunks[lm_chunk_count++] = ci;
    return 1;
}

/* draw_chunk's detail branch, lightmap layer: the .dlu uv and the gain (times brightness, as the baked colour) as the vertex colour. */
static void lm_layer_fill(const bsp_chunk *c) {
    const uint16_t *uv = &lm_uv_data[2u * c->first_vertex];
    const float k = shz_fminf(lm_gain * brightness, 1.0f);
    for (uint32_t i = 0; i < c->vertex_count; i++) {
        float *o = &xf[i * XF_STRIDE];
        o[3] = lmlayer_uv(uv[2 * i]);
        o[4] = lmlayer_uv(uv[2 * i + 1]);
        o[5] = o[6] = o[7] = k;
    }
}

/* The packed colours of xf vertex i: the base pass packed them in xform_chunk; the detail pass has its own fade colour in the float
 * record (and an oargb, detail_fade.h), and xf_argb is the base pass's. */
static inline uint32_t chunk_argb(uint32_t i) { return detail_mode ? pack_color(&xf[i * XF_STRIDE]) : xf_argb[i]; }
static inline uint32_t chunk_oargb(uint32_t i, const float *v) {   /* the bump parameters or the detail fade, else 0 */
    (void)i;
    if (bump_parameters) return bump_parameters;
    return detail_offset_n > 0.0f ? detail_fade_offset(v[5], detail_offset_n) : 0;
}

/* Dynamic lights on a lit BSP chunk (OBJECT LIGHTING value 2, src/dynlight.h): OpenCE's environment diffuse light pass adds each light into the
 * lightmap light before the texture multiply (rasterizer_xbox_environment.c :1149-1240, ONE / ONE), so the term is added to the baked vertex colour,
 * with the lightmap's gain (OBJ_LIGHT_GAIN: the same light to world ratio as OpenCE). The lights whose sphere meets the chunk box, the gel per vertex.
 * Dreamcast adaptation: per vertex, and DYN_WORLD_BUDGET vertices a frame (a chunk past it keeps the lightmap alone). */
/* BSP self-illumination (CE fidelity plan B3, draw_self_illum): per material the senv self-illumination row of bsp/<name>.dyl and the bitmaps.pak
 * entry of its RED mask (convert_bitmaps.py self_illum_entry); si_mode makes draw_chunk's detail branch colour the chunk with si_rgb. */
/* material_si, material_si_tex: declared with dyn_set (unload_bsp frees them) */
static int si_mode;
static float si_rgb[3];
#define SI_VERTEX_BUDGET 1500u   /* Dreamcast adaptation: the glow pass's vertices a frame, nearest chunks first */
static void si_fill(const bsp_chunk *c) {
    for (uint32_t i = 0; i < c->vertex_count; i++) {
        float *o = &xf[i * XF_STRIDE];
        o[5] = si_rgb[0]; o[6] = si_rgb[1]; o[7] = si_rgb[2];
    }
}

static __attribute__((noinline)) void dyn_chunk(const bsp_chunk *c, const bsp_vertex *src) {
    if (!dyn_lights_on || dyn_world_left < c->vertex_count) return;
    static dynlight_draw_t d;
    d.count = 0;
    for (int k = 0; k < dyn_frame.count; k++) {
        const dynlight_frame_light_t *fl = &dyn_frame.l[k];
        float dd = 0.0f;
        for (int a = 0; a < 3; a++) {
            const float v = fl->pos[a] < c->lo[a] ? c->lo[a] - fl->pos[a] : fl->pos[a] > c->hi[a] ? fl->pos[a] - c->hi[a] : 0.0f;
            dd += v * v;
        }
        if (dd < fl->radius * fl->radius) dynlight_draw_world(&dyn_set, fl, OBJ_LIGHT_GAIN * brightness, &d.l[d.count++]);
    }
    if (!d.count) return;
    dyn_world_left -= c->vertex_count;
    const uint32_t alpha = (uint32_t)draw_alpha << 24;
    for (uint32_t i = 0; i < c->vertex_count; i++) {
        const shz_vec3_t n = world_oct_normal(src[i].lu, src[i].lv);
        float rgb[3] = { 0.0f, 0.0f, 0.0f };
        dynlight_shade(&d, src[i].x, src[i].y, src[i].z, n.x, n.y, n.z, rgb);
        if (rgb[0] + rgb[1] + rgb[2] <= 0.0f) continue;
        float *o = &xf[i * XF_STRIDE];
        o[5] += rgb[0]; o[6] += rgb[1]; o[7] += rgb[2];
        xf_argb[i] = pack_rgb(alpha, o[5], o[6], o[7]);
    }
}

/* Transform one chunk into view space and submit its triangles; vertex colour = baked lighting. */
static void draw_chunk(const bsp_chunk *c) {
    const bsp_vertex *src = &vertices[c->first_vertex];
    if (detail_mode) {
        frame_detail_chunks++;
        float fu = shz_floorf(src[0].u * detail_su), fv = shz_floorf(src[0].v * detail_sv);
        if (detail_xf_chunk == c) {
            for (uint32_t i = 0; i < c->vertex_count; i++) {
                float *o = &xf[i * XF_STRIDE];
                o[3] = src[i].u * detail_su - fu + detail_scroll_u;
                o[4] = src[i].v * detail_sv - fv + detail_scroll_v;
            }
        } else {
            const detail_pos_t *dp = NULL;
            if (detail_pool_stamp && detail_pool_stamp[c - chunks] == light_frame && detail_pool_slot[c - chunks] >= 0)
                dp = &detail_pool[detail_pool_slot[c - chunks]];
            if (!dp) shz_xmtrx_load_3x4(&view_mat);
            for (uint32_t i = 0; i < c->vertex_count; i++) {
                float *o = &xf[i * XF_STRIDE];
                shz_vec3_t p;
                if (dp) {
                    p = shz_vec3_init(dp[i].x, dp[i].y, dp[i].z);
                    xf_out[i] = (uint8_t)dp[i].out;
                } else {
                    SHZ_PREFETCH(&src[i + 2]);
                    p = shz_xmtrx_transform_point3(shz_vec3_init(src[i].x, src[i].y, src[i].z));
                    xf_out[i] = outcode(p.x, p.y, p.z);
                }
                o[0] = p.x; o[1] = p.y; o[2] = p.z;
                o[3] = src[i].u * detail_su - fu + detail_scroll_u;
                o[4] = src[i].v * detail_sv - fv + detail_scroll_v;
                o[5] = o[6] = o[7] = detail_fade_colour(detail_fade_at(detail_fade_p, shz_vec3_magnitude(p)));
            }
            detail_xf_chunk = c;
        }
        if (lm_uv_mode) lm_layer_fill(c);   /* draw_lm_layer: the lightmap uv and gain replace the detail uv and fade */
        if (si_mode) si_fill(c);            /* draw_self_illum: the primary colour replaces the detail fade */
    } else if (world_env_mode >= 3) {   /* the glass reflection (draw_glass_chunk): 3 the sphere map, 4 the chrome matcap */
        frame_transforms += c->vertex_count;
        if (world_env_mode == 3) xform_glass_chunk(c, src, 1);
        else xform_glass_chunk(c, src, 0);
    } else if (world_env_mode == 2) {   /* the wall matcap pass (draw_world_reflections) */
        frame_transforms += c->vertex_count;
        if (env_refl == VIDEO_REFL_MEDIUM) xform_world_matcap_chunk(c, src, 1);
        else xform_world_matcap_chunk(c, src, 0);
    } else if (world_env_mode) {
        frame_transforms += c->vertex_count;
        xform_world_env_chunk(c, src);
    } else if (surf_xf_chunk == c) {   /* surf layer B: layer A's transform, colours and outcodes, with layer B's slide on the uv */
        for (uint32_t i = 0; i < c->vertex_count; i++) {
            float *o = &xf[i * XF_STRIDE];
            o[3] = src[i].u + surf_u;
            o[4] = src[i].v + surf_v;
        }
    } else {
        frame_transforms += c->vertex_count;
        const int kind = materials[c->material].kind;
        const int floor_on = flash_active();
        const bsp_world_env *wrow = water_row(c->material);
        const bsp_world_env *srow = surf_row(c->material);
        if (wrow) {
            draw_water = wrow;
            water_sky[0] = (float)((wrow->flags >> 8) & 255u) * (1.0f / 255.0f);
            water_sky[1] = (float)((wrow->flags >> 16) & 255u) * (1.0f / 255.0f);
            water_sky[2] = (float)((wrow->flags >> 24) & 255u) * (1.0f / 255.0f);
        }
        if (kind == 4 || glass_tint_on) xform_chunk(c, src, XF_GLASS, 0, 0);
        else if (wrow) xform_chunk(c, src, XF_WATER, 0, 0);
        else if (srow) xform_chunk(c, src, XF_SURF, 0, 0);
        else if (space_engine_ready && materials[c->material].shader == space_engine_shader) xform_chunk(c, src, XF_ENGINE, 0, 0);
        else if (!use_lighting) xform_chunk(c, src, XF_FLAT, 0, 0);
        else if (kind == 0 && lm_take(c)) xform_chunk(c, src, XF_FLAT, 0, 0);   /* white: draw_lm_layer lights it per pixel */
        else if (kind == 2) xform_chunk(c, src, XF_ADD, 0, 0);
        else if (kind == KIND_MULTIPLY) xform_chunk(c, src, XF_FLAT, 0, 0);   /* unlit: the texel alone scales the frame */
        else {
            const int near_sample = chunk_flash_d <= flash_sample_sq;
            if (flash.power > 0.0f && chunk_flash_d <= flash_beam_sq) {
                if (near_sample) xform_chunk(c, src, XF_BEAM, floor_on, 1);
                else xform_chunk(c, src, XF_BEAM, floor_on, 0);
            } else if (near_sample) xform_chunk(c, src, XF_LIT, floor_on, 1);
            else xform_chunk(c, src, XF_LIT, floor_on, 0);
            if (dyn_lights_on) dyn_chunk(c, src);   /* OBJECT LIGHTING value 2: the dynamic lights within reach */
        }
        if (kind == 0 && material_detail_texture && chunk_flash_d <= detail_pool_sq()) detail_store(c);
        if (srow)   /* surf layer A: the slide goes on the uv (draw_list set it) */
            for (uint32_t i = 0; i < c->vertex_count; i++) {
                xf[i * XF_STRIDE + 3] += surf_u;
                xf[i * XF_STRIDE + 4] += surf_v;
            }
        if (bsp_texanim_of && bsp_texanim_of[c->material] != TEXANIM_NONE) {   /* texture animation (texanim.h): this frame's uv transform, both lists */
            const texanim_xf_t *t = &bsp_texanim_xf[bsp_texanim_of[c->material]];
            for (uint32_t i = 0; i < c->vertex_count; i++) texanim_apply(t, &xf[i * XF_STRIDE + 3], &xf[i * XF_STRIDE + 4]);
        }
    }
    const uint16_t *idx = &indices[c->first_index];
    int cull = bsp_wound && !materials[c->material].two_sided;
    const uint8_t reject = world_env_mode >= 2 ? OUT_PLANES | OUT_DARK : OUT_PLANES;   /* the matcap and glass passes also drop a triangle that adds nothing */
    if (bsp_strips) {
        /* Strip triangle k is (s[k], s[k+1], s[k+2]), odd ones turned round. Consecutive drawn triangles that need no clipping
         * continue one PVR strip (one vertex each); a culled one ends it, one needing clip_emit is sent on its own. */
        for (uint32_t i = 0; i < c->index_count && verts_left > 6;) {
            uint32_t n = idx[i++];
            const uint16_t *st = &idx[i];
            i += n;
            if (i > c->index_count)
                break;
            int run = 0;
            for (uint32_t k = 0; k + 2 < n && verts_left > 6; k++) {
                const float *a = &xf[st[k] * XF_STRIDE], *b = &xf[st[k + 1] * XF_STRIDE], *cc = &xf[st[k + 2] * XF_STRIDE];
                uint8_t oa = xf_out[st[k]], ob = xf_out[st[k + 1]], oc = xf_out[st[k + 2]];
                if ((oa & ob & oc & reject) || (cull && ((k & 1) ? back_facing(b, a, cc) : back_facing(a, b, cc)))) {
                    if (run) { strip_end(); run = 0; }
                    continue;
                }
                if ((oa | ob | oc) & (OUT_NEAR | OUT_GUARD)) {
                    if (run) { strip_end(); run = 0; }
                    if (k & 1) clip_emit(b, a, cc); else clip_emit(a, b, cc);
                    continue;
                }
                if (!run) {
                    strip_put(a, chunk_argb(st[k]), chunk_oargb(st[k], a));
                    strip_put(b, chunk_argb(st[k + 1]), chunk_oargb(st[k + 1], b));
                    run = 1;
                }
                strip_put(cc, chunk_argb(st[k + 2]), chunk_oargb(st[k + 2], cc));
                frame_triangles++;
            }
            if (run)
                strip_end();
        }
        return;
    }
    for (uint32_t i = 0; i + 2 < c->index_count && verts_left > 6; i += 3) {
        if (xf_out[idx[i]] & xf_out[idx[i + 1]] & xf_out[idx[i + 2]] & reject)
            continue;
        if (cull && back_facing(&xf[idx[i] * XF_STRIDE], &xf[idx[i + 1] * XF_STRIDE], &xf[idx[i + 2] * XF_STRIDE]))
            continue;
        clip_emit(&xf[idx[i] * XF_STRIDE], &xf[idx[i + 1] * XF_STRIDE], &xf[idx[i + 2] * XF_STRIDE]);
    }
}

/* Per-pixel lightmap layer, TR list first (draw_list): 2 x frame x (page texel x gain) over every chunk lm_take drew white this frame
 * (src/lmlayer.h). The detail headers (make_headers detail_mul2: GEQUAL, no z write, unfogged) land it on the base pass's own pixels. */
static void draw_lm_layer(void) {
    if (!lm_uv_data || lm_list_frame != light_frame || !lm_chunk_count) return;
    uint32_t avail = verts_left > LMLAYER_VERTEX_BUDGET + 6 ? LMLAYER_VERTEX_BUDGET + 6 : verts_left;
    uint32_t held = verts_left - avail;
    verts_left = avail;
    detail_mode = 1;
    lm_uv_mode = 1;
    draw_alpha = 255;
    draw_kind = 0;
    detail_su = detail_sv = 1.0f;
    detail_scroll_u = detail_scroll_v = 0.0f;
    detail_offset_n = 0.0f;
    bump_parameters = 0;
    detail_fade_p = (detail_fade_t){ 0.0f, 0.0f };
    for (uint32_t k = 0; k < lm_chunk_count && verts_left > 6; k++) {
        const bsp_chunk *c = &chunks[lm_chunks[k]];
        gpu_texture *t = texture_for(lm_texture[c->material]);
        if (!t) continue;
        detail_xf_chunk = NULL;   /* a fresh transform and fill for every chunk */
        pvr_prim(&t->detail_mul2, sizeof(t->detail_mul2));
        draw_chunk(c);
    }
    detail_xf_chunk = NULL;
    lm_uv_mode = 0;
    detail_mode = 0;
    lm_chunk_count = lm_reserved = 0;
    verts_left += held;
}

/* Scripted camera shake (player_effects.c:900-990 player_effect_get_camera_effect_matrix, set at :672 translation, :397 rotation):
 * the effect matrix is drawn once a tick, each of roll, pitch, yaw, depth, horizontal, vertical a random in [-1, 1] times its maximum times the
 * ramped intensity that also drives the rumble. The matrix position is (x forward = vertical, y left = horizontal, z up = depth), as the source
 * assigns it. The shake moves only the view, never the aim or the collision axes. */
static float shake_translation[3], shake_rotation[3];   /* horizontal, vertical, depth in world units; yaw, pitch, roll in radians */

static float shake_random(uint32_t *seed) {
    *seed = *seed * 1664525u + 1013904223u;
    return (float)(*seed >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

/* camera_set (camera_scripting.c:277): the next pose is a cutscene camera point, reached over `ticks`. The observer eases every parameter with a
 * quintic that starts and ends at rest (camera/observer.c:540 observer_update_polynomial); from rest that is 10t^3 - 15t^4 + 6t^5. Yaw and roll go
 * the short way round. A transition of 0 ticks (or the first pose) jumps. The transition runs in whole seconds: camera_scripting.c:283 camera_time =
 * (short)transition_time / TICKS_PER_SECOND (an integer enum, cseries.h:34) is the timer (:297), so 200 ticks take 180 and camera_time (:370, timer * 30)
 * counts down from 180; under 30 ticks jumps. A word of 32768 or more is a negative short: no transition. */
static void script_camera_set(uint32_t index, float ticks) {
    if(index>=camera_point_count) return;
    ticks=ticks>0.0f && ticks<32768.0f ? (float)(((int)ticks/30)*30) : 0.0f;
    const camera_point_t *c=&camera_points[index];
    const float to[7]={c->pos[0],c->pos[1],c->pos[2],c->yaw,c->pitch,c->roll,c->fov};
    scam.rel_name=0;scam.fp_name=0;   /* an absolute camera_set ends a relative or first person one (camera_script_globals.mode = point, relative_object_index NONE) */
    memcpy(scam.to,to,sizeof(to));
    if(!scam.have || ticks<=0.0f) { memcpy(scam.cur,to,sizeof(to));scam.timer=scam.total=0.0f;scam.have=1; }
    else { memcpy(scam.from,scam.cur,sizeof(scam.from));scam.timer=scam.total=ticks*(1.0f/30.0f); }
}

static void script_camera_update(float dt) {
    if(scam.timer<=0.0f) return;
    scam.timer-=dt;
    float t=scam.timer>0.0f ? 1.0f-scam.timer/scam.total : 1.0f,k=t*t*t*(t*(t*6.0f-15.0f)+10.0f);
    for(int i=0;i<7;i++) {
        float d=scam.to[i]-scam.from[i];
        if(i==3 || i==5) d-=6.2831853f*roundf(d*(1.0f/6.2831853f));
        scam.cur[i]=scam.from[i]+d*k;
    }
    if(scam.timer<0.0f) scam.timer=0.0f;
}

static void camera_points_free(void) { free(camera_points);camera_points=NULL;camera_point_count=0; }

static void camera_points_load(const char *path) {
    camera_points_free();
    FILE *f=fopen(path,"rb");
    uint32_t head[2];
    if(!f) return;   /* missing: camera_set does nothing, the player's own view stays */
    if(fread(head,4,2,f)==2 && !memcmp(head,"DCCM",4) && head[1]<=1024) {
        camera_points=malloc((head[1]?head[1]:1)*sizeof(*camera_points));
        if(camera_points && fread(camera_points,sizeof(*camera_points),head[1],f)==head[1]) {
            camera_point_count=head[1];
            for(uint32_t i=0;i<camera_point_count;i++) {   /* the point stores OpenCE's angles (cinematic_camera_angles): the angles set_camera reads */
                float a[3];
                camera_point_t *c=&camera_points[i];
                if(c->yaw<-100.0f || c->yaw>100.0f || c->pitch<-100.0f || c->pitch>100.0f || c->roll<-100.0f || c->roll>100.0f) continue;
                cinematic_camera_angles(c->yaw,c->pitch,c->roll,a);
                c->yaw=a[0];c->pitch=a[1];c->roll=a[2];
            }
        } else camera_points_free();
    }
    fclose(f);
}

static void player_script_damage(uint32_t lower_bits, float upper);   /* CAMP_PLAYER_DAMAGE: defined with the deterministic gameplay stream below */

/* cinematic skip (work item F; OpenCE cutscene/cinematics.c:163 cinematic_skip_start / :201 cinematic_can_be_skipped, game/player_control.c:1804, main/main.c:2013 main_skip_cinematic_private):
 * skip_window = cinematic_globals->can_be_skipped, set by CAMP_CAMERA_SKIP. OpenCE reverts the game state at once when accept is pressed in the window. The port reverts through the
 * death revert's path (level_view returns 5, level_campaign restore_checkpoint), which reloads the BSP: a Dreamcast adaptation of the in-place revert. skip_saved: a checkpoint was
 * written since the window opened (the script's own game_save_totally_unsafe), so the revert goes to the right save (OpenCE has a window of a tick or two in which accept would revert to an
 * older one). skip_accept_prev: accept edge. Every revert (a skip, a retry from the pause menu, a death) sets campaign.reverted after its restore: game_state_reverted is true on the tick of ANY
 * game_state_revert (game_state.c:442), and the one script that reads it opens the window first, which clears it. */
static uint8_t skip_window, skip_saved, skip_accept_prev;

/* CAMP_PLAYER: the script's hand on the player's unit and controls. unit_set_maximum_vitality (object_initialize_vitality, damage.c:414): the
 * maximums are set and the body and shield start full (a shield maximum of 0 takes the shield away); unit_set_current_vitality
 * (unit_scripting_commands.c:46) sets each as a fraction of its maximum, never above 1. The gameplay health and shield are percentages. */
static void apply_player_event(const campaign_event_t *e) {
    static const uint8_t piece[4]={HUD_PIECE_CROSSHAIR,HUD_PIECE_HEALTH,HUD_PIECE_SHIELD,HUD_PIECE_MOTION};
    gameplay_player_t *p=&gameplay.player;
    switch(e->aux) {
    case CAMP_PLAYER_INPUT: player_input_off=!e->arg;break;
    case CAMP_PLAYER_HUD_SHOW: if(e->value!=0.0f) hud_hide&=(uint8_t)~piece[e->arg]; else hud_hide|=piece[e->arg];break;
    case CAMP_PLAYER_HUD_BLINK: if(e->value!=0.0f) hud_blink|=piece[e->arg]; else hud_blink&=(uint8_t)~piece[e->arg];break;
    case CAMP_PLAYER_MAX:
        player_max_body=e->value;player_max_shield=(float)e->arg;
        gameplay_set_player_max(&gameplay,e->value,(float)e->arg);   /* damage.c object_initialize_vitality: the pools damage divides by (sets shield_off for 0) */
        p->shield_off=e->arg==0;
        if(!p->dead) { p->health=e->value>0.0f ? 100.0f : 0.0f;p->shield=e->arg>0 ? 100.0f : 0.0f; }
        break;
    case CAMP_PLAYER_CURRENT:
        if(p->dead) break;
        p->health=player_max_body>0.0f ? (e->value>=player_max_body ? 100.0f : 100.0f*e->value/player_max_body) : 0.0f;
        p->shield=player_max_shield>0.0f ? ((float)e->arg>=player_max_shield ? 100.0f : 100.0f*(float)e->arg/player_max_shield) : 0.0f;
        break;
    case CAMP_PLAYER_INVERT_PITCH: look_invert_script=e->arg!=0;break;
    case CAMP_PLAYER_DAMAGE: player_script_damage(e->arg,e->value);break;
    case CAMP_PLAYER_RUMBLE: {
        float seconds=(float)(e->arg&0xffffu)*(1.0f/30.0f);
        if(e->arg>>16) rumble_impulse(0.0f,0.0f,0,e->value,seconds,0); else rumble_impulse(e->value,seconds,0,0.0f,0.0f,0);
        break;
    }
    }
}

/* The focal length (pixels, 320 = the half width of the 640 x 480 reference) of a cutscene / scripted camera with OpenCE's projection: main.c:1163-1167
 * set_window_camera_values gives the rasterizer the vertical field of view 2 atan(0.75 * render_camera_get_adjusted_field_of_view_tangent(fov)), that
 * tangent being tan(fov / 2) * 0.85 (render_cameras.c:298-302); render_camera_build_frustum (render_cameras.c:1165-1170) widens it by the viewport's
 * width / height, so at 4:3 the horizontal half tangent is 0.85 tan(fov / 2) and the vertical 0.75 of that. focal = 320 / (0.85 tan(fov / 2)): set_camera
 * then gives frustum_x = 0.85 tan(fov / 2) / xsq and frustum_y = 0.75 * 0.85 tan(fov / 2), the 3D resolution scaler and xsq unchanged. Cutscenes and
 * the in-level scripted camera only (the user's choice): the player's own view keeps BASE_HALF_FOV, a recorded departure. */
#define OPENCE_FOV_TANGENT_SCALE 0.85f
static float cutscene_focal(float fov) {
    shz_sincos_t sc=shz_sincosf(fov*0.5f);
    return 320.0f*sc.cos*shz_invf(OPENCE_FOV_TANGENT_SCALE*sc.sin);
}

static float shake_eye;   /* how far the camera shake moved the eye from cam (set_camera) */
static void set_camera(void) {
    frustum_x = 320.0f * shz_invf_fsrra(focal * xsq);
    frustum_y = 240.0f * shz_invf_fsrra(focal);
    shz_sincos_t y = shz_sincosf(yaw), p = shz_sincosf(pitch);
    float cy = y.cos, sy = y.sin, cp = p.cos, sp = p.sin;
    fwd_axis[0] = cp * cy; fwd_axis[1] = cp * sy; fwd_axis[2] = sp;
    right_axis[0] = sy; right_axis[1] = -cy; right_axis[2] = 0;
    up_axis[0] = -sp * cy; up_axis[1] = -sp * sy; up_axis[2] = cp;
    if(camera_roll!=0) {
        shz_sincos_t r=shz_sincosf(camera_roll);
        for(int k=0;k<3;k++) {
            float old=right_axis[k];right_axis[k]=old*r.cos+up_axis[k]*r.sin;
            up_axis[k]=up_axis[k]*r.cos-old*r.sin;
        }
    }
    shz_vec3_t eye = shz_vec3_init(cam[0], cam[1], cam[2]);
    shz_vec3_t vr = shz_vec3_init(right_axis[0], right_axis[1], right_axis[2]);
    shz_vec3_t vu = shz_vec3_init(up_axis[0], up_axis[1], up_axis[2]);
    shz_vec3_t vf = shz_vec3_init(fwd_axis[0], fwd_axis[1], fwd_axis[2]);
    float shake = rumble_scripted_scale();
    shake_eye = 0.0f;
    if(shake > 0.0f) {
        uint32_t seed = (uint32_t)(timer_ms_gettime64() * 30 / 1000) * 0x9E3779B1u;   /* one shake a tick, as on the Xbox */
        seed ^= seed >> 16; seed *= 0x7FEB352Du; seed ^= seed >> 15;
        float roll = shake_rotation[2] * shake_random(&seed) * shake;
        float pitch_s = shake_rotation[1] * shake_random(&seed) * shake;
        float yaw_s = shake_rotation[0] * shake_random(&seed) * shake;
        float depth = shake_translation[2] * shake_random(&seed) * shake;
        float horizontal = shake_translation[0] * shake_random(&seed) * shake;
        float vertical = shake_translation[1] * shake_random(&seed) * shake;
        /* the angles are fractions of a degree: first order rotations of the axes, renormalised */
        shz_vec3_t left = shz_vec3_neg(vr);
        shz_vec3_t f = shz_vec3_normalize(shz_vec3_add(shz_vec3_add(vf, shz_vec3_scale(left, yaw_s)), shz_vec3_scale(vu, pitch_s)));
        shz_vec3_t l = shz_vec3_normalize(shz_vec3_sub(left, shz_vec3_scale(vf, yaw_s)));
        shz_vec3_t u = shz_vec3_normalize(shz_vec3_sub(vu, shz_vec3_scale(vf, pitch_s)));
        u = shz_vec3_normalize(shz_vec3_add(u, shz_vec3_scale(l, roll)));
        l = shz_vec3_normalize(shz_vec3_sub(l, shz_vec3_scale(u, roll)));
        shz_vec3_t eye_shift = shz_vec3_add(shz_vec3_scale(vf, vertical), shz_vec3_add(shz_vec3_scale(left, horizontal), shz_vec3_scale(vu, depth)));
        eye = shz_vec3_add(eye, eye_shift);
        shake_eye = shz_vec3_magnitude(eye_shift);
        vf = f; vu = u; vr = shz_vec3_neg(l);
    }
    {   /* chunk_flash_d is measured from cam, the vertices from the shaken eye: widen the reach by the offset */
        float beam = FLASHLIGHT_RADIUS + shake_eye + 0.01f, near = FLASHLIGHT_NEAR + shake_eye + 0.01f;
        flash_beam_sq = beam * beam;
        flash_sample_sq = near * near;
    }
    /* view = rows right, up, forward; column major 3x4 (axes images, then the position) */
    float *e = view_mat.elem;
    e[0] = vr.x; e[1] = vu.x; e[2] = vf.x;
    e[3] = vr.y; e[4] = vu.y; e[5] = vf.y;
    e[6] = vr.z; e[7] = vu.z; e[8] = vf.z;
    shz_vec3_t shift = shz_vec3_neg(shz_vec3_dot3(eye, vr, vu, vf));
    e[9] = shift.x; e[10] = shift.y; e[11] = shift.z;
}


/* ---- placed models, rest pose (tools/assets/convert_models.py, convert_placements.py) ---- */
/* MODEL_FAR and CARD_FAR are the base ranges times the VIDEO draw distance (video_apply_options). */
#define MODEL_FAR_BASE 15.0f
static float model_far = MODEL_FAR_BASE;
#define MODEL_FAR model_far
#define MODEL_LOD_PIXELS 48.0f    /* an object whose bounding radius is under this many pixels on screen uses its far version */
#define MODEL_ANIM_FAR 22.0f   /* animated bipeds beyond this stay in the bind pose */
/* Impostor cards (impostor.c, docs/IMPOSTORS.md): an object with one is drawn out to the far plane instead of MODEL_FAR, as a
 * card once it is small on screen, past MODEL_FAR, or behind the objects that spent the mesh budget (impostor_choose). */
#define CARD_FAR_BASE 88.0f
static float card_far = CARD_FAR_BASE;
#define CARD_FAR card_far
/* VIDEO MORE object detail (video_apply_options): far mesh and card thresholds for impostor_choose. High is the old fixed set. */
static const impostor_detail_t *object_detail = &impostor_detail_levels[IMPOSTOR_DETAIL_LEVELS - 1];
#define CARD_BIAS 0.5f   /* cards are pulled this much of their half size toward the eye: objects set in walls stay whole */
/* Objects are drawn before the world but may spend only this many of a list's vertices: a room of cryotubes (1600 triangles each
 * near) took the whole budget and the floor, sorted last, was dropped. Nearest first; once half of it is spent the rest are drawn
 * in their far versions (a quarter of the polygons), then nothing. */
#define OBJECT_VERTEX_BUDGET (LIST_VERTEX_BUDGET * 2 / 5)
/* A cutscene character is never dropped for the object share (OpenCE renders every object in a rendered cluster; there is no vertex budget): once
 * the share is spent it keeps its far mesh while this many list vertices remain for the hangar or bridge around it. Dreamcast list: 30000 vertices
 * per frame. The remaining difference from OpenCE is the far mesh where OpenCE picks a size-based LOD, and a drop only when the list is that full. */
#define CINEMA_WORLD_RESERVE (LIST_VERTEX_BUDGET * 3 / 10)
/* LOD pressure: when the opaque list ran out, or used more than LOD_PRESSURE_ON of its budget, every object that is not a hero
 * asset (HERO_MODELS) is drawn in its far version however close it is. It stays on until the list has used under LOD_PRESSURE_OFF
 * for LOD_PRESSURE_HOLD frames in a row, so objects do not flip between versions every frame. */
#define LOD_PRESSURE_ON  (LIST_VERTEX_BUDGET * 85 / 100)
#define LOD_PRESSURE_OFF (LIST_VERTEX_BUDGET * 60 / 100)
#define LOD_PRESSURE_HOLD 60
static int lod_pressure, lod_calm_frames;
/* Character LOD (Dreamcast departure, the user's rule 2026-10-18; docs/PERF_NOTES.md): OpenCE picks a model's detail level by its projected
 * size alone (detail_cutoff_pixels). The port is CPU bound on model vertices (Boot C/D: 2.4-3.2 us each, the opening cutscene's bridge 50 ms
 * of models for 24 crewmen), so a character that is not a hero (HERO_MODELS) draws its low version past ACTOR_LOW_DISTANCE, and every such
 * character does while the last frames drew more than ACTOR_TRIS_ON triangles (until ACTOR_LOW_HOLD frames under ACTOR_TRIS_OFF).
 * The editor's per-instance LOD choice (high / low) overrides both. Gameplay and cutscenes alike. */
#define ACTOR_LOW_DISTANCE 12.0f   /* 9 first; the user moved the low version out to 12 wu after seeing it close up */
#define ACTOR_TRIS_ON 5000u
#define ACTOR_TRIS_OFF 4000u
#define ACTOR_LOW_HOLD 30
static int actor_tris_low, actor_tris_calm;
static uint32_t last_frame_tris;
/* Hero assets keep their near version under pressure (the first-person gun and hands are drawn apart and never switch). */
#define CHIEF_MODEL_NAME "characters\\cyborg\\cyborg"
static const char *const HERO_MODELS[] = {
    "characters\\cortana\\cortana", "characters\\captain\\captain", CHIEF_MODEL_NAME,
    "scenery\\halo\\halo",
};
/* Shadow volume heroes (draw_shadow_volumes, CE fidelity plan item 7a): Keyes is characters\captain\captain; Johnson is characters\marine_armored\
 * marine_armored with placement variant 100 (tools/assets/build_cinematics.py: OpenCE objects.c variant_number, the sgt_johnson permutations). */
static uint8_t shadow_hero_kind(const char *name) {
    if (!name) return 0;
    if (!strcmp(name, "characters\\captain\\captain")) return 1;
    return !strcmp(name, "characters\\marine_armored\\marine_armored") ? 2 : 0;
}

/* Model part flag (convert_models.py CINEMATIC_ONLY): drawn in cutscenes only. OpenCE models.c draws every part of the chosen
 * detail level; the port drops the Chief baked into every a10 cryotube in gameplay, where he is never in one and eight tubes in a
 * room spent the object vertex budget on him. */
#define PART_CINEMATIC_ONLY 0x8000u

typedef struct motion_card {
    struct motion_card *next;
    unsigned clip;
    uint8_t *data;
    impostor_motion_t motion;
    pvr_ptr_t mem;
    pvr_poly_hdr_t hdr;
    uint32_t bytes, metadata_bytes;
    uint8_t *tex_ram;   /* lazy card (Cortana's): the texture stays in RAM and is copied into the model's one VRAM slot while its clip plays */
    uint8_t lazy;
} motion_card_t;

/* DCMD v2 detail table (convert_models.py detail_entry; docs/DETAIL_MAPS.md): one per shader, resolved at load. OpenCE
 * rasterizer_xbox_models.c:214-252 draws a soso shader's detail map in the model pass, uv = the map-scaled base uv times
 * (detail_map_scale, detail_map_scale * v_scale) (:2107-2109); su / sv fold the shader's map scale in, so the runtime takes the
 * base uv it already draws times su / sv. Only eligible entries (kind 0, 2ab or ab, no mask) get a pak entry; the one masked case is
 * the Chief's armor (convert_models.py MASKED_DETAIL_MODELS: mask 1 / 2, the multipurpose RED, fitted per vertex in the pad byte). */
/* DCMD shader flag bit 2: a part-less shader whose bitmap is the model's scrolling code rain tile (tools/assets/h2_cortana.py, custom_models.build_blob
 * extras). Cortana only: draw_part sends her additive parts a second time under it (rain_replay). Bits 0 / 1: two sided / numeric digits. */
#define MODEL_SHADER_RAIN 4u
#define MODEL_DETAIL_ENTRY 20          /* "<I3fBBH": tag, su, sv, far_sq, func, mask, flags */
#define MODEL_DETAIL_ELIGIBLE 1        /* flags bit 0 */
#define MODEL_DETAIL_MASK_RED_INVERSE 1   /* ShaderModelDetailMask "reflection mask inverse": 1 - RED */
#define MODEL_DETAIL_MASK_RED 2           /* "reflection mask": RED (rasterizer_xbox_models.c:750-756, R1 = multipurpose RED) */
typedef struct { int tex; float su, sv, far_sq; uint8_t func, mask; } model_detail_t;

/* DCMD env record (convert_models.py + tools/assets/env_reflect.py ENV_ENTRY, header @80 env_off / @84 env_count, ENV_ENTRY_BYTES each): the Chief
 * visor's OpenCE shader_model reflection (src/env_reflect.h). tex: pak entry of the SPHERE MAP baked from the shader's cube map (-1 none). The
 * mask is each vertex's pad byte (byte 15 of the 24 byte vertex). */
typedef struct { int tex, mask; float perp_tint[3], perp_brightness, para_tint[3], para_brightness, falloff, cutoff, mask_scale; uint8_t min_level, glass; uint32_t tint; } model_env_t;   /* mask: ENV_LEVEL_RING's mask entry, else -1; glass: an ENV_LEVEL_GLASS record, tint its tint pass 0xBBGGRR | 1 << 24 (0 none) */
/* The sphere map pak entry of a shader's reflection, or -1 when `level` does not draw it (the armor's needs ENV_LEVEL_FULL, env_levels.h). */
static inline int env_texture(const model_env_t *ev, unsigned level) { return env_level_draws(level, ev->min_level) ? ev->tex : -1; }

typedef struct {
    uint8_t *data;
    uint16_t nodes, markers, regions, perms, shaders, geoms, parts;
    uint32_t off[9];            /* nodes, regions, perms, markers, shaders, geoms, parts, vertices, indices */
    float uscale, vscale, radius, lo[3], hi[3];
    uint32_t tag;
    int *tex;                   /* pak entry per shader, -1 none */
    uint8_t *kind;              /* per shader: 0 opaque, else blended */
    uint8_t *cull;              /* per shader: back faces culled (model version 1 and the shader not two sided) */
    uint8_t *num_limit;         /* per shader: numeric counter limit of a digit display (weapon ammo / compass), 0 none */
    uint8_t *num_digit;         /* per shader: its digit position (the shader permutation) */
    uint32_t *num_base;         /* per shader: the digit bitmap tag, one bitmap per digit */
    uint8_t *num_frames;        /* per shader: the bitmaps of num_base (load time scan; the pak lists them contiguous, in data index order) */
    int *num_first;             /* per shader: pak entry of the first of them */
    model_detail_t *detail;     /* per shader detail layer (tex -1: none); NULL for v1 blobs and models without an eligible one */
    model_env_t *env;           /* per shader reflection (tex -1: none); NULL for blobs without the env table (every pak built before it) */
    model_tier_t tier;          /* hero detail tiers (model_tier.h: the Chief, his hands) inside data; rows NULL none. Mesh copies share it */
    uint8_t has_env;            /* some shader has one: the translucent pass visits the model to draw its reflection pass */
    uint8_t has_sheen;          /* some shader is an enemy's sheen-only record (ENV_LEVEL_SHEEN): its near mesh gets the matcap pass (draw_matcap_part) */
    uint8_t has_glass;          /* some shader has a glass record (ENV_LEVEL_GLASS): tint and reflection passes (draw_glass_part) */
    struct graph *graph;       /* the animation graph this model's nodes are mapped onto (NULL: no animations) */
    rig_t *rig;
    uint8_t *cinema_blob;       /* source cutscene clips, separate from gameplay idle graph */
    uint32_t cinema_crc;
    uint32_t model_crc;
    anim_set_t cinema_set;
    rig_t *cinema_rig;
    int idle;                   /* animation index of the standing idle, -1 none */
    int move;                   /* matching seat/weapon move-front, -1 none */
    int16_t device_position_anim, device_power_anim, mouth_anim;   /* DCDV machine overlays; DCMA stand-seat mouth overlay */
    uint8_t has_opaque, has_translucent;   /* some shader of each kind: a pass without parts is skipped */
    uint8_t hero;               /* one of HERO_MODELS: keeps its near version under LOD pressure */
    uint8_t chief;              /* characters\\cyborg\\cyborg: Performance cutscenes use the far mesh only past 12 wu */
    uint8_t distant;            /* Halo: space-scale geometry, no port distance cutoff */
    uint8_t cortana;            /* additive hologram keeps its source colour */
    int rain_tex;               /* Cortana's code rain tile: the pak entry of the model's shader flagged MODEL_SHADER_RAIN (no parts), -1 none */
    uint8_t holo;               /* Cortana's chip stand and hologram effects: self-lit additive parts fade and flicker (holo_flicker) */
    uint8_t character;          /* character model; cutscenes keep its mesh */
    uint8_t shadow_hero;        /* shadow_hero_kind: 1 Keyes (the captain), 2 marine_armored (Johnson with placement variant 100); the Chief is m->chief */
    uint8_t card_tried;         /* impostors.pak looked up (load_cards) */
    uint8_t card_only;          /* has a cutscene atlas row; failed upload cannot fall back to a mesh */
    uint8_t far_card;           /* gameplay far scenery of this model: its card stands in past the mesh reach (far_scenery) */
    uint8_t cinematic_card_requested; /* explicit actor card override from the editor */
    uint8_t cinematic_mesh_requested; /* another actor with the same model still needs its mesh */
    uint8_t placement_card;     /* some .pl placement (byte 29 == 2) asks for a card */
    uint8_t placement_mesh;     /* some .pl placement of the model keeps its mesh (byte 29 != 2) */
    uint8_t card_fail;          /* IMPOSTOR_ATLAS_* reason the static atlas is not resident (load_cards) */
    uint8_t card_degraded;      /* card request unsatisfied: its placements draw as meshes (resolve_card_requests) */
    uint8_t movie_star_model;   /* some source actor of this type calls object_beautify; reserve its mesh textures */
    uint8_t scene_actor_model;  /* source cutscene actor, ahead of incidental BSP props in the card budget */
    uint8_t cinema_invisible;   /* this cutscene BSP hides every actor and .pl row of it (dce-map-editor 'Hide in cutscene'): no texture, no card */
    impostor_t *card;           /* baked views (impostor.c); NULL: no card, the mesh rules alone */
    pvr_ptr_t card_mem;         /* its atlas in VRAM, card_bytes long */
    uint32_t card_bytes;
    pvr_poly_hdr_t card_hdr;    /* translucent list, blended */
    motion_card_t *motion_cards;
    pvr_ptr_t motion_slot;      /* the one VRAM atlas slot lazy clip cards share (Cortana: 5 clips of 352 KB would not all fit next to the reserve) */
    uint32_t motion_slot_bytes;
    struct motion_card *motion_slot_owner;
    uint8_t motion_tried;
    uint8_t machine;            /* a device machine (door, gate, lift ...: a placement of kind 5): always a mesh, never a card */
    uint8_t shared_mesh;        /* a copy of another model's mesh (the first person hands of the other weapons): only its rig is its own */
    uint8_t held_card;          /* gameplay: an armed actor of this BSP holds this weapon model (its atlas is made resident) */
    uint8_t hand_ok, hand_node; /* an actor variant's hand marker resolved on this model: its node and bind[node] * marker */
    anim_mat_t hand_local;
    int16_t stance_idle[WPN_TYPES + 1], stance_move[WPN_TYPES + 1];   /* per weapon kind, [WPN_TYPES] unarmed; -1: idle/move */
    /* WP7b: the move-back / move-left / move-right clips in the same seat and weapon class (anim_find_related on the stance idle, units.c
     * unit_animation_set_state), [0] back, [1] left, [2] right; -1: the actor keeps move-front. stance_dir per weapon kind like stance_move. */
    int16_t move_dir_clip[3], stance_dir[WPN_TYPES + 1][3];
    /* model_bounds.h: per node a model space sphere over the vertices it moves, per part the set of nodes its vertices touch, and the union (0: no bound, never
     * culled). Built in load_model; a shared mesh copy points at the same tables (free_model leaves them to the owner). */
    float *node_c, *node_r;
    uint64_t *part_nodes, cull_nodes;
    /* DCMD v3 texture animation (texanim.h, load_model_texanim): records, per shader the record index (TEXANIM_NONE none), the object's function
     * header and definitions (the sources A..D out). NULL: none. A shared mesh copy points at the owner's (free_model leaves them to it). */
    texanim_rec_t *ta;
    uint8_t *ta_of;
    objfunc_def_t *ta_fn;
    texanim_model_hdr_t ta_hdr;
} model_t;
/* An antr graph from anims.pak, shared by every model over it (a biped and its twin, the gun and the hands). */
/* damage: the graph's DCDA row (unit damage table, ping and death clips, thresholds; anims.pak ANIM_DAMAGE_KEY | antr, M4), kept resident
 * in damage_blob (anim_damage_t points into it); has_damage 0: no row, the biped keeps the old death (rolled idle that vanishes). */
/* fire_blob / fire_size: the graph's DCFA row (the weapon overlays by weapon label: fire-1, fire-2, charged, chamber; anims.pak ANIM_FIRE_KEY |
 * antr, M4 fire overlay), resident for anim_fire_find / anim_fire_pick; NULL: no row, no actor of this graph shows a fire overlay.
 * melee_blob / melee_size: its DCMC row (the melee attack clip by weapon label, ANIM_MELEE_KEY | antr, AI melee animation), resident for
 * anim_melee_find at each swing; NULL: no row (a map that does not port the AI melee clips), the swing is gameplay.c's timer alone. */
typedef struct graph { uint32_t tag; uint8_t *blob; anim_set_t set; uint8_t *damage_blob; anim_damage_t damage; int has_damage; uint8_t *fire_blob; uint32_t fire_size; uint8_t *melee_blob; uint32_t melee_size; } graph_t;
#define MAX_GRAPHS 48   /* a10 + machine graphs + one first person graph per weapon kind: the largest anims.pak (d40) holds 28 + 5 graphs in all */
typedef struct { uint16_t model; int16_t cluster, device, actor, variant, script_name; uint8_t hidden, kind, cinema_anim, movie_star, non_speaking, representation, absent, corpse, vehicle, seated, lod, script_manual; uint16_t cull; uint32_t reach[8]; float pos[3], r[9], scale, mouth_aperture; animator_t anim; } placement_t;   /* corpse: corpse_pool slot + 1 (M4), 0 none; script_name: named static scenario object (one per .pl row, assign_script_names), script_manual: that object is 'not automatic'; an actor placement (actor >= 0) is posed from its gameplay animator, not from anim; vehicle: vehicles.v[] slot + 1 of a gameplay vehicle (P-B3), posed by pose_vehicle; seated: the Chief drawn in a vehicle seat (anim = the seat idle, never the bind pose at range) */
/* placement_t.lod: the dce-map-editor per-instance LOD choice (0 auto: the character LOD rule; 1 high: never lowered by it; 2 low). */
enum { PLACEMENT_LOD_AUTO, PLACEMENT_LOD_HIGH, PLACEMENT_LOD_LOW };
static inline int placement_lod(const placement_t *pl) { return pl->lod <= PLACEMENT_LOD_LOW ? pl->lod : PLACEMENT_LOD_AUTO; }

static model_t *models;
static FILE *model_pak;
static uint32_t *model_index;
static uint32_t model_index_count;
static model_t *viewmodel;   /* first-person pistol, one of models[] */
static model_t *armsmodel;   /* first-person hands, animated by the pistol's graph */
#define FP_KINDS WPN_TYPES      /* first-person rigs loaded: every kind the map's weapons.bin lists with a first person model */
#define MODEL_EXTRA (2 * FP_KINDS)   /* first-person weapons and their separately mapped hands */
static model_t *gun_models[WPN_TYPES], *hand_models[WPN_TYPES];
_Static_assert(WPN_TYPES == GP_WEAPON_KINDS, "gameplay pickups are indexed by weapon kind");
/* weapons.bin (v4) lists all eight kinds; the player plays them all since W7 (inventory, projectile pool, first-person rigs:
 * docs/plans/weapons/SPEC.md W2-W7). Actors carry all eight (hitscan data). */
#define WPN_PLAYABLE WPN_TYPES   /* all eight are playable since W7 */
/* Held weapons (docs/IMPOSTORS.md): each weapon kind's third person model as actors carry it (-1 none in this BSP), and this
 * frame's held cards, captured by the opaque model pass at the actor's hand, drawn on the translucent list. */
static int16_t held_models[WPN_TYPES] = { -1, -1, -1, -1, -1, -1, -1, -1 };   /* one -1 per kind (WPN_TYPES 8) */
_Static_assert(WPN_TYPES == 8, "held_models initializer lists one -1 per weapon kind");
/* A thrown grenade is a card of its equipment model (weapon_grenade()->model, docs/IMPOSTORS.md grenades), -1 none: the old dark ball / blue glow stays. */
static int16_t grenade_models[2] = { -1, -1 };
typedef struct { uint16_t model; float pos[3], r[9]; } held_card_t;
static held_card_t held_cards[GP_MAX_ACTORS + GP_MAX_PICKUPS];   /* the actors' weapons, then the dropped ones (draw_held_cards) */
static uint32_t held_count;
static uint32_t model_count;
static uint32_t model_capacity,placement_capacity;
static placement_t *placements;
static uint32_t placement_count;
static uint32_t static_placement_count;
static chunk_key_t *placement_order;   /* this pass's candidate objects, nearest first */
static uint16_t *card_queue;           /* this frame's objects drawn as cards (opaque pass decides, translucent list draws) */
static uint8_t *placement_card;        /* per placement: a card this frame, so the translucent pass skips its mesh parts */
/* per placement: the opaque pass drew its near mesh and it takes the enemy matcap (draw_models): 1..MATCAP_SKIN_SLOTS its pose in matcap_skin (the
 * translucent pass copies it, no second pose_actor), MATCAP_POSE_AGAIN posed again, 0 no matcap pass */
#define MATCAP_SKIN_SLOTS 8
#define MATCAP_POSE_AGAIN 255
static uint8_t *placement_matcap;
static anim_mat_t matcap_skin[MATCAP_SKIN_SLOTS][ANIM_MAX_NODES];
static unsigned matcap_skin_used;
/* Per placement: its object lighting (render_objects.c object_render_state: desired + smoothed) and its shadow's last ray (placement_lighting,
 * draw_shadows). frame: light_frame of the last update (the two passes of a frame share it). */
typedef struct {
    objlight_state_t st;
    objlight_lighting_t desired;
    float centre[3];
    uint32_t frame, tick;
    float ray_centre[3], ray_dir[3], hit[3], normal[3], fraction;
    uint8_t ray_valid, ray_hit;
} placement_light_t;
static placement_light_t *placement_light;
static uint32_t light_frame = 1;
static uint32_t card_count;
/* Object detail (draw_detail): placements the opaque model pass drew whole as unposed meshes within the detail distance, nearest
 * first, with the LOD it drew. draw_detail lays the detail layers over exactly those parts (same draw_part, same z). */
#define MODEL_DETAIL_MAX 64
#define MODEL_DETAIL_VERTEX_BUDGET 3000   /* TR list vertices object detail may spend, ahead of the BSP detail */
/* The Chief's detail (VIDEO OBJECTS ARMOUR DETAIL; OpenCE draws it on every soso pass, rasterizer_xbox_models.c:2300-2330): a posed body
 * queues its pose too (draw_detail rebuilds draw_ctx from the copy: the opaque pass's matrices, so the same z), and the first person hands
 * are laid again from fp_skin_arms. The two go first, inside HERO_DETAIL_VERTEX_BUDGET, on top of the scenery and BSP shares (Dreamcast
 * vertex budget: the detail pass sends three vertices per triangle; the Xtreme Chief faces ~1000 triangles at the camera). */
#define MODEL_DETAIL_SKIN_SLOTS 2
#define HERO_DETAIL_VERTEX_BUDGET 4000
typedef struct { uint16_t placement; uint8_t lod, skin, tier; float near_sq; } model_detail_queue_t;   /* skin: 0 bind pose, else model_detail_skin slot + 1; tier: the draw_tier it drew */
static model_detail_queue_t model_detail_queue[MODEL_DETAIL_MAX];
static uint32_t model_detail_count;
static anim_mat_t model_detail_skin[MODEL_DETAIL_SKIN_SLOTS][ANIM_MAX_NODES];
static uint32_t model_detail_skin_used;
static int armour_detail = 1;   /* VIDEO ARMOUR DETAIL (video_apply_options): the Chief's and his hands' detail layer */
static int fp_arms_detail;      /* draw_viewmodel's opaque pass drew the hands this frame (draw_hero_detail lays them again) */
static uint32_t prof_hero_detail, hero_detail_f;   /* VERBOSE DRAW chief: TR list vertices the Chief's detail layer sent */
/* The farthest any of a model's layers draws (squared): its converter far_sq, where the Xbox mips are grey (convert_bsp.detail_far). */
static float model_detail_reach_sq(const model_t *m) {
    float r = 0.0f;
    for (unsigned i = 0; m->detail && i < m->shaders; i++)
        if (m->detail[i].tex >= 0 && m->detail[i].far_sq > r) r = m->detail[i].far_sq;
    return r;
}
static float model_detail_near_sq;   /* the placement being drawn: squared distance to its bounding sphere (per-shader far_sq cut) */
/* Object shadows (shadow.h, draw_shadows): the opaque model pass queues the casters it draws, nearest first, at most shadow_cap
 * (VIDEO MORE OBJECT SHADOWS). OpenCE has no cap (render_object_shadows over every rendered object); the cap is the Dreamcast's
 * per-frame trace and fill budget. diameter: OpenCE's level of detail pixels (the projected bounding sphere diameter). */
#define SHADOW_QUEUE 16
typedef struct { uint16_t placement; float dist2, diameter; uint8_t volume; } shadow_queue_t;   /* volume: 1 a caster prism drew (no disc), 2 a hero's limbs drew (a wider, fainter disc) */
#define HERO_BLOB_SCALE 1.3f       /* the hero's soft rim blob: 1.3 x the round shadow's radius ... */
#define HERO_BLOB_INTENSITY 0.55f  /* ... at 0.55 of its darkness, so the hard limbs stay the darkest part */
static shadow_queue_t shadow_queue[SHADOW_QUEUE];
static uint32_t shadow_count;
static void shadow_enqueue(uint32_t placement, float dist2, float diameter) {
    uint32_t cap = shadow_cap < SHADOW_QUEUE ? shadow_cap : SHADOW_QUEUE, at = shadow_count;
    while (at > 0 && shadow_queue[at - 1].dist2 > dist2) at--;
    if (at >= cap) return;   /* farther than every queued caster and the queue is full */
    uint32_t last = shadow_count < cap ? shadow_count : cap - 1;
    memmove(&shadow_queue[at + 1], &shadow_queue[at], (last - at) * sizeof(shadow_queue[0]));
    shadow_queue[at] = (shadow_queue_t){ (uint16_t)placement, dist2, diameter, 0 };
    if (shadow_count < cap) shadow_count++;
}
/* Who casts (render_objects.c:1120-1127 skips the first person camera object, a shadowless or an invisible one): Dreamcast adaptation, the
 * bodies only (characters, actors, corpses, riders) and vehicles. Static scenery and machines are left out: one footprint quad under a cryo
 * tube or a door frame reads as a stain where OpenCE's projected silhouette would not; the player's own first person body is never a placement. */
static int shadow_caster(const model_t *m, const placement_t *pl) {
    return !m->distant && !m->machine && (pl->actor >= 0 || pl->vehicle || pl->corpse || pl->seated || m->character);
}
/* Shadow volume heroes (item 7a, shadow_volume.h): limb prisms instead of one shadow, and (7b, a labelled departure: OpenCE objects never receive
 * object shadows) their own opaque parts take the cheap-shadow bit. Only where the hero is a placement: cutscenes and the seated Chief (the first
 * person Chief never is one). 16 CAST: the Chief, Keyes, Johnson; 16 VOLUME: also every speaking cutscene character (cinematic.h non_speaking).
 * Cortana never (a hologram). */
static uint8_t shadow_hero_cap, shadow_hero_seated;   /* menu.h video_shadow_heroes / video_shadow_seated of OBJECT SHADOWS (4 / 8 / 16 VOLUME) */
static int shadow_hero_of(const model_t *m, const placement_t *pl) {
    if (!shadow_volume_mode || !shadow_mod_cmd || m->cortana || !m->character || !(cinema_mode || (pl->seated && shadow_hero_seated)) || pl->corpse)
        return 0;
    if (m->chief || m->shadow_hero == 1 || (m->shadow_hero == 2 && pl->variant == 100))
        return 1;
    return shadow_volume_mode >= 2 && cinema_mode && !pl->non_speaking;
}
/* The heroes the opaque model pass drew this frame: per hero its picked node spheres (sv_pick_nodes) in VIEW space (draw_ctx.row: view x place x
 * skin), radius x |scale|. draw_shadow_volumes builds the limbs from them. */
#define SV_HEROES 16   /* 16 VOLUME; the nearest first (the opaque model pass order); the frame's SV_FRAME_TRIS still bounds what draws */
typedef struct { uint16_t placement; uint8_t count, down; float c[SV_HERO_NODES][3], r[SV_HERO_NODES]; } shadow_hero_t;   /* down: the limbs fall straight down */
/* 4 / 8 VOLUME (user ruling 2026-10-21): exactly four limbs, the head, the torso and both arms, cast straight DOWN (not along the light) so the head and
 * arms always shade the hero's own body. Node indices of Halo's biped skeleton, the same in the three heroes' tags (cyborg 1386, captain 402,
 * marine_armored 420, read with halotags): bip01 head 12, bip01 spine1 6, bip01 l upperarm 13, bip01 r upperarm 14. */
static const uint8_t sv_four_limbs[4] = { 12, 6, 13, 14 };
static shadow_hero_t shadow_heroes[SV_HEROES];
static uint32_t shadow_hero_count;

static graph_t graphs[MAX_GRAPHS];
static int graph_count;

/* ---- M4: dead bodies (docs/WEAPON_AUDIT.md M4). The pool (src/corpse.c) keeps up to 16 cosmetic bodies that outlive the gameplay actor
 * slots; it is not checkpointed (restore_checkpoint, campaign_begin_state and unload_models empty it, actor_death_reset). Per slot, level-
 * side and equally runtime only: the pose the death clip blends from (the 3 tick blend of units.c:6804) and the cached cluster reach
 * of a settled body (a moving one recomputes it every frame). corpse_frame counts sync_actor_models calls: the render frame number
 * corpse_add / corpse_mark_visible compare (a body stays "seen" CORPSE_SEEN_FRAMES frames after it was last drawn). */
static corpse_pool_t corpse_pool;
typedef struct { int16_t prev_anim; float prev_t; uint8_t ticks; } corpse_blend_t;   /* ticks: 3 for a table clip, 6 for the seat's landing-dead (a plain state change) */
static corpse_blend_t corpse_blend[CORPSE_MAX];
typedef struct { uint32_t reach[8]; int16_t cluster; uint8_t valid; } corpse_vis_t;
static corpse_vis_t corpse_vis[CORPSE_MAX];
/* The weapon overlay an actor shows (OpenCE unit.animation.overlay_action / overlay_action_animation, units.c:3517 unit_animation_start_
 * overlay_action): the fire-1 clip of its weapon label, started by the actor's shot. Level-side per actor slot, runtime only like the bodies
 * (restore_checkpoint, campaign_begin_state and unload_models clear it: actor_death_reset). id: the actor it belongs to (a reused slot
 * drops it); head: the chain head the permutation is re-picked from; clip / frame: what is shown; last: the gameplay tick the counter has
 * been advanced to; action: ANIM_OVERLAY_* (the restart priority); active 0: nothing runs (OpenCE overlay_action 0, index NONE). */
typedef struct { uint32_t id, last; int16_t head, clip, frame; uint8_t action, active; } actor_fire_t;
static actor_fire_t actor_fire[GP_MAX_ACTORS];
/* The Chief's body for the player's death (models[] index of a model over the cyborg graph 1393), -1: none, the dead camera is camera-only. */
static int player_body = -1;
static uint32_t corpse_frame;
/* Scenario bipeds placed dead (OpenCE units.c:4731 unit_place, _scenario_unit_dead_bit): campaign/bodies.bin (tools/assets/placed_bodies.py), one
 * row per body of the whole map; the rows of the loaded BSP whose model is resident are listed in placed_resident (row index, models[] index).
 * Their corpse_pool entries are made by placed_bodies_sync (apply_scripted_objects) and carry corpse_t.placed. */
typedef struct { int32_t name; uint32_t model_tag, bsp; float pos[3], yaw; uint32_t flags, graph; char pose[24]; } placed_body_row_t;
_Static_assert(sizeof(placed_body_row_t) == 60, "bodies.bin row (tools/assets/placed_bodies.py BODY_ROW)");
#define PLACED_BODY_NOT_AUTOMATIC 1u   /* flags bit 0: a script's object_create makes the body (the placement is `not placed`) */
#define PLACED_BODY_RESIDENT 24
#define PLACED_BODY_ACTOR_ID 0x20000000u   /* corpse actor_id of row i: this | i (spawn ids are < CAMPAIGN_MAX_SPAWNS) */
static placed_body_row_t *placed_body_rows;
static uint32_t placed_body_count;
typedef struct { uint16_t model, row; } placed_resident_t;
static placed_resident_t placed_resident[PLACED_BODY_RESIDENT];
static unsigned placed_resident_count;

static uint32_t card_vram;   /* bytes of impostor atlases resident */
static uint32_t motion_card_ram;
/* Release a model's static atlas and scripted clip atlases (free_model, and a degraded card request returning its VRAM
 * for the mesh textures). */
static void free_cards(model_t *m) {
    while (m->motion_cards) {
        motion_card_t *card = m->motion_cards;
        m->motion_cards = card->next;
        if (card->lazy) free(card->tex_ram);
        else { pvr_mem_free(card->mem); card_vram -= card->bytes; }
        motion_card_ram -= card->metadata_bytes;
        free(card->data); free(card);
    }
    if (m->motion_slot) { pvr_mem_free(m->motion_slot); card_vram -= m->motion_slot_bytes; m->motion_slot = NULL; m->motion_slot_bytes = 0; m->motion_slot_owner = NULL; }
    if (m->card_mem) { pvr_mem_free(m->card_mem); card_vram -= m->card_bytes; m->card_mem = NULL; m->card_bytes = 0; }
    free(m->card);
    m->card = NULL;
}

static void free_model(model_t *m) {
    if (m->shared_mesh) { free(m->rig); return; }   /* the mesh, textures and tables belong to the model it copies */
    free_cards(m);
    free(m->data); free(m->tex); free(m->kind); free(m->cull); free(m->num_limit); free(m->num_digit); free(m->num_base); free(m->num_frames); free(m->num_first); free(m->detail); free(m->env); free(m->rig); free(m->node_c); free(m->node_r); free(m->part_nodes);
    free(m->ta); free(m->ta_of); free(m->ta_fn);   /* texanim.h (load_model_texanim) */
    /* cinema_blob points into the scene-wide preload, freed after the scene. */
    free(m->cinema_rig);
}

static void close_anims(void);
static void cryo_choreo_reset(void);

static void unload_models(void) {
    cryo_choreo_reset();
    placed_resident_count = 0;   /* the bodies' models go with the BSP (actor_death_reset below empties the pool) */
    for (uint32_t i = 0; i < model_count; i++) {
        free_model(&models[i]);
    }
    actor_death_reset(1);   /* the bodies name models and graphs of this BSP; the deferred drops are spawned first */
    player_death_reset();   /* the dead camera and the revert clock die with the body model (player_body is a models[] index) */
    player_body = -1;
    for (int i = 0; i < graph_count; i++) {
        free(graphs[i].blob);
        free(graphs[i].damage_blob);
        free(graphs[i].fire_blob);
        free(graphs[i].melee_blob);
    }
    close_anims();
    if (model_pak) fclose(model_pak);
    free(model_index);
    model_pak = NULL; model_index = NULL; model_index_count = 0;
    graph_count = 0;
    free(models); free(placements); free(placement_order); free(card_queue); free(placement_card); free(placement_matcap); free(placement_light);
    models = NULL; placements = NULL; placement_order = NULL; card_queue = NULL; placement_card = NULL; placement_matcap = NULL; placement_light = NULL;
    card_count = 0;
    model_detail_count = model_detail_skin_used = 0;
    fp_arms_detail = 0;
    lod_pressure = lod_calm_frames = 0; viewmodel = armsmodel = NULL; model_count = placement_count = 0;
    memset(gun_models,0,sizeof(gun_models)); memset(hand_models,0,sizeof(hand_models));
    for(unsigned k=0;k<WPN_TYPES;k++) held_models[k]=-1;
    grenade_models[0]=grenade_models[1]=-1;
    held_count=0;
    static_placement_count=0;
    model_capacity=placement_capacity=0;
}

/* Keep shared model/sky textures, discard only outgoing BSP-only textures.
 * Incoming actor models are discovered BEFORE this sweep, so their shared
 * textures survive even when first encountered as a previous BSP material.
 * Cutscenes rebuild mesh residency after cards; keep only BSP/sky textures here. */
static void trim_scene_textures(void) {
    for (uint32_t i = 0; i < entry_count; i++) {
        uint32_t tag = entries[i].tag;
        int keep = (map_current() == MAP_A10 && (tag == 5 || tag == 7 || tag == 9 || tag == 11 || tag == 17)) ||   /* a10 space backdrop */
                   (hud_keep && hud_keep[i]) ||   /* HUD sprite bitmaps (hud_keep_upload) */
                   gsky_uses((int)i);   /* the resident sky model's textures */
        for (uint32_t j = 0; !keep && j < counts[0]; j++)
            keep = material_texture[j] == (int)i ||
                   (material_detail_texture &&
                    ((material_detail_texture[j][0] == (int)i && ((detail_layers[j*2].func & DETAIL_LAYER_BUMP) ? bump_far : detail_far) > 0.0f) ||
                     (material_detail_texture[j][1] == (int)i && ((detail_layers[j*2+1].func & DETAIL_LAYER_BUMP) ? bump_far : detail_far) > 0.0f)));
        for (uint32_t j = 0; !keep && !cinema_mode && j < model_count; j++)
            for (unsigned k = 0; !keep && k < models[j].shaders; k++)
                keep = models[j].tex[k] == (int)i || (models[j].num_limit[k] && models[j].num_base[k] == tag) ||   /* digit and compass frames stay resident: no upload burst after a trim */
                       (models[j].detail && models[j].detail[k].tex == (int)i) ||   /* DCMD v2 object detail layers */
                       (models[j].env && env_texture(&models[j].env[k], env_resident_level()) == (int)i);   /* the Chief's reflection sphere maps */
        if (!keep) {
            if (textures[i].mem) pvr_mem_free(textures[i].mem);
            memset(&textures[i], 0, sizeof(textures[i]));
        } else if (!textures[i].mem) {
            /* A previous allocation failure is not a resident texture. */
            textures[i].tried = 0;
        }
    }
}

/* DCPL byte 29: 0 default, 1 mesh, 2 card. Anything else is ignored. Default is the mesh for every kind, vehicles included
 * (OpenCE's only behaviour; Halo-64 draws vehicles as models too); 2 is the user's card choice in dce-map-editor. */
static uint8_t placement_representation(uint8_t byte) { byte &= 3u; return byte <= 2 ? byte : 0; }
/* DCPL byte 29 bits 2-3 (the profile's per-placement 'lod', tools/assets/convert_placements.py): placement_t.lod; 3 reads as auto. */
static uint8_t placement_lod_byte(uint8_t byte) { byte = (uint8_t)((byte >> 2) & 3u); return byte <= PLACEMENT_LOD_LOW ? byte : PLACEMENT_LOD_AUTO; }
/* DCPL byte 29 bit 4 (profile cutscene_hidden, tools/assets/cutscene_profiles.py PL_CUTSCENE_HIDDEN): a cutscene does not draw the row. */
#define PL_CINEMA_HIDDEN 0x10u

static void rotation(float yaw, float pitch, float roll, float *r) {
    shz_sincos_t a = shz_sincosf(yaw), b = shz_sincosf(pitch), c = shz_sincosf(roll);
    float cy = a.cos, sy = a.sin, cp = b.cos, sp = b.sin, cr = c.cos, sr = c.sin;
    /* Rz(yaw) * Ry(pitch) * Rx(roll) */
    r[0] = cy * cp; r[1] = cy * sp * sr - sy * cr; r[2] = cy * sp * cr + sy * sr;
    r[3] = sy * cp; r[4] = sy * sp * sr + cy * cr; r[5] = sy * sp * cr - cy * sr;
    r[6] = -sp;     r[7] = cp * sr;                r[8] = cp * cr;
}

/* anims.pak 'DCAP': baked skeleton animations by model tag (tools/assets/convert_anims.py). */
static FILE *anim_pak;
static uint32_t anim_count, *anim_table;   /* {model tag, offset, size} x anim_count */

static void open_anims(void) {
    if (anim_pak) return;
    uint32_t head[2];
    loading_show("Opening animation index","anims.pak");
    anim_pak = fopen(map_file("anims.pak"), "rb");
    if (!anim_pak || !read_at(anim_pak, 0, head, 8) || memcmp(head, "DCAP", 4) || head[1] > 256 ||
        !(anim_table = malloc(head[1] * 12 + 4)) || !loading_read(anim_pak, 8, anim_table, head[1] * 12)) {
        if (anim_pak) fclose(anim_pak);
        anim_pak = NULL;
        free(anim_table);
        anim_table = NULL;
        return;
    }
    anim_count = head[1];
}

static void close_anims(void) {
    if (anim_pak) fclose(anim_pak);
    free(anim_table);
    anim_pak = NULL; anim_table = NULL; anim_count = 0;
}

static const uint8_t *anim_entry(uint32_t key, uint32_t *size, uint32_t *offset) {
    for (uint32_t i = 0; anim_pak && i < anim_count; i++)
        if (anim_table[i * 3] == key) {
            *offset = anim_table[i * 3 + 1];
            *size = anim_table[i * 3 + 2];
            return (const uint8_t *)1;
        }
    return NULL;
}

#define GRAPH_KEY 0x80000000u
#define MELEE_BLOB_MAX 1024u   /* a DCMC row is 40 to 184 B on b30; convert_anims.py bake_melee writes one row per weapon class, so a bigger blob is a bad bake */
static graph_t *load_graph(uint32_t antr_tag) {
    for (int i = 0; i < graph_count; i++)
        if (graphs[i].tag == antr_tag)
            return &graphs[i];
    uint32_t size, offset;
    if (graph_count >= MAX_GRAPHS || !anim_entry(GRAPH_KEY | antr_tag, &size, &offset))
        return NULL;
    graph_t *g = &graphs[graph_count];
    g->blob = memalign(32, (size + 31) & ~31u);
    loading_show("Loading animation",asset_tag_name(antr_tag));
    if (!g->blob || !loading_read(anim_pak, offset, g->blob, size) || anim_set_init(&g->set, g->blob, size)) {
        free(g->blob);
        return NULL;
    }
    g->tag = antr_tag;
    /* M4: the DCDA row (the graph's unit damage table, tools/assets/convert_anims.py). Absent or malformed (anim_damage_init checks the
     * magic, the sizes and every clip against anim_count): has_damage stays 0 and the biped keeps the old death. The reader points into
     * the blob, so it stays resident (2.7 to 11.4 KB) until unload_models. */
    g->damage_blob = NULL;
    g->has_damage = 0;
    if (anim_entry(ANIM_DAMAGE_KEY | antr_tag, &size, &offset) && size >= 32 && size <= 65536) {
        g->damage_blob = malloc(size);
        if (g->damage_blob && loading_read(anim_pak, offset, g->damage_blob, size) &&
            anim_damage_init(&g->damage, g->damage_blob, size, g->set.anim_count) == 0)
            g->has_damage = 1;
        else {
            free(g->damage_blob);
            g->damage_blob = NULL;
        }
    }
    /* M4 fire overlay: the DCFA row (convert_anims.py bake_fire; 144 to 420 B on a10). Absent (a graph with no fire clip, or a map baked
     * before it): fire_blob stays NULL and the actors of this graph show no fire overlay, as before. anim_fire_find / anim_fire_pick read it
     * for every shot, so it stays resident until unload_models. */
    g->fire_blob = NULL;
    g->fire_size = 0;
    if (anim_entry(ANIM_FIRE_KEY | antr_tag, &size, &offset) && size >= 8 && size <= 4096) {
        g->fire_blob = malloc(size);
        if (g->fire_blob && loading_read(anim_pak, offset, g->fire_blob, size)) g->fire_size = size;
        else {
            free(g->fire_blob);
            g->fire_blob = NULL;
        }
    }
    /* AI melee animation: the DCMC row (convert_anims.py bake_melee; 40 to 184 B on b30, written only for a map that ports the AI melee clips).
     * Absent: melee_blob stays NULL and the actors of this graph play no swing clip (a map that does not port the clips). A row that is there
     * but cannot be used (outside 8 to MELEE_BLOB_MAX bytes, no memory, a failed read) is logged, never dropped silently: the same missing swing
     * would otherwise look like a map baked before DCMC. anim_melee_find validates the layout. */
    g->melee_blob = NULL;
    g->melee_size = 0;
    if (anim_entry(ANIM_MELEE_KEY | antr_tag, &size, &offset)) {
        if (size < 8 || size > MELEE_BLOB_MAX)
            printf("DCMC row of antr %lu dropped: %lu bytes, accepted 8 to %u (no melee clip for its actors)\n", (unsigned long)antr_tag,
                   (unsigned long)size, (unsigned)MELEE_BLOB_MAX);
        else {
            g->melee_blob = malloc(size);
            if (g->melee_blob && loading_read(anim_pak, offset, g->melee_blob, size)) g->melee_size = size;
            else {
                printf("DCMC row of antr %lu dropped: %s (%lu bytes)\n", (unsigned long)antr_tag, g->melee_blob ? "read failed" : "out of memory",
                       (unsigned long)size);
                free(g->melee_blob);
                g->melee_blob = NULL;
            }
        }
    }
    graph_count++;
    return g;
}

/* Attach the model's graph and skeleton map ('DCAR', see convert_anims.py) when anims.pak has them. graph_tag != UINT32_MAX names the
 * graph explicitly: the Chief's body (player_body_load) takes the rig map of its model's row but the player graph by name, because the a10
 * row of model 1386 names the empty cinematic graph 1911 (tools/assets/player_body.py). */
static void load_anims_graph(model_t *m, uint32_t key, uint32_t graph_tag) {
    uint32_t size, offset;
    uint8_t map[ANIM_MAX_NODES + 12];
    m->idle = m->move = -1;
    m->device_position_anim = m->device_power_anim = m->mouth_anim = -1;
    for (int k = 0; k <= WPN_TYPES; k++) { m->stance_idle[k] = m->stance_move[k] = -1; for (int d = 0; d < 3; d++) m->stance_dir[k][d] = -1; }
    for (int d = 0; d < 3; d++) m->move_dir_clip[d] = -1;
    if (!anim_entry(key, &size, &offset) || size > sizeof(map) || !read_at(anim_pak, offset, map, size) || memcmp(map, "DCAR", 4))
        return;
    uint32_t antr;
    uint16_t count;
    memcpy(&antr, map + 4, 4);
    memcpy(&count, map + 8, 2);
    if (graph_tag != UINT32_MAX) antr = graph_tag;
    graph_t *g = load_graph(antr);
    if (!g || count != m->nodes || count > ANIM_MAX_NODES)
        return;
    m->rig = malloc(sizeof(rig_t));
    if (!m->rig || rig_init(m->rig, m->data + m->off[0], m->nodes, map + 12)) {
        free(m->rig);
        m->rig = NULL;
        return;
    }
    m->graph = g;
    m->idle = anim_find_idle(&g->set);
    m->move = anim_find_related(&g->set, m->idle, "move-front");
    for (int d = 0; d < 3; d++) m->move_dir_clip[d] = (int16_t)anim_find_related(&g->set, m->idle, d == 0 ? "move-back" : d == 1 ? "move-left" : "move-right");
    uint8_t mouth[8];
    int16_t mouth_clip;
    if (anim_entry(ANIM_MOUTH_KEY | antr, &size, &offset) && size == sizeof(mouth) && read_at(anim_pak, offset, mouth, size) &&
        anim_mouth_find(mouth, size, &mouth_clip) == 0 && mouth_clip >= 0 && mouth_clip < g->set.anim_count)
        m->mouth_anim = mouth_clip;
    /* A machine's devices[0] position and power overlays (DCDV, OpenCE devices.c device_preprocess_node_orientations). */
    uint8_t dv[16];
    int16_t dpos, dpow;
    if (anim_entry(ANIM_DEVICE_KEY | antr, &size, &offset) && size <= sizeof(dv) && read_at(anim_pak, offset, dv, size) &&
        anim_device_find(dv, size, &dpos, &dpow) == 0) {
        if (dpos >= 0 && dpos < g->set.anim_count) m->device_position_anim = dpos;
        if (dpow >= 0 && dpow < g->set.anim_count) m->device_power_anim = dpow;
    }
    /* The stand seat's weapon class clips by weapon label (anims.pak DCWC, units.c:8151): an actor holding a rifle stands and
     * walks in the rifle class. m->idle / m->move stay the defaults (static placements, cutscenes, card bakes use them). */
    static uint8_t stance[1024];
    if (!anim_entry(ANIM_STANCE_KEY | antr, &size, &offset) || size > sizeof(stance) || !read_at(anim_pak, offset, stance, size))
        return;
    for (unsigned k = 0; k <= WPN_TYPES; k++) {
        const wpn_def_t *d = k < WPN_TYPES ? weapon_def(k) : NULL;
        if (d && d->tag == WPN_NONE) continue;   /* no such weapon in this table: its empty label is not "unarmed" */
        int16_t idle, move;
        if (anim_stance_find(stance, size, d ? d->label : "", d ? sizeof(d->label) : 0, &idle, &move) < 0) continue;
        if (idle >= 0 && idle < g->set.anim_count) m->stance_idle[k] = idle;
        if (move >= 0 && move < g->set.anim_count) m->stance_move[k] = move;
        if (idle >= 0 && idle < g->set.anim_count)
            for (int d = 0; d < 3; d++) m->stance_dir[k][d] = (int16_t)anim_find_related(&g->set, idle, d == 0 ? "move-back" : d == 1 ? "move-left" : "move-right");
    }
}

static void load_anims(model_t *m, uint32_t key) { load_anims_graph(m, key, UINT32_MAX); }

/* DCMD version 2: @72 detail_off, @76 detail_count (= shaders), MODEL_DETAIL_ENTRY bytes each. -> the per shader layers with
 * their pak entries, or NULL: a v1 blob (custom_models.py), a table out of bounds or no eligible entry, and the model draws as
 * before with no detail layer. The converter's eligibility is checked again (kind 0, the opaque pass; 2ab or ab; no mask, or the
 * vertex RED mask 1 / 2 the converter only marks eligible on the Chief). */
static model_detail_t *load_model_detail(const uint8_t *d, uint32_t size, uint16_t version, unsigned shaders, const uint8_t *kind) {
    uint32_t detail_off = 0, detail_count = 0;
    if (version >= 2 && size >= 80) {
        memcpy(&detail_off, d + 72, 4);
        memcpy(&detail_count, d + 76, 4);
    }
    if (!detail_count || detail_count != shaders || detail_off < 80 || detail_off > size ||
        (size - detail_off) / MODEL_DETAIL_ENTRY < detail_count)
        return NULL;
    model_detail_t *dt = malloc(shaders * sizeof(model_detail_t));
    int any = 0;
    for (unsigned i = 0; dt && i < shaders; i++) {
        const uint8_t *e = d + detail_off + i * MODEL_DETAIL_ENTRY;
        uint32_t tag;
        uint16_t flags;
        memcpy(&tag, e, 4);
        memcpy(&dt[i].su, e + 4, 4);
        memcpy(&dt[i].sv, e + 8, 4);
        memcpy(&dt[i].far_sq, e + 12, 4);
        dt[i].func = e[16];
        dt[i].mask = e[17];
        memcpy(&flags, e + 18, 2);
        int ok = (flags & MODEL_DETAIL_ELIGIBLE) && tag != DETAIL_NONE && dt[i].func <= DETAIL_FUNC_MUL && dt[i].mask <= MODEL_DETAIL_MASK_RED &&
                 kind[i] == 0 && dt[i].far_sq > 0.0f;
        dt[i].tex = ok ? find_entry(tag, 0) : -1;
        any |= dt[i].tex >= 0;
    }
    if (!any) { free(dt); dt = NULL; }
    return dt;
}

/* DCMD env table: @80 env_off, @84 env_count (= shaders), ENV_ENTRY_BYTES each (zero in every blob built before it: the old header padding, so an old
 * pak loads as it did). -> the per shader reflections with their pak entries, or NULL (no table, one that does not fit, nothing eligible). Checked
 * again here: an opaque shader (kind 0) with a base map, the sphere mapping, the eligible bit, and a sphere map the pak holds. */
static model_env_t *load_model_env(const uint8_t *d, uint32_t size, uint16_t version, unsigned shaders, const uint8_t *kind, const int *base_tex) {
    uint32_t env_off = 0, env_count = 0;
    if (version >= 2 && size >= 96) {
        memcpy(&env_off, d + 80, 4);
        memcpy(&env_count, d + 84, 4);
    }
    if (!env_count || env_count != shaders || env_off < 96 || (env_off & 3) || env_off > size ||
        (size - env_off) / ENV_ENTRY_BYTES < env_count)
        return NULL;
    model_env_t *et = malloc(shaders * sizeof(model_env_t));
    int any = 0;
    for (unsigned i = 0; et && i < shaders; i++) {
        const uint8_t *e = d + env_off + i * ENV_ENTRY_BYTES;
        uint32_t tag;
        uint16_t flags, mapping;
        memcpy(&tag, e, 4);
        memcpy(&flags, e + 4, 2);
        memcpy(&mapping, e + 6, 2);
        memcpy(et[i].perp_tint, e + 8, 12);
        memcpy(&et[i].perp_brightness, e + 20, 4);
        memcpy(et[i].para_tint, e + 24, 12);
        memcpy(&et[i].para_brightness, e + 36, 4);
        memcpy(&et[i].falloff, e + 40, 4);
        memcpy(&et[i].cutoff, e + 44, 4);
        memcpy(&et[i].mask_scale, e + 48, 4);
        uint32_t ext;
        memcpy(&ext, e + 52, 4);
        et[i].min_level = (uint8_t)env_record_min_level(ext);   /* 0 in every pak built before the armor: the visor, level 1 */
        /* glass (ENV_LEVEL_GLASS): any shader kind, no base map needed (sgla without a diffuse map has none); the tint pass needs no sphere map */
        et[i].glass = (ext & 255u) == ENV_LEVEL_GLASS && (flags & ENV_FLAG_ELIGIBLE) && mapping == ENV_MAPPING_SPHERE_NEG_Z;
        et[i].tint = et[i].glass && (flags & ENV_FLAG_GLASS_TINT) ? env_record_glass_tint(ext) | 1u << 24 : 0;
        int ok = et[i].glass ? tag != 0xFFFFFFFFu :
                 (flags & ENV_FLAG_ELIGIBLE) && mapping == ENV_MAPPING_SPHERE_NEG_Z && tag != 0xFFFFFFFFu && kind[i] == 0 && base_tex[i] >= 0 &&
                 et[i].mask_scale >= 0.0f && et[i].mask_scale <= 4.0f &&
                 ((ext & 255u) <= ENV_LEVELS || (ext & 255u) == ENV_LEVEL_SHEEN || (ext & 255u) == ENV_LEVEL_RING);
        et[i].tex = ok ? find_entry(tag, 0) : -1;
        et[i].mask = ok && (ext & 255u) == ENV_LEVEL_RING ? find_entry(env_record_mask_tag(ext), ENV_MASK_DATA_INDEX) : -1;
        if ((ext & 255u) == ENV_LEVEL_RING && et[i].mask < 0)
            et[i].tex = -1;   /* a bitmaps.pak without the mask: no pass */
        if (et[i].tex >= 0) {   /* a bitmaps.pak older than this models.pak holds the cube map's 64 px first face under the same tag: not a sphere map */
            const pak_texture *s = &entries[et[i].tex];
            if ((s->side != ENV_SPHERE_SIDE && s->side != ENV_SPHERE_SIDE_MAX) || s->height || s->fmt != ENV_SPHERE_FMT_565 || (s->flags & ENV_SPHERE_BAD_FLAGS))
                et[i].tex = -1;
        }
        any |= et[i].tex >= 0 || et[i].glass;
    }
    if (!any) { free(et); et = NULL; }
    return et;
}

/* DCMD v3 texanim section (tools/assets/texanim.py model_section): @96 offset, @100 record count; at the offset a 32 B header, fn_count 64 B object
 * function records, then the 80 B records. v1 / v2 blobs (custom_models.py, every model without an animated shader) have none. A section that
 * does not fit is ignored: the model draws as before. */
static void load_model_texanim(model_t *m, const uint8_t *d, uint32_t size, uint16_t version) {
    uint32_t off, count;
    if (version < 3 || size < 104) return;
    memcpy(&off, d + 96, 4);
    memcpy(&count, d + 100, 4);
    if (!count || count >= TEXANIM_NONE || off < 128 || (off & 3) || off > size || size - off < TEXANIM_MODEL_HEADER_BYTES) return;
    texanim_model_hdr_t hdr;
    memcpy(&hdr, d + off, sizeof(hdr));
    const uint32_t fns = hdr.fn_count > OBJFUNC_MAX ? OBJFUNC_MAX : hdr.fn_count;
    const uint32_t recs_at = off + TEXANIM_MODEL_HEADER_BYTES + hdr.fn_count * OBJFUNC_RECORD_BYTES;
    if (hdr.rec_count != count || recs_at > size || (size - recs_at) / TEXANIM_RECORD_BYTES < count) return;
    m->ta = malloc(count * sizeof(*m->ta));
    m->ta_of = malloc(m->shaders ? m->shaders : 1);
    m->ta_fn = malloc((fns ? fns : 1) * sizeof(*m->ta_fn));
    if (!m->ta || !m->ta_of || !m->ta_fn) {
        free(m->ta); free(m->ta_of); free(m->ta_fn);
        m->ta = NULL; m->ta_of = NULL; m->ta_fn = NULL;
        return;
    }
    memset(m->ta_of, TEXANIM_NONE, m->shaders ? m->shaders : 1);
    for (uint32_t i = 0; i < fns; i++) objfunc_def_read(d + off + TEXANIM_MODEL_HEADER_BYTES + i * OBJFUNC_RECORD_BYTES, &m->ta_fn[i]);
    for (uint32_t i = 0; i < count; i++) {
        texanim_read(d + recs_at + i * TEXANIM_RECORD_BYTES, &m->ta[i]);
        if (m->ta[i].index < m->shaders) m->ta_of[m->ta[i].index] = (uint8_t)i;
    }
    hdr.fn_count = (uint8_t)fns;
    m->ta_hdr = hdr;
}

static int load_model(model_t *m, FILE *pakf, uint32_t offset, uint32_t size) {
    m->data = memalign(32, (size + 31) & ~31u);
    if (!m->data || !loading_read(pakf, offset, m->data, size) || memcmp(m->data, "DCMD", 4))
        return -1;
    const uint8_t *d = m->data;
    m->model_crc = impostor_crc32(d, size);
    uint16_t h[8];
    memcpy(h, d + 4, sizeof(h));
    m->nodes = h[0]; m->markers = h[1]; m->regions = h[2]; m->perms = h[3]; m->shaders = h[4]; m->geoms = h[5]; m->parts = h[6];
    uint32_t vcount;
    memcpy(&vcount, d + 20, 4);
    memcpy(&m->uscale, d + 28, 4);
    memcpy(&m->vscale, d + 32, 4);
    memcpy(m->off, d + 36, sizeof(m->off));
    m->tex = malloc((m->shaders ? m->shaders : 1) * sizeof(int));
    m->kind = calloc(m->shaders ? m->shaders : 1, 1);
    m->cull = calloc(m->shaders ? m->shaders : 1, 1);
    m->num_limit = calloc(m->shaders ? m->shaders : 1, 1);
    m->num_digit = calloc(m->shaders ? m->shaders : 1, 1);
    m->num_base = calloc(m->shaders ? m->shaders : 1, sizeof(uint32_t));
    m->num_frames = calloc(m->shaders ? m->shaders : 1, 1);
    m->num_first = calloc(m->shaders ? m->shaders : 1, sizeof(int));
    if (!m->tex || !m->kind || !m->cull || !m->num_limit || !m->num_digit || !m->num_base || !m->num_frames || !m->num_first)
        return -1;
    int rain_shader = -1;
    for (unsigned i = 0; i < m->shaders; i++) {
        const uint8_t *sh = d + m->off[4] + i * 16;
        uint16_t kind, permutation;
        uint32_t base, flags;
        memcpy(&permutation, sh + 4, 2);
        memcpy(&kind, sh + 6, 2);
        memcpy(&base, sh + 8, 4);
        memcpy(&flags, sh + 12, 4);
        if ((flags & 2) && base != 0xFFFFFFFFu) {   /* numeric digits: convert_models.py shader flags */
            /* the digit bitmaps: one scan here instead of two per part per frame. Digit k must be entry first + k (the pak lists a
             * tag's bitmaps in data index order); anything else leaves the shader on its static bitmap. */
            uint32_t first = entry_count, frames = 0;
            for (uint32_t k = 0; k < entry_count; k++)
                if (entries[k].tag == base) { if (!frames) first = k; frames++; }
            int contiguous = frames > 0 && frames < 256;
            for (uint32_t d = 0; contiguous && d < frames; d++)
                contiguous = first + d < entry_count && entries[first + d].tag == base && entries[first + d].data_index == d;
            if (contiguous) {
                m->num_limit[i] = (uint8_t)(flags >> 8);
                m->num_digit[i] = (uint8_t)(permutation > 255 ? 255 : permutation);
                m->num_base[i] = base;
                m->num_frames[i] = (uint8_t)frames;
                m->num_first[i] = (int)first;
            }
        }
        m->kind[i] = kind;
        if ((flags & MODEL_SHADER_RAIN) && base != 0xFFFFFFFFu) rain_shader = find_entry(base, 0);
        m->cull[i] = h[7] >= 1 && !(flags & 1);   /* version 1: wound for back-face culling, bit 0 two sided */
        if (kind) m->has_translucent = 1; else m->has_opaque = 1;
        m->tex[i] = base == 0xFFFFFFFFu ? -1 : find_entry(base, 0);
    }
    m->rain_tex = rain_shader;
    m->detail = load_model_detail(d, size, h[7], m->shaders, m->kind);
    m->env = load_model_env(d, size, h[7], m->shaders, m->kind, m->tex);
    m->tier = model_tier_table(d, size, m->perms);
    load_model_texanim(m, d, size, h[7]);
    m->has_env = m->has_sheen = m->has_glass = 0;
    for (unsigned i = 0; m->env && i < m->shaders; i++)
        if (m->env[i].glass) {   /* glass: its own passes (draw_glass_part); the matcap colour reads the map's RAM copy, loaded now */
            m->has_glass = 1;
            if (m->env[i].tex >= 0) env_probe_for(m->env[i].tex);
        } else if (m->env[i].tex >= 0) {
            if (m->env[i].min_level == ENV_LEVEL_SHEEN) {
                m->has_sheen = 1;
                env_probe_for(m->env[i].tex);   /* the sphere map's RAM copy now (a loading screen), not on the first sight of an enemy */
            } else {
                m->has_env = 1;
                env_probe_for(m->env[i].tex);   /* the matcap (a vehicle's BASIC, an enemy's) reads the map's RAM copy: load it now, not mid drive */
            }
        }
    m->radius = 0.1f;
    for(int k=0;k<3;k++) { m->lo[k]=1e20f;m->hi[k]=-1e20f; }
    for (uint32_t i = 0; i < vcount; i++) {
        const float *v = (const float *)(d + m->off[7] + i * 24);
        float r = shz_sqrtf(shz_vec3_dot(shz_vec3_init(v[0], v[1], v[2]), shz_vec3_init(v[0], v[1], v[2])));
        if (r > m->radius) m->radius = r;
        for(int k=0;k<3;k++) { if(v[k]<m->lo[k]) m->lo[k]=v[k];if(v[k]>m->hi[k]) m->hi[k]=v[k]; }
    }
    for (unsigned g = 0; g < m->parts; g++) {
        uint32_t n;
        memcpy(&n, d + m->off[6] + g * 40 + 8, 4);
        if (n > max_part_vertices) max_part_vertices = n;
    }
    /* model_bounds.h: the posed node spheres (draw_models cull_setup). An allocation that fails leaves the model unbounded (never culled), not unloaded. */
    m->node_c = malloc((m->nodes ? m->nodes : 1) * 3 * sizeof(float));
    m->node_r = malloc((m->nodes ? m->nodes : 1) * sizeof(float));
    m->part_nodes = malloc((m->parts ? m->parts : 1) * sizeof(uint64_t));
    m->cull_nodes = 0;
    if (m->node_c && m->node_r && m->part_nodes && m->off[7] + (size_t)vcount * 24 <= size && m->off[6] + (size_t)m->parts * 40 <= size)
        m->cull_nodes = model_bounds_build(d + m->off[7], vcount, d + m->off[6], m->parts, m->nodes, m->node_c, m->node_r, m->part_nodes);
    return 0;
}

/* First-person pistol (weapons/pistol/fp/fp), drawn in bind pose in front of the camera. */
static uint32_t find_tag(const uint32_t *table, uint32_t mcount, const char *name) {
    for (uint32_t k = 0; k < mcount; k++) {
        const char *n = asset_tag_name(table[k * 3]);
        if (n && !strcmp(n, name))
            return k;
    }
    return mcount;
}

static model_t *load_slot(FILE *pakf, const uint32_t *table, uint32_t slot, uint32_t anim_key);
static int model_marker(const model_t *m, const char *name, int variant, unsigned *node, anim_mat_t *local);
static void model_node_bind(const model_t *m, unsigned node, anim_mat_t *out);
static void placement_matrix(const placement_t *pl, anim_mat_t *place);

/* units.c:7639 unit_ready_desired_weapon / objects.c:3969 object_attach_to_marker for a spawn: the variant's weapon goes in the
 * hand marker of its stand weapon class (weapons.bin, export_weapons.py). Resolves that hand on the actor model once and loads
 * the weapon's third person model, whose card (not its mesh: docs/IMPOSTORS.md held weapons) the actor will hold. */
static void hold_weapon(FILE *pakf, const uint32_t *table, uint32_t mcount, int16_t *loaded_as, model_t *m, uint32_t variant_tag) {
    const wpn_variant_t *v = weapon_variant(variant_tag);
    int k = v ? weapon_kind_for_tag(v->weapon_tag) : -1;
    if (k < 0) return;
    if (!m->hand_ok && v->hand_marker[0]) {
        unsigned node;
        anim_mat_t marker, bind;
        if (model_marker(m, v->hand_marker, 0, &node, &marker)) {
            model_node_bind(m, node, &bind);
            anim_mat_mul(&bind, &marker, &m->hand_local);
            m->hand_node = (uint8_t)node;
            m->hand_ok = 1;
        } else
            printf("Hand marker %s missing on model %lu\n", v->hand_marker, (unsigned long)m->tag);
    }
    uint32_t weapon_model = weapon_def((unsigned)k)->model_tag;
    for (uint32_t slot = 0; slot < mcount; slot++) if (table[slot * 3] == weapon_model) {
        if (loaded_as[slot] < 0) {
            model_t *w = load_slot(pakf, table, slot, weapon_model);
            if (w) loaded_as[slot] = (int16_t)(w - models);
        }
        if (loaded_as[slot] >= 0) { models[loaded_as[slot]].held_card = 1; held_models[k] = loaded_as[slot]; }
        break;
    }
}

static model_t *load_slot(FILE *pakf, const uint32_t *table, uint32_t slot, uint32_t anim_key) {
    if(!models || model_count>=model_capacity) return NULL;
    loading_show("Loading model and animation",asset_tag_name(table[slot*3]));
    model_t *m = &models[model_count];
    if (load_model(m, pakf, table[slot * 3 + 1], table[slot * 3 + 2]) < 0) {
        free_model(m);
        memset(m, 0, sizeof(model_t));
        return NULL;
    }
    load_anims(m, anim_key);
    m->tag=table[slot*3];
    const char *name = asset_tag_name(m->tag);
    for (unsigned h = 0; name && h < sizeof(HERO_MODELS) / sizeof(HERO_MODELS[0]); h++)
        if (!strcmp(name, HERO_MODELS[h])) m->hero = 1;
    m->chief = name && !strcmp(name, CHIEF_MODEL_NAME);
    m->cortana = name && !strcmp(name, "characters\\cortana\\cortana");
    m->holo = name && (!strcmp(name, "scenery\\cortana_chip\\cortana_chip") || !strcmp(name, "cinematics\\effects\\cortana effects\\cortana effects"));
    m->character = name && !strncmp(name, "characters\\", 11);
    m->shadow_hero = shadow_hero_kind(name);
    m->distant = name && !strcmp(name, "scenery\\halo\\halo");
    model_count++;
    return m;
}

/* The first-person pistol and the Chief's hands. The hands are animated by the weapon's graph: anims.pak key
 * ARMS_KEY | the weapon model's tag. */
#define ARMS_KEY 0x40000000u
static void load_viewmodel(FILE *pakf, const uint32_t *table, uint32_t mcount) {
    uint32_t hands=find_tag(table,mcount,"characters\\cyborg\\fp\\fp");
    model_t *first_hands=NULL;   /* the hands' mesh is loaded once; each weapon's hands are a copy over their own rig (W6, SPEC D5) */
    for(unsigned w=0;w<FP_KINDS;w++) {   /* weapons.bin first person model of each weapon kind */
        uint32_t gun=mcount;
        for(uint32_t k=0;k<mcount && weapon_def(w)->fp_model!=WPN_NONE;k++) if(table[k*3]==weapon_def(w)->fp_model) { gun=k;break; }
        if(gun==mcount || model_count+2>model_capacity) continue;
        gun_models[w]=load_slot(pakf,table,gun,table[gun*3]);
        if(!gun_models[w] || hands==mcount) continue;
        if(!first_hands) {
            model_t *h=load_slot(pakf,table,hands,ARMS_KEY|table[gun*3]);
            if(h && h->rig) first_hands=hand_models[w]=h;
        } else {
            model_t *c=&models[model_count];
            *c=*first_hands;
            c->shared_mesh=1;c->rig=NULL;c->graph=NULL;c->card=NULL;c->card_mem=0;c->motion_cards=NULL;c->cinema_rig=NULL;c->cinema_blob=NULL;
            load_anims(c,ARMS_KEY|table[gun*3]);
            if(c->rig) { model_count++;hand_models[w]=c; }
            else memset(c,0,sizeof(*c));
        }
    }
    viewmodel=gun_models[0];armsmodel=hand_models[0];
}

/* ---- M4 player death: the Chief's body (tools/assets/player_body.py states the contract and the cost) ----
 * OpenCE keeps the player's biped as a visible corpse that plays its death clip (units/units.c:unit_died -> player_died, 2743; the dead
 * camera orbits the body). The Dreamcast first person view has no third person Chief, so campaign gameplay loads one: model 1386 (the mode
 * tag "characters\cyborg\cyborg": 19 nodes, 1930 vertices), its animation graph 1393 by NAME (the rig map of the model's anims.pak row
 * names the empty cinematic graph 1911 on a10; load_anims_graph takes the map but not that graph), the graph's DCDA damage table (the
 * s-kill rows: cyborg hard_death_threshold is 0, so a hard kill never happens) and the Chief tint baked into the shared base bitmap.
 * RESIDENCY (decided here): with the BSP, not at PLAYER_DEAD. Cost 824 KB RAM (mesh 56,656 + graph 778,168 + DCDA 8,440 + DCWC 268 +
 * DCAR 32 B) + 7.5 KB VRAM + one of MAX_GRAPHS, under player_body.py's 1 MiB limit. Loading at the death would be one ~778 KB read on the
 * main thread inside the death tick while the soundtrack streams from the same GD-ROM (loading_read), the very frames the dead camera
 * starts easing on: a visible stall. Loaded with the BSP, the same read sits in the loading screen. HYPOTHESIS: the +0.8 MiB fits (the
 * a10b asset floor is 9.09 MiB with it); the first dev boot reads the PROFILING PEAK on a10b. Death-only graph (112 KB) is a possible
 * follow-up in convert_anims. DEPARTURE (platform): any failure (no cyborg tags, no DCDA row on a map baked before it, MAX_GRAPHS,
 * allocation) leaves player_body -1 and the death plays with the camera-only dead camera, focused on the creation eye; it is logged. */
#define PLAYER_BODY_NAME CHIEF_MODEL_NAME
static uint32_t named_tag(const char cls[4], const char *name) {
    for (uint32_t i = 0; i < asset_tag_count(); i++) {
        const char *c = asset_tag_class(i), *n = asset_tag_name(i);
        if (c && n && !memcmp(c, cls, 4) && !strcmp(n, name)) return i;   /* classes are stored reversed: "edom" mode, "rtna" antr, "dpib" bipd */
    }
    return UINT32_MAX;
}

static uint32_t player_body_bipd = UINT32_MAX;   /* the cyborg's bipd tag: its DCDA thresholds row (flags, reorient) */

static void player_body_load(FILE *pakf, const uint32_t *table, uint32_t mcount) {
    player_body = -1;
    player_body_bipd = UINT32_MAX;
    if (!campaign_mode || cinema_mode || !models || model_count >= model_capacity) return;
    uint32_t mtag = named_tag("edom", PLAYER_BODY_NAME), gtag = named_tag("rtna", PLAYER_BODY_NAME), slot = 0, size, offset;
    while (mtag != UINT32_MAX && slot < mcount && table[slot * 3] != mtag) slot++;
    const char *why = NULL;
    if (mtag == UINT32_MAX || gtag == UINT32_MAX || slot == mcount) why = "no cyborg model, graph or pak row";
    else if (!anim_entry(GRAPH_KEY | gtag, &size, &offset) || !anim_entry(ANIM_DAMAGE_KEY | gtag, &size, &offset)) why = "no graph or damage row in anims.pak";
    if (why) { printf("Player body unavailable (%s): camera-only dead camera\n", why); return; }
    model_t *m = &models[model_count], *own = NULL;
    for (uint32_t j = 0; j < model_count; j++)
        if (models[j].tag == mtag && !models[j].shared_mesh && models[j].data) { own = &models[j]; break; }
    loading_show("Loading player body", PLAYER_BODY_NAME);
    if (own) {   /* the Chief is already placed (the same idiom as the first person hands): the mesh is shared, only the rig and graph are the body's */
        *m = *own;
        m->shared_mesh = 1; m->rig = NULL; m->graph = NULL; m->card = NULL; m->card_mem = 0; m->motion_cards = NULL;
        m->cinema_rig = NULL; m->cinema_blob = NULL;
    } else if (load_model(m, pakf, table[slot * 3 + 1], table[slot * 3 + 2]) < 0) {
        free_model(m);
        memset(m, 0, sizeof(*m));
        printf("Player body unavailable (model read): camera-only dead camera\n");
        return;
    }
    m->tag = mtag;
    m->hero = 1; m->chief = 1; m->character = 1;   /* HERO_MODELS: it keeps its near version under LOD pressure */
    m->card_tried = m->motion_tried = 1;   /* never an impostor atlas: the VRAM is the 7.5 KB texture only */
    load_anims_graph(m, mtag, gtag);
    if (!m->graph || !m->rig || !m->graph->has_damage || m->graph->tag != gtag) {
        free_model(m);
        memset(m, 0, sizeof(*m));
        printf("Player body unavailable (graph %lu, rig or damage table): camera-only dead camera\n", (unsigned long)gtag);
        return;
    }
    player_body_bipd = named_tag("dpib", PLAYER_BODY_NAME);
    player_body = (int)model_count++;
}

/* OpenCE structures.c sphere_intersects_cluster_portal: portal_door.h portal_sphere_meets (Newell's normal; the tag's plane index is not on the disc). */
static int sphere_meets_portal(const bsp_portal *pt, const float pos[3], float rad) {
    if (pt->vert_count < 3 || pt->first_vert + pt->vert_count > counts[6]) return 0;
    return portal_sphere_meets(&portal_verts[pt->first_vert * 3], pt->vert_count, pos, rad);
}

/* OpenCE structures.c structure_clusters_in_sphere: the home cluster, then through every portal the sphere meets into the
 * cluster beyond, recursively (cluster_partitions.c cluster_partition_reconnect, called from object_reconnect_to_map). An
 * object is drawn from each cluster it reaches; a wall between two clusters has no portal, so nothing leaks through it. */
static void clusters_in_sphere(int home, const float pos[3], float rad, uint32_t reach[8]) {
    uint8_t stack[256];
    int top = 0;
    memset(reach, 0, 8 * sizeof(uint32_t));
    if (home < 0 || home >= (int)counts[1] || counts[1] > 256) return;
    reach[home >> 5] |= 1u << (home & 31);
    stack[top++] = (uint8_t)home;
    while (top) {
        int ci = stack[--top];
        if (rad <= 0.0f) break;
        for (uint32_t p = 0; p < counts[5]; p++) {
            const bsp_portal *pt = &portals[p];
            int other = pt->front == ci ? pt->back : pt->back == ci ? pt->front : -1;
            if (other < 0 || other >= (int)counts[1] || (reach[other >> 5] >> (other & 31) & 1)) continue;
            if (!sphere_meets_portal(pt, pos, rad)) continue;
            reach[other >> 5] |= 1u << (other & 31);
            if (top < 256) stack[top++] = (uint8_t)other;
        }
    }
}

/* Which clusters draw this object. With the leaf table (DCLF) this is OpenCE's portal flood from the object's own cluster;
 * legacy assets, and a position outside every leaf (a dropship over the void), keep the old cluster-box overlap. */
static void placement_visibility(placement_t *p) {
    p->cluster=(int16_t)cluster_at(p->pos);
    float rad=models[p->model].radius*p->scale;
    if (leaf_clusters && p->cluster >= 0) {
        clusters_in_sphere(p->cluster, p->pos, rad, p->reach);
        return;
    }
    memset(p->reach,0,sizeof(p->reach));
    for(uint32_t c=0;c<counts[1];c++) {
        int hit=1;
        for(int k=0;k<3;k++) if(p->pos[k]+rad<cluster_lo[c][k] || p->pos[k]-rad>cluster_hi[c][k]) { hit=0;break; }
        if(hit) p->reach[c>>5]|=1u<<(c&31);
    }
}

/* Door collision: each door machine's OpenCE coll tag, baked by tools/assets/convert_door_collision.py into doorcoll.pak
 * ('DCD2' | n | n x {model tag, first part, part count} | parts x {to_node 3x4, offset, size, node, pad, lo, hi} | DCCB blobs). OpenCE collides the
 * machine's own collision model (objects collision_model; bipeds.c biped_fix_position sweeps the pill, height from
 * biped_get_physics_pill), so the gap under the half-closed gate (door blast half) is whatever the tag leaves. */
typedef struct { uint32_t tag, first, count; } door_coll_entry_t;
typedef struct { float to_node[12]; uint32_t offset, size; int32_t node; uint32_t pad; float lo[3], hi[3]; } door_coll_part_t;   /* node: the coll node = model node that moves the panel; lo/hi: bind-space bounds of its vertices */
_Static_assert(sizeof(door_coll_part_t)==88,"DCD2 part is 88 bytes");
static uint8_t *door_coll;
static const door_coll_entry_t *door_coll_entries;
static const door_coll_part_t *door_coll_parts;
static coll_model_t *door_coll_models;
static uint32_t door_coll_count;

static void door_collision_free(void) {
    free(door_coll);free(door_coll_models);
    door_coll=NULL;door_coll_models=NULL;door_coll_entries=NULL;door_coll_parts=NULL;door_coll_count=0;
}

static int door_collision_load(const char *path) {
    door_collision_free();
    FILE *f=fopen(path,"rb");
    if(!f) return -1;
    fseek(f,0,SEEK_END);long size=ftell(f);fseek(f,0,SEEK_SET);
    uint8_t *buf=size>=8?memalign(32,(size_t)size):NULL;
    uint32_t count=0,parts=0;
    int ok=buf && fread(buf,1,(size_t)size,f)==(size_t)size && !memcmp(buf,"DCD2",4);
    fclose(f);
    if(ok) { memcpy(&count,buf+4,4);ok=count<=64 && 8+(size_t)count*12<=(size_t)size; }
    if(ok) {
        const door_coll_entry_t *e=(const door_coll_entry_t *)(buf+8);
        for(uint32_t i=0;i<count;i++) if(e[i].first+e[i].count>parts) parts=e[i].first+e[i].count;
        ok=parts<=256 && 8+(size_t)count*12+(size_t)parts*sizeof(door_coll_part_t)<=(size_t)size;
    }
    coll_model_t *models=ok?calloc(parts?parts:1,sizeof(*models)):NULL;
    const door_coll_part_t *p=ok?(const door_coll_part_t *)(buf+8+count*12):NULL;
    for(uint32_t i=0;ok && i<parts;i++)
        ok=(size_t)p[i].offset+p[i].size<=(size_t)size && coll_model_parse(buf+p[i].offset,p[i].size,&models[i])==0;
    if(!ok) { free(buf);free(models);return -1; }
    door_coll=buf;door_coll_models=models;door_coll_entries=(const door_coll_entry_t *)(buf+8);
    door_coll_parts=p;door_coll_count=count;
    return 0;
}

static void add_door_boxes(const model_t *m,unsigned id,const float pos[3],const float rot[9]) {
    for(uint32_t i=0;i<door_coll_count;i++) {
        const door_coll_entry_t *e=&door_coll_entries[i];
        if(e->tag!=m->tag) continue;
        for(uint32_t j=0;j<e->count;j++) {
            const door_coll_part_t *part=&door_coll_parts[e->first+j];
            float lo[3],hi[3];   /* the node's vertex bounds (early-out only; the sweep is the coll tag's), padded like before */
            for(int k=0;k<3;k++) { lo[k]=part->lo[k]-.1f;hi[k]=part->hi[k]+.1f; }
            devices_add_model(&devices,id,pos,rot,&door_coll_models[e->first+j],part->to_node,part->node,lo,hi);
        }
        return;
    }
    devices_add(&devices,id,pos,rot,m->lo,m->hi);   /* no baked collision for this model: whole bounds, as before */
}

/* A machine model that can be posed: a device graph over exactly its nodes (convert_anims.py synthesises the graph's nodes from
 * the model's) with a position overlay. Without one the machine stays in the bind pose, as OpenCE for a graph-less door. */
static int device_posable(const model_t *m) {
    return m->graph && m->rig && m->device_position_anim >= 0 && m->graph->set.node_count == m->nodes && m->nodes <= ANIM_MAX_NODES;
}

/* OpenCE devices.c device_preprocess_node_orientations + objects.c object_compute_node_matrices: the model's default node
 * orientations (no base animation), the position overlay at frame = (reversed ? 1 - position : position) * (loops ? N : N - 1),
 * then the power overlay at N * power (always overlay_animation_apply_continuous); the position overlay uses whole frames when
 * the device's animation is not interpolated. skin[i] = model space of the bind pose -> where the machine has it. One function serves
 * drawing and collision (devices_refresh_poses). Machines never interpolate between ticks. */
static void pose_device(const model_t *m, const device_t *dev, anim_mat_t skin[]) {
    anim_orient_t o[ANIM_MAX_NODES];
    anim_mat_t world[ANIM_MAX_NODES], root;
    const anim_set_t *set = &m->graph->set;
    anim_orient_bind(m->data + m->off[0], m->nodes, o);
    int n = anim_frame_count(set, m->device_position_anim);
    if (n > 0) {
        float p = dev->dflags & DEVICE_F_REVERSED ? 1.0f - dev->position : dev->position;
        float frame = p * (float)((dev->dflags & DEVICE_F_LOOPS) ? n : n - 1);
        if (dev->dflags & DEVICE_F_DISCRETE) anim_orient_overlay(set, m->device_position_anim, (int)frame, 1.0f, o);
        else anim_orient_overlay_continuous(set, m->device_position_anim, frame, 1.0f, o);
    }
    n = m->device_power_anim >= 0 ? anim_frame_count(set, m->device_power_anim) : 0;
    if (n > 0) {
        float frame = (float)n * dev->power;
        anim_orient_overlay_continuous(set, m->device_power_anim, frame, 1.0f, o);   /* OpenCE: power is always continuous; not_interpolated gates position only */
    }
    anim_mat_identity(&root);
    anim_world(set, o, &root, world);
    rig_skin(m->rig, world, skin);
}

/* Off the bind pose: moving or open, or (with a power overlay) not fully powered. A closed, resting, powered machine is what its
 * impostor card shows. */
static int device_posed(const model_t *m, const placement_t *pl) {
    if (pl->device < 0 || !device_posable(m)) return 0;
    const device_t *dev = &devices.dev[pl->device];
    return dev->position != 0.0f || dev->position_velocity != 0.0f || (dev->power != 1.0f && m->device_power_anim >= 0);
}

/* Re-pose the collision of every bound device whose position or power changed (all: also the unchanged ones, after
 * load_models or a checkpoint restore). to_node = to_node_bind * inverse(skin of the part's node), D5. Cost: only devices
 * that moved this frame. SH4ZAM has only shz_mat4x4_inverse; skin is rigid, so its inverse is the transpose and -R^T t
 * (the rig_init rule). */
static void devices_refresh_poses(int all) {
    for(uint32_t i=0;i<placement_count;i++) {
        const placement_t *pl=&placements[i];
        if(pl->kind!=5 || pl->device<0 || pl->device>=DEVICE_NAMES) continue;
        device_t *dev=&devices.dev[pl->device];
        if(!dev->valid || !dev->bound || !(dev->changed || all)) continue;
        dev->changed=0;
        anim_mat_t skin[ANIM_MAX_NODES];
        const model_t *dm=&models[pl->model];
        if(!device_posable(dm)) continue;   /* graph-less: its collision stays at the bind pose */
        int nodes=(int)dm->nodes;
        pose_device(dm,dev,skin);
        for(unsigned b=0;b<devices.count;b++) {
            const device_box_t *box=&devices.boxes[b];
            if(box->id!=pl->device || !box->model || box->node<0 || box->node>=nodes) continue;
            const float *m=skin[box->node].elem;   /* column major: axes 0..8, position 9..11 */
            float row[12],inv[12];
            for(int r=0;r<3;r++) { for(int c=0;c<3;c++) row[r*4+c]=m[c*3+r]; row[r*4+3]=m[9+r]; }
            for(int r=0;r<3;r++) for(int c=0;c<3;c++) inv[r*4+c]=row[c*4+r];
            for(int r=0;r<3;r++) inv[r*4+3]=-(inv[r*4]*row[3]+inv[r*4+1]*row[7]+inv[r*4+2]*row[11]);
            devices_box_pose(&devices,b,inv,row);
        }
    }
}

/* object_create / object_destroy (hs_library_external.c:446, :474) on named scenario objects. campaign/objects.bin ('DCOB', count, rows of
 * name, .pl kind, model tag, position, flags; tools/assets/convert_campaign.py object_table) tells which .pl row a name is; the campaign
 * state says whether a script has created or destroyed it, else a placement exists unless it is 'not automatic' (OpenCE objects.c
 * object_new_from_scenario skips those at level load). An absent placement is not drawn, not solid and gives no pickup. */
typedef struct { uint32_t name, kind, model_tag; float pos[3]; uint32_t flags; } scripted_object_t;
static scripted_object_t *scripted_objects;
static uint32_t scripted_object_count;
static uint8_t cryo_hatch_open[CAMPAIGN_MAX_OBJECTS], cryo_exit_active[CAMPAIGN_MAX_OBJECTS], cryo_seated[CAMPAIGN_MAX_OBJECTS];
static uint32_t cryo_hatch_start[CAMPAIGN_MAX_OBJECTS], cryo_exit_start[CAMPAIGN_MAX_OBJECTS];

static void scripted_objects_free(void) { free(scripted_objects);scripted_objects=NULL;scripted_object_count=0; }

static int campaign_cryo_model(uint32_t tag) {
    const char *name=asset_tag_name(tag);
    return campaign_mode && name && !strcmp(name,"levels\\a10\\devices\\cryotube\\cryotube");
}

#define SCRIPT_MATCH_DISTANCE2 .001f   /* objects.bin and the .pl hold the same scenario position: the match is exact up to float rounding */

/* OpenCE objects.c object_new_from_scenario makes ONE object of every scenario placement, so two placements of one model at one spot are two objects:
 * the a10b command display is machine 178 (unnamed, automatic, the one the bridge shows) plus x10_display (224) and x20_display (244), neither automatic
 * nor ever created (objects.c:3927-3931); the a10 looking panels and their *_success twins; a10b pipe / pipe_x10, cortana_effect / x10_cortana_effect;
 * a10a/a10f cryotube_1 and x10_tube (2.8 cm apart). Each named object (objects.bin) claims one .pl row, the nearest free one (an exact one first; a tie
 * goes to the earlier object, then the earlier row), so a row left without a name is an unnamed placement and is always there. Run once per .pl load
 * over the static rows; apply_scripted_objects and the cryo choreography read p->script_name. Out of memory: each row takes the first object of its
 * kind, model and place, the older many to one rule. */
typedef struct { float d; uint16_t object, row; } script_pair_t;

static int script_pair_order(const void *a,const void *b) {
    const script_pair_t *x=a,*y=b;
    if(x->d!=y->d) return x->d<y->d ? -1 : 1;
    if(x->object!=y->object) return x->object<y->object ? -1 : 1;
    return (x->row>y->row)-(x->row<y->row);
}

static void assign_script_names(uint32_t count) {
    for(uint32_t i=0;i<count;i++) { placements[i].script_name=-1;placements[i].script_manual=0; }
    if(!campaign_mode || !scripted_object_count || count>65535u) return;
    uint32_t pairs=0,capacity=0;
    script_pair_t *pair=NULL;
    uint8_t *taken=calloc(scripted_object_count,1);
    int ok=taken!=NULL;
    for(uint32_t j=0;ok && j<scripted_object_count;j++) {
        const scripted_object_t *o=&scripted_objects[j];
        for(uint32_t i=0;i<count;i++) {
            const placement_t *p=&placements[i];
            if(o->kind!=p->kind || o->model_tag!=models[p->model].tag) continue;
            float dx=o->pos[0]-p->pos[0],dy=o->pos[1]-p->pos[1],dz=o->pos[2]-p->pos[2],d=dx*dx+dy*dy+dz*dz;
            if(d>SCRIPT_MATCH_DISTANCE2) continue;
            if(pairs==capacity) {
                capacity=capacity ? capacity*2 : 64;
                script_pair_t *grown=realloc(pair,capacity*sizeof(*pair));
                if(!grown) { ok=0;break; }
                pair=grown;
            }
            pair[pairs++]=(script_pair_t){d,(uint16_t)j,(uint16_t)i};
        }
    }
    if(ok) {
        qsort(pair,pairs,sizeof(*pair),script_pair_order);
        for(uint32_t k=0;k<pairs;k++) {
            placement_t *p=&placements[pair[k].row];
            const scripted_object_t *o=&scripted_objects[pair[k].object];
            if(taken[pair[k].object] || p->script_name>=0 || o->name>32767u) continue;
            taken[pair[k].object]=1;
            p->script_name=(int16_t)o->name;p->script_manual=(uint8_t)(o->flags&1);
        }
    } else {
        for(uint32_t i=0;i<count;i++) {
            placement_t *p=&placements[i];
            for(uint32_t j=0;j<scripted_object_count;j++) {
                const scripted_object_t *o=&scripted_objects[j];
                if(o->kind!=p->kind || o->model_tag!=models[p->model].tag || o->name>32767u) continue;
                float dx=o->pos[0]-p->pos[0],dy=o->pos[1]-p->pos[1],dz=o->pos[2]-p->pos[2];
                if(dx*dx+dy*dy+dz*dz>SCRIPT_MATCH_DISTANCE2) continue;
                p->script_name=(int16_t)o->name;p->script_manual=(uint8_t)(o->flags&1);
                break;
            }
        }
    }
    free(pair);free(taken);
}

static void cryo_choreo_reset(void) {
    memset(cryo_hatch_open,0,sizeof(cryo_hatch_open));
    memset(cryo_exit_active,0,sizeof(cryo_exit_active));
    memset(cryo_seated,0,sizeof(cryo_seated));
    memset(cryo_hatch_start,0,sizeof(cryo_hatch_start));
    memset(cryo_exit_start,0,sizeof(cryo_exit_start));
}

static void cryo_choreo_stop_exits(void) {
    memset(cryo_exit_active,0,sizeof(cryo_exit_active));
}

static void cryo_choreo_event(uint32_t object_name,uint32_t action) {
    if(object_name>=CAMPAIGN_MAX_OBJECTS) return;
    if(action==CAMP_CHOREO_HATCH_OPEN) {
        if(!cryo_hatch_open[object_name]) cryo_hatch_start[object_name]=gameplay.tick;
        cryo_hatch_open[object_name]=1;
    } else if(action==CAMP_CHOREO_HATCH_CLOSE) {
        cryo_hatch_open[object_name]=0;   /* the source graph has no closing clip; its closing state returns to bind pose */
    } else if(action==CAMP_CHOREO_PLAYER_ENTER) {
        cryo_seated[object_name]=1;   /* units.c unit_scripting_enter_vehicle: the Chief sits in the tube until unit_exit_vehicle */
    } else if(action==CAMP_CHOREO_PLAYER_EXIT) {
        cryo_seated[object_name]=0;
        if(!cryo_hatch_open[object_name]) {   /* unit_try_and_exit_seat opens a driver's parent when it is not already opening */
            cryo_hatch_open[object_name]=1;
            cryo_hatch_start[object_name]=gameplay.tick;
        }
        cryo_exit_active[object_name]=1;
        cryo_exit_start[object_name]=gameplay.tick;
    }
}

static void scripted_objects_load(const char *path) {
    scripted_objects_free();
    FILE *f=fopen(path,"rb");
    uint32_t head[2];
    if(!f) return;   /* missing: every placement keeps its .pl state */
    if(fread(head,4,2,f)==2 && !memcmp(head,"DCOB",4) && head[1]<=4096) {
        scripted_objects=malloc((head[1]?head[1]:1)*sizeof(*scripted_objects));
        if(scripted_objects && fread(scripted_objects,sizeof(*scripted_objects),head[1],f)==head[1]) scripted_object_count=head[1];
        else scripted_objects_free();
    }
    fclose(f);
}

/* ---- the placed-dead bodies (bodies.bin) ----
 * OpenCE objects.c object_new_from_scenario -> units.c:4731 unit_place makes a scenario biped with the dead flag a dead unit at load: the soft
 * kill row of the unit damage table for damage direction BACK (angle 0), part 0 = gut, no hard ping (current_body_damage 0), unit_ping_animation
 * 6509-6953 with no alignment vector (the placement's facing stays), the frame set to MAX(0, frame_count - 4) at once (no clip plays, no root
 * motion), weapons and equipment deleted, _object_cannot_be_garbage_bit. A `not placed` one is made by object_create (hs_library_external.c:446),
 * and setup_dead then objects_attach'es it to a marker of the lifepod and plays a custom_animation on it: tools/assets/placed_bodies.py baked
 * the marker's world transform and the clip name; the clip is used when this model's own graph is the one the script names (the pilot's
 * cinematic graph is his only graph, `death_pose`), else the kill row (the marines' x30 cinematic graph, antr 2828, is not in a30's anims.pak:
 * Dreamcast departure, one more standard dead pose for three bodies).
 * Dreamcast adaptations: the 16 slot corpse pool stands in for the object pool (placed bodies are evicted last, corpse.c); the permutation of
 * the kill row is hashed from the placement, where OpenCE draws from the game's random stream, so a body shows the same clip on every load and
 * a checkpoint restore, and the gameplay stream (gameplay.rng, the replay) is not consumed. */
static void placed_bodies_free(void) { free(placed_body_rows);placed_body_rows=NULL;placed_body_count=0;placed_resident_count=0; }

static void placed_bodies_load(const char *path) {
    placed_bodies_free();
    FILE *f=fopen(path,"rb");
    uint32_t head[2];
    if(!f) return;   /* missing: the map has no placed-dead body (a10, the Alpha maps) */
    if(fread(head,4,2,f)==2 && !memcmp(head,"DCBD",4) && head[1]<=256) {
        placed_body_rows=malloc((head[1]?head[1]:1)*sizeof(*placed_body_rows));
        if(placed_body_rows && fread(placed_body_rows,sizeof(*placed_body_rows),head[1],f)==head[1]) {
            placed_body_count=head[1];
            for(uint32_t i=0;i<placed_body_count;i++) placed_body_rows[i].pose[sizeof(placed_body_rows[i].pose)-1]=0;
        } else placed_bodies_free();
    }
    fclose(f);
}

/* The clip a placed body shows: the script's custom_animation when the model's graph is that graph and has the clip, else the kill row (-1: none). */
static int placed_body_clip(const model_t *m,const placed_body_row_t *r,uint32_t row) {
    const anim_set_t *set=&m->graph->set;
    if(r->pose[0] && r->graph!=UINT32_MAX && m->graph->tag==r->graph) {
        int clip=anim_find(set,r->pose);
        if(clip>=0) return clip;
    }
    if(!m->graph->has_damage) return -1;
    const anim_damage_t *d=&m->graph->damage;
    int head=anim_damage_head(d,ANIM_DAMAGE_SOFT_KILL,ANIM_DAMAGE_BACK,ANIM_PART_GUT);
    if(head<0) head=anim_damage_landing_dead(d);   /* units.c:6764-6810: the stand seat's landing-dead clip where the table has none */
    if(head<0) return -1;
    uint32_t h=2166136261u^row;
    const uint8_t *bytes=(const uint8_t *)r->pos;
    for(unsigned k=0;k<12;k++) h=(h^bytes[k])*16777619u;
    return anim_damage_pick(d,head,(float)(h>>8)*(1.0f/16777216.0f));
}

/* Makes the body of resident entry i if the pool does not hold it. Returns the pool slot or -1 (no clip, no room). */
static int placed_body_add(unsigned i) {
    const placed_resident_t *res=&placed_resident[i];
    const placed_body_row_t *r=&placed_body_rows[res->row];
    const model_t *m=&models[res->model];
    uint32_t id=PLACED_BODY_ACTOR_ID|res->row;
    int have=corpse_find_by_actor(&corpse_pool,id);
    if(have>=0) return have;
    if(!m->graph || !m->rig) return -1;
    int clip=placed_body_clip(m,r,res->row);
    int frames=clip>=0 ? anim_frame_count(&m->graph->set,clip) : 0;
    if(clip<0 || frames<=0) return -1;
    corpse_spawn_t s={ .model_tag=m->tag, .actor_id=id, .pos={ r->pos[0],r->pos[1],r->pos[2] }, .yaw=r->yaw, .start_tick=gameplay.tick,
                       .clip=(int16_t)clip, .clip_frames=(uint16_t)frames, .placed=1 };
    int cs=corpse_add(&corpse_pool,&s,corpse_frame);
    if(cs<0) return -1;
    corpse_blend[cs].prev_anim=-1;corpse_blend[cs].prev_t=0.0f;corpse_blend[cs].ticks=0;
    corpse_vis[cs].valid=0;
    return cs;
}

/* The bodies that exist now: an automatic one always (unless a script destroyed it), a script-created one once object_create has made it
 * (campaign_object_alive, the same bit the placements use). Idempotent: called at the BSP load, on every object event and after a checkpoint restore
 * (which emptied the pool). */
static void placed_bodies_sync(void) {
    for(unsigned i=0;i<placed_resident_count;i++) {
        const placed_body_row_t *r=&placed_body_rows[placed_resident[i].row];
        int want=r->name<0 ? 1 : campaign_object_alive(&campaign,(uint32_t)r->name,!(r->flags&PLACED_BODY_NOT_AUTOMATIC));
        if(want) placed_body_add(i);
        else {
            int have=corpse_find_by_actor(&corpse_pool,PLACED_BODY_ACTOR_ID|placed_resident[i].row);
            if(have>=0) { corpse_remove(&corpse_pool,have);corpse_vis[have].valid=0; }
        }
    }
}

static void apply_scripted_objects(void) {
    placed_bodies_sync();
    for(uint32_t i=0;i<static_placement_count;i++) {
        placement_t *p=&placements[i];
        /* the row's own object (assign_script_names): a row no named object claimed is an unnamed placement, always there */
        int absent=p->script_name>=0 && !campaign_object_alive(&campaign,(uint32_t)p->script_name,!p->script_manual);
        if(p->absent!=absent) { p->absent=(uint8_t)absent;objcoll_set_hidden_by_placement((int)i,p->hidden||p->absent); }
        if(p->kind==5 && p->device>=0) devices_set_absent(&devices,(unsigned)p->device,absent);   /* an uncreated door is not solid (OpenCE: no object) */
    }
}

/* Scenery collision (objcoll.pak, loaded per map with doorcoll.pak): one instance per scenery (.pl kind 0), control (6) and
 * light fixture (7) placement whose model has a baked coll tag, then the grid, then the coll_trace hook. A placement the pak
 * lists as 'not automatic' gets none: OpenCE objects.c object_new_from_scenario does not create it at level load, only a
 * script's object_create does (a10's door_blast_collision seals). Dreamcast gap: no object_create yet, so such a .pl row
 * stays drawn but is never solid (it would otherwise block its doorway from the start). OpenCE
 * physics/collisions.c collision_test_vector tests the structure, then objects; bipeds, line of sight and projectiles all
 * include scenery (collisions.h flags), so the hook serves player/actor movement, world_trace and hitscan alike. Machines
 * (kind 5) keep doorcoll.pak through devices_trace. Editor-disabled placements are not in the .pl at all; a hidden
 * placement is mirrored here (only pickups and cutscene stand-ins hide at run time, neither of them these kinds). */
static void apply_scripted_objects(void);
static void add_object_collision(void) {
    objcoll_clear();
    if(!objcoll_loaded()) return;
    apply_scripted_objects();   /* absent: the not automatic placements a script has not created (every placement when objects.bin is missing is present) */
    for(uint32_t i=0;i<placement_count;i++) {
        const placement_t *p=&placements[i];
        if(p->kind!=0 && p->kind!=6 && p->kind!=7) continue;
        int entry=objcoll_find_model(models[p->model].tag);
        if(entry<0) continue;   /* no coll tag: walk-through (shrubs, saplings), as in OpenCE */
        if(!scripted_object_count && objcoll_script_created(models[p->model].tag,p->pos)) continue;   /* no object table: never solid, as before */
        int instance=objcoll_add(entry,p->pos,p->r,p->scale,(int)i);
        if(instance>=0 && (p->hidden || p->absent)) objcoll_set_hidden(instance,1);
    }
    if(objcoll_count() && objcoll_build()==0) coll_set_extra(objcoll_trace);
}

/* ---- gameplay vehicles: placement and drawing (vehicles spec P-B3, docs/VEHICLES.md) ----
 * A campaign map with vehicles.bin (a30; tools/assets/export_vehicles.py) turns the scenario's vehicle placements into src/vehicle.c vehicles.
 * OpenCE: objects/objects.c object_new_from_scenario creates a placement unless it is `not placed` (a script's object_create makes it), so the
 * state is the same object-name bit the doors use (campaign_object_alive); the .pl rows of kinds 1 and 2 stay skipped (load_models). Models are
 * Halo-64's one low geometry plus a far one, never a card; they pose like a machine (pose_device) from the vehicle's own steering, ground-speed
 * and suspension overlays (units/vehicles.c vehicle_preprocess_node_orientations). The Chief sits in a seat his graph has clips for
 * (units/units.c unit_enter_seat attaches the unit to the seat marker; the idle clip is the baked seat clip).
 * Only simulated types (the Warthog) and the kinematic ones whose scripted ships have baked paths (vehpaths.bin: the Pelican since P-C2, the c_dropship since P-C3) are
 * created here: the Banshee and lifepod_entry are phase C and have no model loaded, so they cost no VRAM. */
#define VEHICLE_TYPES_MAX 12   /* CE fidelity G0: vehicle palette sizes of the vehicle maps (scnr `vehicle palette`): d40 11, b40 9, a50 / b30 7, a30 / c40 6; 8 refused d40 and b40 (== vehsound.h VEHSND_MAX_TYPES) */
#define VEHICLE_SEATS_DRAWN 8
typedef struct { uint8_t ok; uint16_t node; int16_t idle, enter, exit; anim_mat_t local; } vehicle_seat_draw_t;   /* local = bind[node] * marker; enter / exit / idle: the Chief's clips (DCVS kind 1), -1 none */
static uint8_t *vehicle_blob;
static uint8_t *vehicle_paths_blob;   /* vehpaths.bin (P-C2): the baked recording paths of the scripted ships */
static vehicle_defs_t vehicle_defs;
static int vehicle_ready;
static vehicles_t vehicles;
static uint8_t actor_vehicle[GP_MAX_ACTORS];   /* vehicle_riders_frame: vehicles.v[] slot + 1 the AI rider of this actor slot sits in, 0 on foot (OBJECT DISTANCE: the crew follows its vehicle's reach) */
static float vehicle_accum;
static int16_t vehicle_model[VEHICLE_TYPES_MAX];                                   /* models[] index per palette type, -1: not loaded in this BSP */
static vehicle_seat_draw_t vehicle_seat_draw[VEHICLE_TYPES_MAX][VEHICLE_SEATS_DRAWN];
static int vehicle_bsp = -1;
static int vehicle_preview;       /* vehicle_preview.flag next to vehicles.bin on the disc: a dev image only, see vehicles_reconcile */
static int vehicle_preview_placed;
static uint32_t vehicle_traces_frame, vehicle_tris_frame, vehicle_retry_tick;
/* driver mode (P-B4): the player's seat. cam is the seated body's eye; render() swaps in the chase camera (vehicle_view_position). */
static int player_vehicle = -1, player_seat = -1;                                   /* vehicles.v[] slot and seat (within the type) of the player, -1 on foot */
static vehicle_marker_t vehicle_seat_marker[VEHICLE_TYPES_MAX][VEHICLE_MAX_SEATS];  /* the seats' markers in the model frame, bind pose (vehicle_markers_setup) */
static vehicle_marker_t vehicle_cam_marker[VEHICLE_TYPES_MAX][VEHICLE_MAX_SEATS];   /* the seats' camera markers, ok = 0 when the seat names none */
static vehicle_control_t vehicle_ctl[VEHICLE_MAX];                                  /* this frame's driver control, indexed by vehicle slot */
static unsigned vehicle_gun_player_held;                                            /* CE fidelity G / V1: bit t = the seated player's trigger t this frame (vehicle_seated_input) */
static float vehicle_gun_player_aim[3];                                             /* his facing, the vehicle's desired aiming vector (units.c :5590) */
static void vehicle_guns_frame(float dt);                                           /* the vehicle weapons, after the vehicles ran (below, with combat_world) */
static void vehicle_runover_frame(void);                                            /* CE fidelity G / V2: the run-over (below) */
static vehicle_action_t vehicle_offer;                                              /* this frame's ENTER_VEHICLE proposal (players.c action_result) */
static float vehicle_player_last[3];
static int vehicle_player_last_valid;
static void vehicle_player_frame(float feet[3]);
static void vehicle_riders_frame(void);
static void vehicle_lost_riders(void);
static int vehicle_moving_near_player(void);
static void vehicle_player_request_exit(void);
static int vehicle_view_position(float pos[3]) __attribute__((unused));   /* the unsmoothed chase position: the host harness (tests/test_vehicle_draw.py) checks it, the picture uses chase_camera_frame */
/* P-B4 observer smoothing (chasecam.h): chase_camera_frame runs once a frame (real seconds) before render() and leaves the camera position of the chase
 * view or of the ease back to the first person view. chase_view_seated: the player is in the seat (the 70 degree field is swapped in too). */
static chasecam_t chase_cam;
static int chase_view_on, chase_view_seated;
static float chase_view_pos[3];
static void vehicle_checkpoint_eye(float eye[3]);
static void vehicle_checkpoint_save(void);
static void vehicle_checkpoint_restore(void);
static void vehicle_checkpoint_apply(void);
static int vehicle_checkpoint_pending;   /* restore_checkpoint ran: the next BSP load puts the saved table back (vehicle_models_load empties it first) */

static void vehicle_player_clear(void) {
    player_vehicle = player_seat = -1;
    vehicle_action_reset(&vehicle_offer);
    memset(vehicle_ctl, 0, sizeof(vehicle_ctl));
    vehicle_player_last_valid = 0;
    hud_game_vehicle_prompt(0, -1, -1);
}


static void vehicle_defs_free(void) {
    free(vehicle_blob);
    vehicle_blob = NULL;
    free(vehicle_paths_blob);
    vehicle_paths_blob = NULL;
    memset(&vehicle_defs, 0, sizeof(vehicle_defs));
    vehicle_ready = vehicle_preview = vehicle_preview_placed = 0;
    vehicles_init(&vehicles);
    vehicle_accum = 0.0f;
    for (int i = 0; i < VEHICLE_TYPES_MAX; i++) vehicle_model[i] = -1;
    memset(vehicle_seat_draw, 0, sizeof(vehicle_seat_draw));
    memset(vehicle_seat_marker, 0, sizeof(vehicle_seat_marker));
    memset(vehicle_cam_marker, 0, sizeof(vehicle_cam_marker));
    vehicle_player_clear();
}

/* vehicles.bin of the map (a map without VEHICLES has none: no gameplay vehicles, nothing else changes). vehicles_load refuses another version. */
static void vehicle_defs_load(const char *path, const char *preview_path, const char *paths_path) {
    vehicle_defs_free();
    FILE *f = fopen(path, "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = size >= (long)sizeof(dcvh_header_t) && size <= 256 * 1024 ? memalign(32, ((size_t)size + 31) & ~31u) : NULL;
    int ok = buf && fread(buf, 1, (size_t)size, f) == (size_t)size;
    fclose(f);
    int r = ok ? vehicles_load(&vehicle_defs, buf, (size_t)size) : VEHICLE_LOAD_NULL;
    if (r != VEHICLE_LOAD_OK || vehicle_defs.type_count > VEHICLE_TYPES_MAX) {
        printf("vehicles.bin refused (%d): no gameplay vehicles\n", r);
        free(buf);
        vehicle_defs_free();
        return;
    }
    vehicle_blob = buf;
    vehicle_ready = 1;
    vehicle_defs.seat_markers = &vehicle_seat_marker[0][0];   /* a cargo seat's pose (vehicle.c cargo_pose); filled per type by vehicle_markers_setup */
    FILE *q = fopen(paths_path, "rb");   /* P-C2: absent = the ships stay where the scenario puts them (a map without VEHICLE_PATH_OBJECTS) */
    if (q) {
        fseek(q, 0, SEEK_END);
        long psize = ftell(q);
        fseek(q, 0, SEEK_SET);
        uint8_t *pb = psize >= (long)sizeof(dcvq_header_t) && psize <= 256 * 1024 ? memalign(32, ((size_t)psize + 31) & ~31u) : NULL;
        int pok = pb && fread(pb, 1, (size_t)psize, q) == (size_t)psize;
        fclose(q);
        int pr = pok ? vehicle_paths_load(&vehicle_defs, pb, (size_t)psize) : VEHICLE_LOAD_NULL;
        if (pr != VEHICLE_LOAD_OK) { printf("vehpaths.bin refused (%d): the scripted ships stay put\n", pr); free(pb); }
        else vehicle_paths_blob = pb;
    }
    FILE *p = fopen(preview_path, "rb");   /* the marker is the file's existence; the build writes it only when asked (tools/assets/build_map.py) */
    if (p) { fclose(p); vehicle_preview = 1; printf("Vehicle preview: the Warthogs of each BSP are created at load (dev image)\n"); }
}

/* The marker table row of a vehicle model (DCMD: name[32], node s16, region u8, perm u8, rotation quat, translation, 68 B): its node and
 * the marker's local matrix. The seat rows of vehicles.bin carry this index (export_vehicles.py marker_index), so no name or permutation search. */
static int vehicle_marker(const model_t *m, int index, unsigned *node, anim_mat_t *local) {
    if (index < 0 || index >= (int)m->markers) return 0;
    const uint8_t *r = m->data + m->off[3] + (unsigned)index * 68;
    int16_t nd;
    memcpy(&nd, r + 32, 2);
    if (nd < 0 || nd >= m->nodes) return 0;
    float q[4], t[3];
    memcpy(q, r + 36, 16); memcpy(t, r + 52, 12);
    *node = (unsigned)nd;
    anim_mat_from(q, t, local);
    return 1;
}

/* A marker of the model by name (DCMD rows, case-insensitive: the seats' camera markers are named, not indexed). */
static int vehicle_marker_named(const model_t *m, const char *name, unsigned *node, anim_mat_t *local) {
    for (unsigned i = 0; i < m->markers; i++)
        if (!strncasecmp((const char *)(m->data + m->off[3] + i * 68), name, 32)) return vehicle_marker(m, (int)i, node, local);
    return 0;
}
static void vehicle_marker_from(const anim_mat_t *world, vehicle_marker_t *out) {
    out->ok = 1;
    memcpy(out->r, world->elem, 36);        /* the first nine floats: the marker's axes as columns, as vehicle_marker_t wants them */
    memcpy(out->pos, world->elem + 9, 12);
}
/* Controls (devices.h, OpenCE device_controls.c). A kind 6 placement binds to its type 3 row of the machine table and to its controls.bin row, found by model tag
 * and position the way the machines are; devices_bind gives the device its bounding sphere. object_get_marker_by_name(control, "front") (devices.c
 * device_frontfacing) is the model's "front" marker: bind[node] * marker, its forward axis (first column) in the model frame. */
static void controls_load(const char *path) {
    memset(&device_controls, 0, sizeof(device_controls));
    control_offer = -1;
    control_latch = 0;
    FILE *f = path ? fopen(path, "rb") : NULL;   /* missing: the map has no control (a10) */
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *blob = size > 0 && size < 4096 ? malloc((size_t)size) : NULL;
    if (blob && fread(blob, 1, (size_t)size, f) == (size_t)size) device_controls_parse(&device_controls, blob, (size_t)size);
    free(blob);
    fclose(f);
}

static void control_bind_placement(const placement_t *p, const model_t *m) {
    for (uint32_t j = 0; j < campaign.door_count; j++) {
        const campaign_door_t *d = &campaign.doors[j];
        if (d->type != 3 || d->model_tag != m->tag || d->object_name >= DEVICE_NAMES) continue;
        float dx = d->pos[0] - p->pos[0], dy = d->pos[1] - p->pos[1], dz = d->pos[2] - p->pos[2];
        if (dx * dx + dy * dy + dz * dz > .001f) continue;
        for (unsigned c = 0; c < device_controls.count; c++) {
            if (device_controls.c[c].id != d->object_name) continue;
            unsigned node;
            anim_mat_t marker, bind, world;
            float front[3];
            int has_front = vehicle_marker_named(m, "front", &node, &marker);
            if (has_front) {
                model_node_bind(m, node, &bind);
                anim_mat_mul(&bind, &marker, &world);
                memcpy(front, world.elem, 12);
            }
            devices_bind(&devices, d->object_name, p->pos, p->r);
            device_control_bind(&device_controls, c, p->r, has_front ? front : NULL);
            return;
        }
    }
}

/* The seat markers and camera markers of a loaded type in the model frame at rest (bind[node] * marker): where the entry and exit points and the camera
 * focus are measured from (vehicle.c vehicle_seat_points, vehicle_camera). A seat without its marker is never offered. */
static void vehicle_markers_setup(unsigned t) {
    const model_t *m = &models[vehicle_model[t]];
    const dcvh_type_t *ty = &vehicle_defs.types[t];
    for (unsigned s = 0; s < ty->seat_count && s < VEHICLE_MAX_SEATS; s++) {
        const dcvh_seat_t *seat = &vehicle_defs.seats[ty->first_seat + s];
        unsigned node;
        anim_mat_t marker, bind, world;
        if (vehicle_marker(m, seat->marker_index, &node, &marker)) {
            model_node_bind(m, node, &bind);
            anim_mat_mul(&bind, &marker, &world);
            vehicle_marker_from(&world, &vehicle_seat_marker[t][s]);
        }
        if (seat->camera_marker[0] && vehicle_marker_named(m, seat->camera_marker, &node, &marker)) {
            model_node_bind(m, node, &bind);
            anim_mat_mul(&bind, &marker, &world);
            vehicle_marker_from(&world, &vehicle_cam_marker[t][s]);
        }
    }
}

/* The model of each palette type that this BSP's placements use (load_models, campaign gameplay only), one load_slot each. A gameplay vehicle
 * is never a card: no atlas is looked for and its textures load like any mesh (trim_scene_textures and preload_model_textures follow the
 * plain rule). */
static void vehicle_models_load(FILE *pakf, const uint32_t *table, uint32_t mcount, int16_t *loaded_as) {
    for (int i = 0; i < VEHICLE_TYPES_MAX; i++) vehicle_model[i] = -1;
    memset(vehicle_seat_draw, 0, sizeof(vehicle_seat_draw));
    vehicles_init(&vehicles);   /* a BSP load: the vehicles come back from the campaign state at their placements (vehicles_reconcile) */
    vehicle_accum = 0.0f;
    memset(vehicle_seat_marker, 0, sizeof(vehicle_seat_marker));
    memset(vehicle_cam_marker, 0, sizeof(vehicle_cam_marker));
    vehicle_player_clear();   /* a BSP switch puts the player on foot (vehicles spec D11, docs/VEHICLES.md: the seat does not travel between BSPs) */
    vehicle_bsp = loading_bsp;
    vehicle_preview_placed = 0;
    if (!vehicle_ready) { vehicle_checkpoint_pending = 0; return; }
    for (unsigned t = 0; t < vehicle_defs.type_count; t++) {
        const dcvh_type_t *ty = &vehicle_defs.types[t];
        if (!vehicle_type_simulated(ty) && !vehicle_type_kinematic(&vehicle_defs, t) && !vehicle_type_fixed(ty)) continue;   /* the lifepod_entry has its paths since P-C5, the Banshee since P-C4; the plain lifepod (no placement) has none; a50's gun turret is fixed (J2b) */
        int used = 0;
        for (unsigned p = 0; p < vehicle_defs.placement_count && !used; p++) {
            const dcvh_placement_t *pl = &vehicle_defs.placements[p];
            used = pl->type == t && pl->bsp_mask != 0xFFFF && loading_bsp >= 0 && loading_bsp < 16 && (pl->bsp_mask >> loading_bsp & 1);
        }
        if (!used) continue;
        uint32_t slot = 0;
        while (slot < mcount && table[slot * 3] != ty->model_tag) slot++;
        if (slot == mcount) { printf("Vehicle model %lu is not in models.pak: type %u not drawn\n", (unsigned long)ty->model_tag, t); continue; }
        if (loaded_as[slot] < 0) {
            model_t *m = load_slot(pakf, table, slot, ty->model_tag);
            if (m) loaded_as[slot] = (int16_t)(m - models);
        }
        if (loaded_as[slot] < 0) { printf("Vehicle model %lu did not load: type %u not drawn\n", (unsigned long)ty->model_tag, t); continue; }
        model_t *m = &models[loaded_as[slot]];
        m->card_tried = m->motion_tried = 1;
        vehicle_model[t] = loaded_as[slot];
        vehicle_markers_setup(t);
    }
    vehicle_checkpoint_apply();   /* a revert or a Continue: the saved vehicle table, if this is the BSP it belongs to */
}

/* The seats a Chief can sit in: per type and seat the marker node, bind[node] * marker and the seat idle clip of the Chief's graph. The clips are
 * indexed by anims.pak DCVS kind 1 (key 0x20000000 | antr, rows of label[32], enter, exit, idle ... s16); the graph is the player body's, which
 * already holds every antr clip (tools/assets/player_body.py), so the seated driver adds this index and nothing else to the RAM. After
 * player_body_load. */
static void vehicle_seats_setup(void) {
    if (!vehicle_ready || player_body < 0 || !models[player_body].graph) return;
    const model_t *body = &models[player_body];
    uint32_t size, offset;
    uint8_t rows[1024];
    if (!anim_entry(ANIM_DEVICE_KEY | body->graph->tag, &size, &offset) || size < 12 || size > sizeof(rows) || !read_at(anim_pak, offset, rows, size) ||
        memcmp(rows, "DCVS", 4)) return;
    uint16_t kind, count;
    memcpy(&kind, rows + 6, 2);
    memcpy(&count, rows + 8, 2);
    if (kind != 1 || 12 + (size_t)count * 48 > size) return;
    for (unsigned t = 0; t < vehicle_defs.type_count && t < VEHICLE_TYPES_MAX; t++) {
        if (vehicle_model[t] < 0) continue;
        const model_t *m = &models[vehicle_model[t]];
        const dcvh_type_t *ty = &vehicle_defs.types[t];
        for (unsigned s = 0; s < ty->seat_count && s < VEHICLE_SEATS_DRAWN; s++) {
            const dcvh_seat_t *seat = &vehicle_defs.seats[ty->first_seat + s];
            if (seat->flags & DCVH_SEAT_NOT_ENTERABLE) continue;
            int16_t idle = -1, enter = -1, exit_clip = -1;
            for (unsigned k = 0; k < count; k++)
                if (!strncasecmp((const char *)rows + 12 + k * 48, seat->label, 32)) {
                    memcpy(&enter, rows + 12 + k * 48 + 32, 2); memcpy(&exit_clip, rows + 12 + k * 48 + 34, 2); memcpy(&idle, rows + 12 + k * 48 + 36, 2);
                    break;
                }
            unsigned node;
            anim_mat_t marker, bind;
            if (idle < 0 || idle >= body->graph->set.anim_count || !vehicle_marker(m, seat->marker_index, &node, &marker)) continue;
            model_node_bind(m, node, &bind);
            vehicle_seat_draw_t *d = &vehicle_seat_draw[t][s];
            anim_mat_mul(&bind, &marker, &d->local);
            d->node = (uint16_t)node; d->idle = idle; d->ok = 1;
            d->enter = enter >= 0 && enter < body->graph->set.anim_count ? enter : (int16_t)-1;   /* units.c unit_enter_seat plays clip 7, unit_try_and_exit_seat clip 8 */
            d->exit = exit_clip >= 0 && exit_clip < body->graph->set.anim_count ? exit_clip : (int16_t)-1;
        }
    }
}

/* A model that can be posed by the vehicle overlays: a graph over exactly its nodes (convert_anims.py --vehicles bakes it that way). */
static int vehicle_posable(const model_t *m) {
    return m->graph && m->rig && m->graph->set.node_count == m->nodes && m->nodes <= ANIM_MAX_NODES;
}

/* OpenCE vehicle_preprocess_node_orientations: the default node orientations (vehicles have no base animation), then the steering grid cell, the
 * ground-speed overlay and the suspension overlays in that order, each a continuous overlay at full weight; then the graph matrices and the
 * skin as for a machine. The values come from vehicle_node_pose (src/vehicle.c, host tested). */
static void pose_vehicle(const model_t *m, const vehicle_pose_t *vp, anim_mat_t skin[]) {
    anim_orient_t o[ANIM_MAX_NODES];
    anim_mat_t world[ANIM_MAX_NODES], root;
    const anim_set_t *set = &m->graph->set;
    anim_orient_bind(m->data + m->off[0], m->nodes, o);
    /* unit_open / unit_close (work item F): the state's base clip replaces the default orientations, blended in from the pose before it */
    if (vp->door_clip >= 0) anim_orient_state(set, vp->door_clip, vp->door_frame, vp->door_prev_clip, vp->door_prev_frame, vp->door_blend, o);
    if (vp->steer_clip >= 0 && vp->steer_clip < set->anim_count) anim_orient_overlay_continuous(set, vp->steer_clip, vp->steer_frame, 1.0f, o);
    if (vp->speed_clip >= 0 && vp->speed_clip < set->anim_count) {
        int n = anim_frame_count(set, vp->speed_clip);
        if (n > 0) anim_orient_overlay_continuous(set, vp->speed_clip, vp->speed_value * (float)n, 1.0f, o);
    }
    for (unsigned s = 0; s < vp->susp_count; s++) {
        int clip = vp->susp_clip[s];
        if (clip < 0 || clip >= set->anim_count) continue;
        int n = anim_frame_count(set, clip);
        if (n > 0) anim_orient_overlay_continuous(set, clip, vp->susp_value[s] * (float)(n - 1), 1.0f, o);
    }
    anim_mat_identity(&root);
    anim_world(set, o, &root, world);
    rig_skin(m->rig, world, skin);
}

static void vehicle_world_matrix(const vehicle_pose_t *vp, anim_mat_t *place) {
    for (int c = 0; c < 3; c++)   /* columns: the images of the model's x, y, z axes; vp->r is row major */
        for (int row = 0; row < 3; row++) place->elem[c * 3 + row] = vp->r[row * 3 + c];
    memcpy(place->elem + 9, vp->origin, 12);
}

static int vehicle_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx;
    coll_trace_t t;
    int hit = coll_trace(a, b, radius, &t);
    out->fraction = t.fraction;
    memcpy(out->normal, t.normal, 12);
    out->material = t.material;
    if (campaign_mode) {   /* OpenCE collides vehicles with every machine's coll tag: the torpedo bridge of a30 is a Warthog's road once it is out (docs/VEHICLES.md) */
        float n[3];
        float f = devices_trace(&devices, a, b, radius, n);
        if (f < out->fraction) { out->fraction = f; memcpy(out->normal, n, 12); out->material = VEHICLE_MATERIAL_NONE; hit = 1; }
    }
    return hit;
}

/* object_new_from_scenario: a placement exists from the start unless it is `not placed`; a script's object_create / object_destroy (CAMP_OBJECT,
 * the same object-name bit the doors use) decides after that. An unnamed placement cannot be addressed by a script. */
static int vehicle_placement_alive(unsigned pi) {
    const dcvh_placement_t *pl = &vehicle_defs.placements[pi];
    int initially = !(pl->flags & DCVH_PLACEMENT_NOT_PLACED);
    return pl->name_index < 0 ? initially : campaign_object_alive(&campaign, (uint32_t)pl->name_index, initially);
}

/* DEV PREVIEW (vehicle_preview.flag, written by build_map.py staging only with DC_VEHICLE_PREVIEW=1): every a30 Warthog is script-created (the first
 * after six waves of the first mission), so a dev image could not show one. With the marker the Warthogs of the BSP exist from load; the first one of the
 * start BSP is put beside the player's start (OpenCE would create it at its scenario placement), empty: the player walks up and drives it (P-B4; in P-B3
 * the Chief sat in it for a look at the pose). It is a port diagnostic for looking at the pose, the draw cost and the driving, it is not in a normal
 * build, and P-B5 replaces it with the real script path.
 *
 * a30 only: the first preview Warthog is set where the user asked (2026-10-19, read off the VMU position readout while standing there): near the
 * start, at the skinny bridge, world (-3.4, -92.1) on ground z about 59.5, facing the player's heading then (68.4 degrees). The earlier choice, 9 wu
 * ahead of the start, put it against the downed pod 'pod_of_death' and the user could not drive from there. A table of one: world x, y, the ground z
 * the downward trace must find within 2 wu (the readout z is the eye or feet, ground is up to 0.7 wu lower) or the table is for another BSP, and the
 * yaw. It is checked against the a30 player start (31.6467, -103.456); any other start or a failed trace falls back to the 9 wu rule below. */
#define VEHICLE_PREVIEW_FAR_X (-3.4f)
#define VEHICLE_PREVIEW_FAR_Y (-92.1f)
#define VEHICLE_PREVIEW_FAR_Z 59.5f
#define VEHICLE_PREVIEW_FAR_YAW 1.1938052f   /* 68.4 degrees */
static int vehicle_preview_far_pose(const campaign_point_t *p, float pos[3], float rot[3]) {
    if (fabsf(p->pos[0] - 31.6467f) > 1.0f || fabsf(p->pos[1] + 103.456f) > 1.0f) return 0;   /* not the a30 start: the table is for a30_a only */
    float a[3] = { VEHICLE_PREVIEW_FAR_X, VEHICLE_PREVIEW_FAR_Y, VEHICLE_PREVIEW_FAR_Z + 8.0f };
    float b[3] = { a[0], a[1], VEHICLE_PREVIEW_FAR_Z - 12.0f };
    coll_trace_t t;
    if (!coll_trace(a, b, 0.0f, &t)) return 0;
    float z = a[2] + (b[2] - a[2]) * t.fraction;
    if (fabsf(z - VEHICLE_PREVIEW_FAR_Z) > 2.0f) return 0;
    pos[0] = a[0]; pos[1] = a[1]; pos[2] = z + 0.6f;
    rot[0] = VEHICLE_PREVIEW_FAR_YAW; rot[1] = rot[2] = 0.0f;
    return 1;
}

static int vehicle_preview_pose(float pos[3], float rot[3]) {
    const campaign_point_t *p = campaign_start_point(&campaign, 0);
    if (!p || p->bsp != (unsigned)vehicle_bsp || !coll_loaded()) return 0;
    if (vehicle_preview_far_pose(p, pos, rot)) return 1;
    shz_sincos_t heading = shz_sincosf(p->yaw);
    float x = p->pos[0] + heading.cos * 9.0f, y = p->pos[1] + heading.sin * 9.0f;
    float a[3] = { x, y, p->pos[2] + 8.0f }, b[3] = { x, y, p->pos[2] - 12.0f };
    coll_trace_t t;
    if (!coll_trace(a, b, 0.0f, &t)) return 0;
    pos[0] = x; pos[1] = y; pos[2] = a[2] + (b[2] - a[2]) * t.fraction + 0.6f;
    rot[0] = p->yaw + 1.5707964f; rot[1] = rot[2] = 0.0f;
    return 1;
}

/* The preview only creates a vehicle that has ground under its placement: a30's jeep2 and jeep3 are set under a Pelican (the airlift of phase C), over no
 * floor at all, and would fall for ever. The real script path creates them at the placement as the decision says; carrying them is phase C. */
static int vehicle_placement_grounded(unsigned pi) {
    const dcvh_placement_t *pl = &vehicle_defs.placements[pi];
    float a[3] = { pl->pos[0], pl->pos[1], pl->pos[2] + vehicle_defs.types[pl->type].bounding_radius * 0.5f }, b[3] = { a[0], a[1], a[2] - VEHICLE_DROP_MAX };
    coll_trace_t t;
    return coll_trace(a, b, 0.0f, &t) && t.fraction < 1.0f;
}

/* Bring the vehicles in line with the campaign state: created for every placement of this BSP that is alive, destroyed when it is not (a script
 * object_destroy, a checkpoint restore). A revert puts the checkpointed table back first (vehicle_checkpoint_apply, P-B6); a saved game or another BSP starts from the placements. */
static void vehicles_reconcile(void) {
    for (int gone; (gone = vehicle_pop_gone(&vehicles)) >= 0;)   /* a recording_play_and_delete ended: hs_object_destroy, so the scripted object is not created again */
        if (gone < (int)vehicle_defs.placement_count && vehicle_defs.placements[gone].name_index >= 0) campaign_object_end(&campaign, (uint32_t)vehicle_defs.placements[gone].name_index);
    for (unsigned pi = 0; pi < vehicle_defs.placement_count; pi++) {
        const dcvh_placement_t *pl = &vehicle_defs.placements[pi];
        if (pl->type >= VEHICLE_TYPES_MAX || vehicle_model[pl->type] < 0) continue;
        int in_bsp = pl->bsp_mask != 0xFFFF && vehicle_bsp >= 0 && vehicle_bsp < 16 && (pl->bsp_mask >> vehicle_bsp & 1);
        int live = vehicle_find_placement(&vehicles, (int)pi);
        int exists = in_bsp && (vehicle_placement_alive(pi) || (vehicle_preview && (live >= 0 || vehicle_placement_grounded(pi))));
        int want = exists && vehicle_fixed_wanted(&vehicles, &vehicle_defs, pl, live >= 0);
        if (!want && live >= 0) {
            if (in_bsp && !exists) vehicle_delete(&vehicles, live);   /* an object_destroy: object_delete_recursive deletes the units seated in it (work item E) */
            else vehicle_destroy(&vehicles, live);         /* the other BSP, or a fixed vehicle out of range (J2b): the object lives on, the port just does not draw or simulate it here */
        }
        if (!want || live >= 0 || gameplay.tick < vehicle_retry_tick) continue;
        float pos[3], rot[3];
        int moved = vehicle_preview && !vehicle_preview_placed && vehicle_preview_pose(pos, rot);
        int vi = vehicle_create(&vehicles, &vehicle_defs, &(vehicle_world_t){ vehicle_trace, NULL }, (int)pi, moved ? pos : NULL, moved ? rot : NULL, 0);
        if (vi >= 0 && moved) vehicle_preview_placed = 1;   /* P-B4: nobody is seated in it; the player walks up and takes the seat */
        else if (vi == -1) vehicle_retry_tick = gameplay.tick + 30;   /* table full: the audit counters say so, retry in a second */
    }
    vehicle_lost_riders();
}

/* CE fidelity G / V1: bit t = palette type t carries a weapon (a weapons.bin v6 mount, wpn_mount_for_vehi). */
static uint32_t vehicle_armed_types(void) {
    uint32_t armed = 0;
    for (unsigned t = 0; t < vehicle_defs.type_count && t < 32; t++) if (wpn_mount_for_vehi(vehicle_defs.types[t].vehi_tag)) armed |= 1u << t;
    return armed;
}

/* One frame of the vehicles: reconcile, then the 30 Hz solver (vehicles_advance accumulates, 4 ticks at most). The focus is the player. */
static void vehicles_frame(float dt, float focus[3]) {
    vehicle_traces_frame = 0;
    if (!vehicle_ready || !coll_loaded()) { memset(actor_vehicle, 0, sizeof(actor_vehicle)); return; }
    vehicle_defs.armed_mask = vehicle_armed_types();   /* CE fidelity G / V1: an armed gun turret takes the player (vehicle_find_seat) */
    vehicles_reconcile();
    int traces = 0;
    vehicle_world_t world = { vehicle_trace, NULL };
    vehicles_advance(&vehicles, &vehicle_defs, &world, vehicle_ctl, focus, dt, &vehicle_accum, &traces);
    vehicle_traces_frame = (uint32_t)traces;
    memset(vehicle_ctl, 0, sizeof(vehicle_ctl));   /* the seated input of the next frame fills it again */
    vehicle_player_frame(focus);                   /* focus is the player's feet: they follow the seat, or leave it */
    vehicle_riders_frame();                        /* P-B5: the seated actors follow their seats */
    vehicle_guns_frame(dt);                        /* CE fidelity G / V1: the gunners' weapons fire from the posed vehicles */
    vehicle_runover_frame();                       /* CE fidelity G / V2: a moving vehicle pushes and runs over the bipeds it touches */
}

/* The vehicles' and their seated riders' placements, rebuilt every frame from the vehicle state (the actors' and bodies' way, sync_actor_models):
 * the vehicle at its pose origin (vehicle_node_pose), then a Chief for every seat the player occupies (rider 1), at the seat marker of the
 * posed vehicle (units.c unit_enter_seat / object_attach_to_marker) in the seat's idle clip. */
static void sync_vehicle_placements(void) {
    if (!vehicle_ready || cinema_mode) return;
    uint32_t now = gameplay.tick;
    for (int slot = 0; slot < VEHICLE_MAX; slot++) {
        const vehicle_t *v = &vehicles.v[slot];
        if (!v->created || v->type >= VEHICLE_TYPES_MAX || vehicle_model[v->type] < 0) continue;
        if (placement_count >= placement_capacity) return;
        placement_t *p = &placements[placement_count++];
        memset(p, 0, sizeof(*p));
        p->model = (uint16_t)vehicle_model[v->type]; p->actor = -1; p->device = -1; p->scale = 1.0f;
        p->vehicle = (uint8_t)(slot + 1); p->representation = 1; p->anim.anim = -1;
        vehicle_pose_t vp;
        vehicle_node_pose(&vehicle_defs, v, &vp);
        memcpy(p->pos, vp.origin, 12);
        memcpy(p->r, vp.r, sizeof(p->r));
        placement_visibility(p);
        if (player_body < 0 || !models[player_body].graph || !models[player_body].rig) continue;
        const model_t *vm = &models[vehicle_model[v->type]];
        const dcvh_type_t *ty = &vehicle_defs.types[v->type];
        anim_mat_t place, skin[ANIM_MAX_NODES];
        int have_skin = 0;
        for (unsigned s = 0; s < ty->seat_count && s < VEHICLE_SEATS_DRAWN && s < VEHICLE_MAX_SEATS; s++) {
            const vehicle_seat_draw_t *d = &vehicle_seat_draw[v->type][s];
            if (v->rider[s] != 1 || !d->ok || placement_count >= placement_capacity) continue;
            if (!have_skin) {
                vehicle_world_matrix(&vp, &place);
                if (vehicle_posable(vm)) pose_vehicle(vm, &vp, skin);
                have_skin = 1;
            }
            anim_mat_t local, world;
            if (vehicle_posable(vm)) anim_mat_mul(&skin[d->node], &d->local, &local);
            else local = d->local;
            anim_mat_mul(&place, &local, &world);
            placement_t *c = &placements[placement_count++];
            memset(c, 0, sizeof(*c));
            c->model = (uint16_t)player_body; c->actor = -1; c->device = -1; c->scale = 1.0f; c->seated = 1;
            memcpy(c->pos, world.elem + 9, 12);
            shz_mat3x3_transpose((const shz_mat3x3_t *)world.elem, (shz_mat3x3_t *)c->r);   /* column major -> row major, as capture_held */
            /* units.c unit_enter_seat / unit_try_and_exit_seat: the enter clip, then the idle loop, then the exit clip (held on its last frame until the
             * unit is detached); the clip time is the ticks gone plus the part of the next one the accumulator holds */
            const anim_set_t *cset = &models[player_body].graph->set;
            int clip = d->idle, one_shot = 0;
            float elapsed = 0.0f;
            if (v->seat_phase == VEHICLE_PHASE_ENTERING && d->enter >= 0) { clip = d->enter; one_shot = 1; elapsed = (float)(anim_frame_count(cset, clip) - v->seat_ticks); }
            else if ((v->seat_phase == VEHICLE_PHASE_EXITING || v->seat_phase == VEHICLE_PHASE_EXIT_DONE) && d->exit >= 0) {
                clip = d->exit; one_shot = 1; elapsed = (float)(anim_frame_count(cset, clip) - v->seat_ticks);
            }
            int frames = anim_frame_count(cset, clip);
            c->anim.anim = clip; c->anim.looping = !one_shot;
            if (one_shot) {
                elapsed += vehicle_accum * 30.0f;
                c->anim.t = elapsed < 0.0f ? 0.0f : elapsed > (float)(frames - 1) ? (float)(frames - 1) : elapsed;
            } else c->anim.t = frames > 0 ? (float)(now % (uint32_t)frames) : 0.0f;
            placement_visibility(c);
        }
    }
}


static int load_models(const char *name) {
    char path[96];
    FILE *pl = NULL, *pakf = NULL;
    uint8_t *rows = NULL;
    uint32_t *table = NULL;
    int16_t *loaded_as = NULL;
    int result = -1;
    uint32_t head[2], pak_head[2];
    loading_show("Preparing object placements",name);
    open_anims();
    for (int i = 0; i < VEHICLE_TYPES_MAX; i++) vehicle_model[i] = -1;   /* only the campaign gameplay branch below loads vehicle models */
    snprintf(path, sizeof(path), "%s/bsp/%s.pl", map_root(), name);
    loading_show("Opening object placements",path);
    pl = fopen(path, "rb");
    if (!pl || !read_at(pl, 0, head, 8) || memcmp(head, "DCPL", 4) || head[1] > 4096)
        goto done;
    uint32_t pcount = head[1];
    rows = malloc((size_t)pcount * 32 + 1);
    if (!rows) goto done;
    loading_show("Loading object placements",path);
    if (!loading_read(pl, 8, rows, (size_t)pcount * 32)) goto done;
    fclose(pl);
    pl = NULL;
    uint32_t mcount;
    if (model_pak) {
        pakf = model_pak; model_pak = NULL;
        table = model_index; model_index = NULL;
        mcount = model_index_count;
    } else {
        loading_show("Opening model index","models.pak");
        pakf = fopen(map_file("models.pak"), "rb");
        if (!pakf || !read_at(pakf, 0, pak_head, 8) || memcmp(pak_head, "DCMP", 4) || pak_head[1] > 1024)
            goto done;
        mcount = pak_head[1];
        model_capacity = mcount + MODEL_EXTRA;
        table = malloc((size_t)mcount * 12 + 4);
        models = calloc(model_capacity, sizeof(model_t));
        if (!table || !models || !loading_read(pakf, 8, table, mcount * 12)) goto fail;
    }
    free(placements); free(placement_order); free(card_queue); free(placement_card); free(placement_matcap); free(placement_light);
    placement_light = NULL;
    placement_count = static_placement_count = 0;
    card_count = 0;
    for (uint32_t j = 0; j < model_count; j++)
        models[j].placement_card = models[j].placement_mesh = models[j].held_card = 0;
    for (unsigned k = 0; k < WPN_TYPES; k++) held_models[k] = -1;
    grenade_models[0] = grenade_models[1] = -1;
    placement_capacity = pcount + CINEMATIC_MAX_ACTORS + 1 + 2 * VEHICLE_MAX;   /* the gameplay vehicles and their seated riders (sync_vehicle_placements) */
    placements = calloc(placement_capacity, sizeof(placement_t));
    placement_order = malloc(placement_capacity * sizeof(chunk_key_t));
    card_queue = malloc(placement_capacity * sizeof(uint16_t));
    placement_card = calloc(placement_capacity, 1);
    placement_matcap = calloc(placement_capacity, 1);   /* NULL: no enemy matcap, nothing else */
    placement_light = calloc(placement_capacity, sizeof(placement_light_t));   /* zeroed: not primed, no ray */
    loaded_as = malloc((mcount ? mcount : 1) * sizeof(int16_t));
    if (!placements || !placement_order || !card_queue || !placement_card || !placement_light || !loaded_as) goto fail;
    /* Reuse models by tag, independent of changed placement/cluster indices. */
    for (uint32_t i = 0; i < mcount; i++) {
        loaded_as[i] = -1;
        for (uint32_t j = 0; j < model_count; j++)
            if (models[j].tag == table[i * 3]) { loaded_as[i] = (int16_t)j; break; }
    }
    for (uint32_t i = 0; i < pcount; i++) {
        const uint8_t *r = rows + i * 32;
        uint32_t tag;
        float f[6];
        memcpy(&tag, r, 4);
        memcpy(f, r + 4, sizeof(f));
        int cryo_unit=campaign_mode && r[28]==2 && campaign_cryo_model(tag);
        if(campaign_mode && (r[28]==1 || (r[28]==2 && !cryo_unit))) continue;
        uint32_t slot = mcount;
        for (uint32_t k = 0; k < mcount; k++)
            if (table[k * 3] == tag) { slot = k; break; }
        if (slot == mcount)
            continue;
        if (loaded_as[slot] < 0) {
            loading_show("Loading model and animation",asset_tag_name(tag));
            if (load_model(&models[model_count], pakf, table[slot * 3 + 1], table[slot * 3 + 2]) < 0) {
                free_model(&models[model_count]);
                memset(&models[model_count], 0, sizeof(model_t));
                /* A placement cannot refer to model -1. Stop this BSP load
                 * before the invalid index reaches idle setup/card sorting. */
                goto fail;
            }
            load_anims(&models[model_count], tag);
            models[model_count].tag=tag;
            const char *tn = asset_tag_name(tag);
            for (unsigned h = 0; tn && h < sizeof(HERO_MODELS) / sizeof(HERO_MODELS[0]); h++)
                if (!strcmp(tn, HERO_MODELS[h]))
                    models[model_count].hero = 1;
            models[model_count].chief = tn && !strcmp(tn, CHIEF_MODEL_NAME);
            models[model_count].cortana = tn && !strcmp(tn, "characters\\cortana\\cortana");
            models[model_count].holo = tn && (!strcmp(tn, "scenery\\cortana_chip\\cortana_chip") || !strcmp(tn, "cinematics\\effects\\cortana effects\\cortana effects"));
            models[model_count].character = tn && !strncmp(tn, "characters\\", 11);
            models[model_count].shadow_hero = shadow_hero_kind(tn);
            models[model_count].distant =tn && !strcmp(tn, "scenery\\halo\\halo");
            loaded_as[slot] = (int16_t)model_count++;
        }
        placement_t *p = &placements[placement_count++];
        p->device=p->actor=-1;p->kind=cryo_unit ? 5 : r[28];
        p->model = (uint16_t)loaded_as[slot];
        memcpy(p->pos, f, 12);
        rotation(f[3], f[4], f[5], p->r);
        p->scale = 1.0f;
        p->script_name=-1;   /* assign_script_names, once every row is in */
        /* DCPL byte 29 (tools/mapeditor profile, written by the placements step): 0 default, 1 mesh, 2 card. Old files hold
         * padding zeros; anything else is ignored. OpenCE draws every object as a mesh (render_objects.c render_object_list),
         * so a card is the Dreamcast adaptation the profile asks for. Default is the mesh, vehicles included. */
        p->representation = placement_representation(r[29]);
        p->lod = placement_lod_byte(r[29]);
        if (p->kind == 5) { p->representation = 1; models[p->model].machine = 1; }   /* machines (doors, gates ...) are meshes whatever the .pl asks */
        /* 'Hide in cutscene' (byte 29 bit 4): a cutscene never draws the row, so it asks for no mesh or card. OpenCE draws every
         * object (render_objects.c render_object_list); this is the user's Dreamcast VRAM / fill departure. Gameplay ignores it. */
        if (cinema_mode && (r[29] & PL_CINEMA_HIDDEN)) p->hidden = 1;
        else if (p->representation == 2) models[p->model].placement_card = 1;
        else models[p->model].placement_mesh = 1;
        /* A machine opens: off its bind pose it is always a mesh (draw_models device_posed), so even a card-only door keeps its
         * mesh textures (model_mesh_requested: the mixed card + mesh model). */
        if (p->kind == 5 && !p->hidden) models[p->model].placement_mesh = 1;
        /* DCPL bytes 30-31 (profile cull_distance): draw distance in tenths of a world unit, 0 = the defaults below
         * (placement_reach). OpenCE has no per-object draw distance (render_objects.c: detail_cutoff_pixels per model only);
         * this is the user's Dreamcast vertex-budget adaptation, chosen per placement in dce-map-editor. Old files hold zeros. */
        p->cull = (uint16_t)(r[30] | r[31] << 8);
        p->anim.anim = -1;
        if (models[p->model].idle >= 0 && p->kind != 5) {   /* start the idle loop at a position dependent phase so crowds do not move in step */
            anim_play(&p->anim, models[p->model].idle, 1);
            p->anim.t = (float)(((uint32_t)(f[0] * 977.0f) ^ (uint32_t)(f[1] * 613.0f)) % 997u) * 0.001f *
                        (float)anim_frame_count(&models[p->model].graph->set, models[p->model].idle);
        }
    }
    assign_script_names(placement_count);   /* one named object per row (the static rows: nothing else is in yet) */
    placed_resident_count=0;   /* rebuilt below, after the spawns' models (the pool was emptied by unload_models) */
    if(campaign_mode && !cinema_mode) {
        devices_clear_area(&devices);
        device_controls_clear_area(&device_controls);
        /* Each machine row binds its own device, one row per device (the rule of assign_script_names): a named row the device of its name, then every
         * row still unbound the nearest device no row has (an exact one first, a tie to the earlier device). The three command display rows of a10b are three devices (machine 178 and the
         * never created x10_display, x20_display), not one device bound three times whose absence the last row decides. */
        uint8_t device_taken[DEVICE_NAMES];
        memset(device_taken,0,sizeof(device_taken));
        for(int pass=0;pass<2;pass++)
            for(uint32_t i=0;i<placement_count;i++) {
                placement_t *p=&placements[i]; const model_t *m=&models[p->model];
                if(pass==0 && p->kind==6) { control_bind_placement(p,m);continue; }   /* a ctrl: bound for the player's aim (device_control_examine), no collision boxes here (objcoll has its coll) */
                if(p->kind!=5 || p->device>=0 || (pass==0 && p->script_name<0)) continue;
                const campaign_door_t *best=NULL;
                float best_d=SCRIPT_MATCH_DISTANCE2;
                for(uint32_t j=0;j<campaign.door_count;j++) {
                    const campaign_door_t *d=&campaign.doors[j];
                    if(d->model_tag!=m->tag || d->object_name>=DEVICE_NAMES || device_taken[d->object_name]) continue;
                    if(pass==0 && d->object_name!=(uint32_t)p->script_name) continue;
                    float dx=d->pos[0]-p->pos[0],dy=d->pos[1]-p->pos[1],dz=d->pos[2]-p->pos[2],dd=dx*dx+dy*dy+dz*dz;
                    if(dd>best_d || (best && dd==best_d)) continue;
                    best=d;best_d=dd;
                }
                if(!best) continue;
                device_taken[best->object_name]=1;
                p->device=(int16_t)best->object_name;
                devices_bind(&devices,best->object_name,p->pos,p->r);   /* every machine binds (gears, lights); only door colliders get boxes */
                if(best->flags&1) add_door_boxes(m,best->object_name,p->pos,p->r);
            }
        devices_refresh_poses(1);   /* boxes start at the restored/initial positions, not the bind pose */
        add_object_collision();
        for(uint32_t i=0;i<campaign.spawn_count;i++) {
            const campaign_spawn_t *s=&campaign.spawns[i];
            if(s->bsp!=(unsigned)loading_bsp) continue;
            /* a carrier of this BSP bursts into infection forms (carrier_burst): their model is resident before the first one is made (campaign.h runtime rows) */
            const campaign_spawn_t *born=s->kind==CAMPAIGN_KIND_CARRIER && campaign.dynamic_count ? campaign_dynamic_template(&campaign,s) : NULL;
            for(int pass=0;pass<2;pass++) {
                const campaign_spawn_t *w=pass ? born : s;
                if(!w) continue;
                for(uint32_t slot=0;slot<mcount;slot++) if(table[slot*3]==w->model_tag) {
                    if(loaded_as[slot]<0) {
                        model_t *m=load_slot(pakf,table,slot,w->model_tag);
                        if(m) loaded_as[slot]=(int16_t)(m-models);
                    }
                    if(loaded_as[slot]>=0) hold_weapon(pakf,table,mcount,loaded_as,&models[loaded_as[slot]],w->variant_tag);
                    break;
                }
            }
        }
        for(uint32_t row=0;row<placed_body_count && row<0xffffu;row++) {   /* the placed-dead bodies of this BSP: their models, then placed_bodies_sync makes the bodies */
            const placed_body_row_t *b=&placed_body_rows[row];
            if(b->bsp!=(unsigned)loading_bsp || placed_resident_count>=PLACED_BODY_RESIDENT) continue;
            for(uint32_t slot=0;slot<mcount;slot++) if(table[slot*3]==b->model_tag) {
                if(loaded_as[slot]<0) {
                    model_t *m=load_slot(pakf,table,slot,b->model_tag);
                    if(m) loaded_as[slot]=(int16_t)(m-models);
                }
                if(loaded_as[slot]>=0) placed_resident[placed_resident_count++]=(placed_resident_t){ (uint16_t)loaded_as[slot],(uint16_t)row };
                break;
            }
        }
        placed_bodies_sync();
        vehicle_models_load(pakf,table,mcount,loaded_as);   /* P-B3: the Warthog (and every simulated type) this BSP places or a script creates, a mesh, never a card */
        for(unsigned k=0;k<WPN_TYPES;k++) {   /* a weapon the player carries, or one lying in this BSP for him to pick up, can be dropped here: its model as a card, as the actors' */
            if(held_models[k]>=0) continue;
            uint32_t wm=weapon_def(k)->model_tag;
            for(uint32_t slot=0;slot<mcount;slot++) if(table[slot*3]==wm) {
                if(loaded_as[slot]<0 && !weapon_has(&weapon,k)) break;   /* not carried, not placed: no drop of it can happen */
                if(loaded_as[slot]<0) { model_t *m=load_slot(pakf,table,slot,wm);if(m) loaded_as[slot]=(int16_t)(m-models); }
                if(loaded_as[slot]>=0) { models[loaded_as[slot]].held_card=1;held_models[k]=loaded_as[slot]; }
                break;
            }
        }
        for(unsigned g=0;g<2;g++) {   /* the thrown grenades (the player's and the actors') are cards of the equipment model */
            const wpn_grenade_def_t *gd=weapon_grenade(g);
            if(!gd || gd->model==0 || gd->model==0xFFFFu) continue;
            for(uint32_t slot=0;slot<mcount;slot++) if(table[slot*3]==gd->model) {
                if(loaded_as[slot]<0) { model_t *m=load_slot(pakf,table,slot,gd->model);if(m) loaded_as[slot]=(int16_t)(m-models); }
                if(loaded_as[slot]>=0) { models[loaded_as[slot]].held_card=1;grenade_models[g]=loaded_as[slot]; }
                break;
            }
        }
    }
    for (uint32_t i = 0; i < placement_count; i++)   /* objects are drawn with the clusters their bounding sphere reaches (placement_visibility) */
        placement_visibility(&placements[i]);
    portal_doors_build();   /* the machines are bound (devices_bind) and every placement has its reach */
    /* A cinematic has no first-person weapon or hands.  In particular these
     * redundant disc reads sit at the end of every BSP transition, delaying
     * the next shot while the music is already playing. */
    if (!cinema_mode) load_viewmodel(pakf, table, mcount);
    if (campaign_mode && !cinema_mode && player_body < 0) player_body_load(pakf, table, mcount);   /* M4: after the first person rigs, which need their slots first */
    if (campaign_mode && !cinema_mode) vehicle_seats_setup();   /* P-B3: the Chief's seat clips and the vehicle seat markers, once the body exists */
    static_placement_count=placement_count;
    /* Later actors and BSP shots use the same model/animation archives.
     * Keep their already-open handles and index: reopening models.pak while
     * the soundtrack streams can stall GD-ROM access in Demul. */
    model_pak=pakf;pakf=NULL;
    model_index=table;table=NULL;model_index_count=mcount;
    result = 0;
fail:
done:
    free(rows); free(table); free(loaded_as);
    if (result < 0) {
        printf("Model load failed at %s: %s\n", name, pakf ? "index/read/allocation" : "opening pack or placements");
        loading_show("Model assets failed", name);
    }
    if (result < 0) close_anims();
    if (pl) fclose(pl);
    if (pakf) fclose(pakf);
    return result;
}

/* What a model is transformed with while it is drawn: per node, model space -> view space (the placement, the view and the skin
 * folded into one 3x4 for XMTRX), and per node the sun in that node's model space already scaled for int8 normals, so a vertex's
 * shade is one FIPR dot product. Unskinned models only use entry 0. */
static int draw_matcap;       /* the placement being drawn gets the matcap pass: an enemy's sheen records (draw_models) */
static int draw_veh_matcap;   /* ... or is the ridden vehicle at VEHICLE REFLECTIONS BASIC: its env shaders take the matcap, not the reflection pass */
typedef struct {
    anim_mat_t node[ANIM_MAX_NODES];
    shz_vec3_t light[ANIM_MAX_NODES];    /* toward the sun, or toward OpenCE's light 0 (lit) */
    shz_vec3_t light1[ANIM_MAX_NODES];   /* lit: toward light 1 (the floor bounce, from below) */
    shz_vec4_t row[ANIM_MAX_NODES][3];   /* node's matrix by rows (x y z translation), for the second bone of a blended vertex: three dot products */
    int skinned;
    int flash_near;                       /* the object can be inside the flashlight's reach (build_ctx): else the beam term is exactly 0 */
    int lit;                              /* lit by the object light grid: ambient + light 0 + light 1 colours below (PV_LIT) */
    float amb[3], c0[3], c1[3];
} draw_ctx_t;
static draw_ctx_t draw_ctx;

/* Texture animation of the object being drawn (texanim.h): its outgoing function values A..D (the records' sources and fade), set per placement by
 * draw_models (texanim_object); any other drawing of a model (view model, cards, detail) takes its rest values (ta_model != m). */
static const model_t *ta_model;
static float ta_values[4];
static void texanim_object(const model_t *m, const placement_t *pl, uint32_t abs_index) {
    ta_model = m;
    if (!m->ta) return;
    float veh[4];
    const float *vehicle_out = NULL;
    texanim_model_hdr_t h = m->ta_hdr;
    if (pl && pl->vehicle && pl->vehicle <= VEHICLE_MAX && vehsound_function_outputs(vehicles.v[pl->vehicle - 1].serial, veh))
        vehicle_out = veh;   /* the vehicle sound state's functions (vehsound.c: OpenCE's chain over its derived hover / thrust / seat power) */
    else if (pl && pl->cinema_anim)   /* a recording / clip poses it: the seat is powered (recorded_animations.c:747), the vehicle inputs read 1 */
        for (int i = 0; i < 4; i++) if (h.in_kind[i] == TEXANIM_IN_VEHICLE) h.in_rest[i] = 1.0f;
    texanim_object_values(&h, m->ta_fn, abs_index, texanim_ticks, vehicle_out, pl ? pl->mouth_aperture : 0.0f, ta_values);
}
/* The transform of a part's shader this frame, NULL when it does not animate. */
static const texanim_rec_t *texanim_part(const model_t *m, const uint8_t *part, texanim_xf_t *t) {
    int16_t shader;
    memcpy(&shader, part, 2);
    if (!m->ta || shader < 0 || shader >= m->shaders || m->ta_of[shader] == TEXANIM_NONE) return NULL;
    if (ta_model != m) texanim_object(m, NULL, 0);
    const texanim_rec_t *r = &m->ta[m->ta_of[shader]];
    texanim_eval(r, ta_values, texanim_t, t);
    return r;
}

/* place = scale * r (row-major rotation, model -> world) and pos; skin NULL: the bind pose. */
/* Cortana's additive colour is scaled down (the user asked for a darker texture). No extra polygons: the retail shaders are one additive
 * pass (docs/CAMPAIGN_PRESENTATION.md) and so is this. */

/* L: the object's lighting from the light grid (placement_lighting), NULL for the fixed sun. OpenCE's directions are the way the light
 * travels (objlight.h objlight_vertex_colour), so the per-vertex dot products take -dir. */
static void build_ctx(const model_t *m, const placement_t *pl, const anim_mat_t *skin, const objlight_lighting_t *L) {
    anim_mat_t place, base;
    placement_matrix(pl, &place);
    anim_mat_mul(&view_mat, &place, &base);
    /* the light in model space: r^T * l (normals are rotated by r only) */
    const float sx = L ? -L->light0_dir[0] : -0.30f, sy = L ? -L->light0_dir[1] : -0.40f, sz = L ? -L->light0_dir[2] : 0.86f;
    shz_vec3_t lm = shz_vec3_init(pl->r[0] * sx + pl->r[3] * sy + pl->r[6] * sz,
                                  pl->r[1] * sx + pl->r[4] * sy + pl->r[7] * sz,
                                  pl->r[2] * sx + pl->r[5] * sy + pl->r[8] * sz);
    shz_vec3_t lm1 = shz_vec3_init(0.0f, 0.0f, 0.0f);
    draw_ctx.lit = L != NULL;
    {   /* flashlight_term is 0 past FLASHLIGHT_RADIUS (flashlight.h). The bind pose radius can understate an animated pose, so twice the radius
         * plus a margin; the shaken eye offset widens it. Beyond that the PV_*FLASH loops are the same values as the non-flash ones. */
        float dx = pl->pos[0] - cam[0], dy = pl->pos[1] - cam[1], dz = pl->pos[2] - cam[2];
        float reach = FLASHLIGHT_RADIUS + 2.0f * m->radius * pl->scale + shake_eye + 0.5f;
        draw_ctx.flash_near = dx * dx + dy * dy + dz * dz <= reach * reach;
    }
    if (L) {
        const float tx = -L->light1_dir[0], ty = -L->light1_dir[1], tz = -L->light1_dir[2], k = OBJ_LIGHT_GAIN * brightness;
        lm1 = shz_vec3_init(pl->r[0] * tx + pl->r[3] * ty + pl->r[6] * tz,
                            pl->r[1] * tx + pl->r[4] * ty + pl->r[7] * tz,
                            pl->r[2] * tx + pl->r[5] * ty + pl->r[8] * tz);
        for (int i = 0; i < 3; i++) {
            draw_ctx.amb[i] = L->ambient[i] * k;
            draw_ctx.c0[i] = L->light0_color[i] * k;
            draw_ctx.c1[i] = L->light1_color[i] * k;
        }
    }
    const float k127 = 1.0f / 127.0f;
    draw_ctx.skinned = skin != NULL;
    if (!skin) {
        draw_ctx.node[0] = base;
        draw_ctx.light[0] = shz_vec3_scale(lm, k127);
        draw_ctx.light1[0] = shz_vec3_scale(lm1, k127);
        return;
    }
    for (unsigned n = 0; n < m->nodes; n++) {
        anim_mat_mul(&base, &skin[n], &draw_ctx.node[n]);
        const float *e = draw_ctx.node[n].elem;
        draw_ctx.row[n][0] = shz_vec4_init(e[0], e[3], e[6], e[9]);
        draw_ctx.row[n][1] = shz_vec4_init(e[1], e[4], e[7], e[10]);
        draw_ctx.row[n][2] = shz_vec4_init(e[2], e[5], e[8], e[11]);
        const float *c = skin[n].elem;   /* skin columns: the images of the axes; S^T * lm */
        const shz_vec3_t a0 = shz_vec3_init(c[0], c[1], c[2]), a1 = shz_vec3_init(c[3], c[4], c[5]), a2 = shz_vec3_init(c[6], c[7], c[8]);
        draw_ctx.light[n] = shz_vec3_scale(shz_vec3_dot3(lm, a0, a1, a2), k127);
        if (L)
            draw_ctx.light1[n] = shz_vec3_scale(shz_vec3_dot3(lm1, a0, a1, a2), k127);
    }
}

/* Posed node-sphere cull (model_bounds.h has the argument, docs/PERF_NOTES.md the OpenCE trace). pose_cull_setup runs in draw_models once the placement's
 * draw_ctx is built: it carries each node's model space sphere to view space with this frame's node matrix and records, per node, the frustum planes the
 * sphere is wholly beyond. A part whose nodes share such a plane has every vertex beyond it, so draw_part's triangle loop would reject every triangle
 * (xf_out of all three corners share the bit): pose_part_culled skips the part before anything is sent or transformed. Only the planes part_vertices keeps
 * count (keep: a distant model or a shooter has no far plane). Same pixels; the texture lookup of the part still happens first, as before. */
/* Shadow volume heroes (shadow_hero_of): after build_ctx, this hero's largest node spheres (model_bounds.h, sv_pick_nodes) carried to view space by
 * this frame's node matrices. 1: captured (draw_models gives its opaque parts the modifier bit, item 7b). */
static int shadow_hero_capture(const model_t *m, const placement_t *pl, uint32_t placement) {
    if (shadow_hero_count >= SV_HEROES || shadow_hero_count >= shadow_hero_cap || !draw_ctx.skinned || !m->cull_nodes || !m->node_r || !m->node_c) return 0;
    uint8_t pick[SV_HERO_NODES];
    const int four = shadow_volume_mode == 1 && m->nodes > 14;   /* 4 / 8 VOLUME: head, torso, arms (sv_four_limbs) */
    unsigned count = 0;
    if (four) {
        for (unsigned i = 0; i < 4; i++)
            if (m->node_r[sv_four_limbs[i]] > 0.0f) pick[count++] = sv_four_limbs[i];
    } else
        count = sv_pick_nodes(m->node_r, m->nodes, SV_HERO_NODES, pick);
    if (!count) return 0;
    shadow_hero_t *h = &shadow_heroes[shadow_hero_count++];
    h->placement = (uint16_t)placement;
    h->count = (uint8_t)count;
    h->down = (uint8_t)four;
    const float s = shz_fabsf(pl->scale);
    for (unsigned i = 0; i < count; i++) {
        const unsigned n = pick[i];
        const shz_vec4_t c = shz_vec4_init(m->node_c[n * 3], m->node_c[n * 3 + 1], m->node_c[n * 3 + 2], 1.0f);
        for (int a = 0; a < 3; a++) h->c[i][a] = shz_vec4_dot(draw_ctx.row[n][a], c);
        h->r[i] = m->node_r[n] * s;
    }
    return 1;
}
static struct { int on; uint8_t keep; uint8_t out[ANIM_MAX_NODES]; } pose_cull;
/* 1: the whole placement is beyond one plane (every part will be culled); also arms pose_part_culled until draw_models clears pose_cull.on. */
static int pose_cull_setup(const model_t *m, const placement_t *pl) {
    pose_cull.on = 0;
    if (!draw_ctx.skinned || !m->cull_nodes || detail_mode) return 0;
    const mb_frustum_t f = mb_frustum(frustum_x, frustum_y, near_z, frame_far_z);
    const int inside = mb_nodes_classify(&f, m->node_c, m->node_r, m->cull_nodes, m->nodes, pl->scale, (const shz_vec4_t (*)[3])draw_ctx.row, pose_cull.out, show_stats >= 2);   /* |scale| inside; the inside verdict is the VERBOSE counter only */
    pose_cull.keep = m->distant || draw_no_far ? (uint8_t)~(1u << 1) : 0xFF;   /* part_vertices' keep_mask */
    pose_cull.on = 1;
    prof_pcull[PCULL_TESTED]++;
    prof_pcull[PCULL_INSIDE] += inside;
    return (mb_set_out(pose_cull.out, m->cull_nodes) & pose_cull.keep & OUT_PLANES) != 0;
}
static inline int pose_part_culled(const model_t *m, const uint8_t *part) {
    if (!pose_cull.on) return 0;
    const uint8_t *table = m->data + m->off[6];
    if (part < table) return 0;
    const size_t index = (size_t)(part - table) / 40;
    if (index >= m->parts || !(mb_set_out(pose_cull.out, m->part_nodes[index]) & pose_cull.keep & OUT_PLANES)) return 0;
    uint32_t count;
    memcpy(&count, part + 8, 4);
    prof_pcull[PCULL_PARTS]++;
    prof_pcull[PCULL_VERTS] += count;
    return 1;
}

/* draw_part's base pass (not object detail), one forced-inline copy per (skinned, colour mode) so the loop carries no per-vertex branches
 * on loop-invariant state and keeps its constants in registers (Boot E PARTS: the vertex loop was 75% of model time, about 1.8 us a
 * vertex, with the frustum constants spilled to the stack). Colour modes: PV_FLAT a constant (glass, Cortana's additive glow, or white
 * without normals), PV_SHADE the sun term sh_base + sh_mul * max(0, n . light), PV_FLASH that plus the flashlight beam. Same values as
 * the general loop below (which the object detail pass still uses), up to the rounding of the folded shade constants. */
enum { PV_FLAT, PV_SHADE, PV_FLASH, PV_LIT, PV_LIT_FLASH };   /* PV_LIT: OpenCE's ambient + light 0 + light 1 (draw_ctx.lit), one FIPR pair */

static inline __attribute__((always_inline)) void part_vertices(const model_t *m, const uint8_t *src, uint32_t vertex_count,
                                                                 const int skinned, const int mode, const float fr, const float fg,
                                                                 const float fb, const float sh_base, const float sh_mul) {
    const draw_ctx_t *c = &draw_ctx;
    const float us = m->uscale * (1.0f / 32767.0f), vs_ = m->vscale * (1.0f / 32767.0f);
    const float kx = frustum_x, ky = frustum_y, gkx = GUARD * frustum_x, gky = GUARD * frustum_y, nz = near_z, fz = frame_far_z;
    const float cx = scr_cx, cy = scr_cy, sx = scr_sx, sy = scr_sy;
    const uint32_t alpha = (uint32_t)draw_alpha << 24;
    const uint8_t keep_mask = m->distant || draw_no_far ? (uint8_t)~(1u << 1) : 0xFF;   /* distant or a shooter: retain near/side clipping, no far plane */
    const unsigned nodes = m->nodes;
    const float ar = c->amb[0], ag = c->amb[1], ab = c->amb[2], l0r = c->c0[0], l0g = c->c0[1], l0b = c->c0[2],
                l1r = c->c1[0], l1g = c->c1[1], l1b = c->c1[2];
    unsigned loaded = 0xFFFF;
    for (uint32_t i = 0; i < vertex_count; i++) {
        const uint8_t *vb = src + i * 24;
        SHZ_PREFETCH(vb + 48);
        const float *vs = (const float *)vb;
        unsigned n0 = 0;
        shz_vec3_t p;
        if (skinned) {   /* two node blend: node0 * weight0 + node1 * (1 - weight0) */
            n0 = vb[20];
            unsigned n1 = vb[21];
            float w = *(const uint16_t *)(vb + 22) * (1.0f / 32767.0f);
            if (n0 >= nodes) n0 = 0;
            if (n1 >= nodes) n1 = n0;
            if (n0 != loaded) {   /* vertices are stored by node (convert_models.py): a reload per node, not per vertex */
                shz_xmtrx_load_3x4(&c->node[n0]);
                loaded = n0;
            }
            p = shz_xmtrx_transform_point3(shz_vec3_init(vs[0], vs[1], vs[2]));
            if (w < 0.999f && n1 != n0) {   /* node 1's image by three dot products: XMTRX keeps node 0 */
                shz_vec4_t v4 = shz_vec4_init(vs[0], vs[1], vs[2], 1.0f);
                shz_vec3_t q = shz_vec3_init(shz_vec4_dot(c->row[n1][0], v4), shz_vec4_dot(c->row[n1][1], v4), shz_vec4_dot(c->row[n1][2], v4));
                p = shz_vec3_add(shz_vec3_scale(p, w), shz_vec3_scale(q, 1.0f - w));
            }
        } else {
            if (loaded) { shz_xmtrx_load_3x4(&c->node[0]); loaded = 0; }
            p = shz_xmtrx_transform_point3(shz_vec3_init(vs[0], vs[1], vs[2]));
        }
        float *o = &xf[i * XF_STRIDE];
        shz_dcache_alloc_line(o);   /* all eight floats of this 32 B record are written below */
        o[0] = p.x; o[1] = p.y; o[2] = p.z;
        const uint8_t oc = outcode_k(p.x, p.y, p.z, kx, ky, gkx, gky, nz, fz) & keep_mask;
        xf_out[i] = oc;
        const int16_t *uv = (const int16_t *)(vb + 16);
        o[3] = uv[0] * us;
        o[4] = uv[1] * vs_;
        float r = fr, g = fg, b = fb;
        if (mode == PV_LIT || mode == PV_LIT_FLASH) {
            const int8_t *n = (const int8_t *)(vb + 12);
            shz_vec2_t d = shz_vec3_dot2(shz_vec3_init((float)n[0], (float)n[1], (float)n[2]), c->light[n0], c->light1[n0]);
            const float d0 = d.x > 0 ? d.x : 0, d1 = d.y > 0 ? d.y : 0;
            r = ar + l0r * d0 + l1r * d1;
            g = ag + l0g * d0 + l1g * d1;
            b = ab + l0b * d0 + l1b * d1;
            if (mode == PV_LIT_FLASH) {
                float f = flashlight_term(&flash, p.x, p.y, p.z);
                r += f; g += f; b += f;
            }
        } else if (mode != PV_FLAT) {
            const int8_t *n = (const int8_t *)(vb + 12);
            float d = shz_vec3_dot(shz_vec3_init((float)n[0], (float)n[1], (float)n[2]), c->light[n0]);
            r = g = b = sh_base + sh_mul * (d > 0 ? d : 0);
            if (mode == PV_FLASH) {
                float f = flashlight_term(&flash, p.x, p.y, p.z);
                r += f; g += f; b += f;
            }
        }
        o[5] = r; o[6] = g; o[7] = b;
        if (!(oc & (OUT_NEAR | OUT_GUARD))) {   /* a triangle of such vertices needs no clipping: project and pack once here (mstrip_send) */
            float inv = shz_invf_fsrra(p.z);
            float *s = &xf_scr[i * 4];
            s[0] = cx + p.x * inv * sx;
            s[1] = cy - p.y * inv * sy;
            s[2] = inv;
            xf_argb[i] = pack_rgb(alpha, r, g, b);
        }
    }
}

/* Reflection pass vertices (env_mode), after part_vertices has done the base pass's exact positions, outcodes and projection: OpenCE's reflection
 * vertex program (env_reflect.h) per vertex. The unit normal comes to view space through the vertex's first node (as the lighting does), the eye
 * vector is E = -position (the camera is the view's origin), and R is rotated to the world by the view's axes (view_mat rows right, up, forward)
 * because the sphere map is indexed by the world direction. xf[i] gets the sphere uv and the colour oD1.rgb x (oD1.alpha x mask); the mask is the
 * vertex pad byte. Normals and the mask are the model's own (no skinned second node: the lighting ignores it too). */
static __attribute__((noinline)) void env_vertices(const model_t *m, const uint8_t *src, uint32_t vertex_count) {
    const draw_ctx_t *c = &draw_ctx;
    const float *ve = view_mat.elem;   /* column major: element 3 k + j is world axis k's j-th view coordinate */
    const shz_vec3_t axes[3] = { shz_vec3_init(ve[0], ve[3], ve[6]), shz_vec3_init(ve[1], ve[4], ve[7]), shz_vec3_init(ve[2], ve[5], ve[8]) };
    const uint32_t alpha = (uint32_t)draw_alpha << 24;
    unsigned loaded = 0xFFFF;
    for (uint32_t i = 0; i < vertex_count; i++) {
        const uint8_t *vb = src + i * 24;
        unsigned n0 = c->skinned ? vb[20] : 0;
        if (n0 >= m->nodes) n0 = 0;
        if (n0 != loaded) {
            shz_xmtrx_load_3x4(&c->node[n0]);
            loaded = n0;
        }
        const int8_t *n = (const int8_t *)(vb + 12);
        float *o = &xf[i * XF_STRIDE];
        shz_vec3_t normal = shz_vec3_normalize(shz_xmtrx_transform_vec3(shz_vec3_init((float)n[0], (float)n[1], (float)n[2])));
        env_vertex_t ev = env_vertex(normal, shz_vec3_init(-o[0], -o[1], -o[2]), axes, &env_shade, vb[15]);
        o[3] = ev.u; o[4] = ev.v;
        o[5] = ev.r; o[6] = ev.g; o[7] = ev.b;
        if (!(xf_out[i] & (OUT_NEAR | OUT_GUARD))) {   /* the projected copy part_vertices made: nearer by ENV_Z_BIAS, packed with this colour */
            xf_scr[i * 4 + 2] *= ENV_Z_BIAS;
            xf_argb[i] = pack_rgb(alpha, ev.r, ev.g, ev.b);
        }
    }
}

/* The x10 ring sheen's vertices (env_mode 2, draw_ring_part): env_vertices' maths, but the base uv stays (it addresses the mask) and the colour
 * takes the sphere map sampled along R (ring_probe); no vertex mask (the texture is the mask). */
static __attribute__((noinline)) void ring_vertices(const model_t *m, const uint8_t *src, uint32_t vertex_count) {
    const draw_ctx_t *c = &draw_ctx;
    const float *ve = view_mat.elem;
    const shz_vec3_t axes[3] = { shz_vec3_init(ve[0], ve[3], ve[6]), shz_vec3_init(ve[1], ve[4], ve[7]), shz_vec3_init(ve[2], ve[5], ve[8]) };
    const uint32_t alpha = (uint32_t)draw_alpha << 24;
    unsigned loaded = 0xFFFF;
    for (uint32_t i = 0; i < vertex_count; i++) {
        const uint8_t *vb = src + i * 24;
        unsigned n0 = c->skinned ? vb[20] : 0;
        if (n0 >= m->nodes) n0 = 0;
        if (n0 != loaded) {
            shz_xmtrx_load_3x4(&c->node[n0]);
            loaded = n0;
        }
        const int8_t *n = (const int8_t *)(vb + 12);
        float *o = &xf[i * XF_STRIDE];
        shz_vec3_t normal = shz_vec3_normalize(shz_xmtrx_transform_vec3(shz_vec3_init((float)n[0], (float)n[1], (float)n[2])));
        env_vertex_t ev = env_vertex(normal, shz_vec3_init(-o[0], -o[1], -o[2]), axes, &env_shade, 255u);
        float map[3];
        env_probe_sample(ring_probe, ev.u, ev.v, map);
        o[5] = ev.r * map[0]; o[6] = ev.g * map[1]; o[7] = ev.b * map[2];
        if (!(xf_out[i] & (OUT_NEAR | OUT_GUARD))) {
            xf_scr[i * 4 + 2] *= ENV_Z_BIAS;
            xf_argb[i] = pack_rgb(alpha, o[5], o[6], o[7]);
        }
    }
}

/* The matcap pass's vertices (env_mode 3, draw_matcap_part): env_vertices' normal through the vertex's first node, then matcap_vertex (matcap.h): the
 * chrome uv from the view space reflection, OpenCE's tints and Fresnel (env_shade) and the multipurpose RED mask (the pad byte), times the map's mean
 * colour and MATCAP_GAIN (matcap_mean). No rim fade (env_shade.pole_start 2: a model's normals are smooth). A vertex adding nothing is OUT_DARK. */
static float matcap_mean[3];
static __attribute__((noinline)) void matcap_vertices(const model_t *m, const uint8_t *src, uint32_t vertex_count) {
    const draw_ctx_t *c = &draw_ctx;
    const uint32_t alpha = (uint32_t)draw_alpha << 24;
    const float mr = matcap_mean[0], mg = matcap_mean[1], mb = matcap_mean[2];
    unsigned loaded = 0xFFFF;
    for (uint32_t i = 0; i < vertex_count; i++) {
        const uint8_t *vb = src + i * 24;
        unsigned n0 = c->skinned ? vb[20] : 0;
        if (n0 >= m->nodes) n0 = 0;
        if (n0 != loaded) {
            shz_xmtrx_load_3x4(&c->node[n0]);
            loaded = n0;
        }
        const int8_t *n = (const int8_t *)(vb + 12);
        float *o = &xf[i * XF_STRIDE];
        shz_vec3_t normal = shz_vec3_normalize(shz_xmtrx_transform_vec3(shz_vec3_init((float)n[0], (float)n[1], (float)n[2])));
        matcap_vertex_t mv = matcap_vertex(normal, shz_vec3_init(o[0], o[1], o[2]), NULL, &env_shade, vb[15]);
        o[3] = mv.u; o[4] = mv.v;
        o[5] = mv.r * mr; o[6] = mv.g * mg; o[7] = mv.b * mb;
        if (!(o[5] + o[6] + o[7] > 0.004f))
            xf_out[i] |= OUT_DARK;
        if (!(xf_out[i] & (OUT_NEAR | OUT_GUARD))) {   /* the projected copy part_vertices made: nearer by ENV_Z_BIAS, packed with this colour */
            xf_scr[i * 4 + 2] *= ENV_Z_BIAS;
            xf_argb[i] = pack_rgb(alpha, o[5], o[6], o[7]);
        }
    }
}

/* The glass reflection's vertices (env_mode 4 / 5, draw_glass_part; docs/CAMPAIGN_PRESENTATION.md "Glass"): the normal to view space through the vertex's
 * first node (env_vertices), glass_colour (OpenCE's lerp by max(N . -forward, 0)^2: -forward is -z in view space), and sphere 1 the WORLD sphere map uv
 * (glass_sphere_uv, R rotated by the view's axes) or sphere 0 the chrome matcap uv (matcap_glass_uv, the wall rim fade: panes are flat) times
 * glass_mean (the map's mean x MATCAP_GAIN). No vertex mask (the pad byte is not one for glass). Unfogged layer: scaled per vertex by what the fog
 * leaves. A vertex adding nothing is OUT_DARK. */
static float glass_mean[3];
static __attribute__((noinline)) void glass_vertices(const model_t *m, const uint8_t *src, uint32_t vertex_count, int sphere) {
    const draw_ctx_t *c = &draw_ctx;
    const float *ve = view_mat.elem;
    const shz_vec3_t axes[3] = { shz_vec3_init(ve[0], ve[3], ve[6]), shz_vec3_init(ve[1], ve[4], ve[7]), shz_vec3_init(ve[2], ve[5], ve[8]) };
    const uint32_t alpha = (uint32_t)draw_alpha << 24;
    const int fog = fog_on && fog_sent_valid;
    unsigned loaded = 0xFFFF;
    for (uint32_t i = 0; i < vertex_count; i++) {
        const uint8_t *vb = src + i * 24;
        unsigned n0 = c->skinned ? vb[20] : 0;
        if (n0 >= m->nodes) n0 = 0;
        if (n0 != loaded) {
            shz_xmtrx_load_3x4(&c->node[n0]);
            loaded = n0;
        }
        const int8_t *n = (const int8_t *)(vb + 12);
        float *o = &xf[i * XF_STRIDE];
        const shz_vec3_t normal = shz_vec3_normalize(shz_xmtrx_transform_vec3(shz_vec3_init((float)n[0], (float)n[1], (float)n[2])));
        const shz_vec3_t p = shz_vec3_init(o[0], o[1], o[2]);
        float u, v, len, rgb[3];
        float keep = sphere ? glass_sphere_uv(normal, shz_vec3_init(-p.x, -p.y, -p.z), axes, &u, &v)
                            : matcap_glass_uv(normal, p, MATCAP_POLE_START, MATCAP_POLE_SLOPE, &u, &v, &len);
        glass_colour(&glass_shade, -normal.z, rgb);
        if (fog && keep > 0.0f)
            keep *= 1.0f - shz_saturatef(atmofog_density_clipped(&fog_sent, fog_sent_clip, p.z));
        o[3] = u; o[4] = v;
        o[5] = rgb[0] * glass_mean[0] * keep; o[6] = rgb[1] * glass_mean[1] * keep; o[7] = rgb[2] * glass_mean[2] * keep;
        if (!(o[5] + o[6] + o[7] > 0.004f))
            xf_out[i] |= OUT_DARK;
        if (!(xf_out[i] & (OUT_NEAR | OUT_GUARD))) {   /* the projected copy part_vertices made: nearer by ENV_Z_BIAS, packed with this colour */
            xf_scr[i * 4 + 2] *= ENV_Z_BIAS;
            xf_argb[i] = pack_rgb(alpha, o[5], o[6], o[7]);
        }
    }
}

/* The code rain pass of the part draw_part just sent: its uv slid and scaled in place (xf[3], xf[4]: the base pass has already sent them), then the
 * recorded strips again under the tile's header. Colour is the base pass's (xf_argb: Cortana's flat additive level, its flicker included). */
static __attribute__((noinline)) void rain_replay(uint32_t vertex_count, uint32_t n) {
    const float phase = rain_phase;
    for (uint32_t i = 0; i < vertex_count; i++) {
        float *o = &xf[i * XF_STRIDE];
        o[3] *= RAIN_TILE;
        o[4] = o[4] * RAIN_TILE + phase;
    }
    pvr_prim(rain_hdr, sizeof(*rain_hdr));
    mstrip_open = 0;
    for (uint32_t k = 0; k < n && verts_left > 6; k++) {
        if (rain_seq[k] == RAIN_BREAK) mstrip_close();
        else mstrip_put(rain_seq[k]);
    }
    mstrip_close();
}

/* Dynamic lights on a model part (OBJECT LIGHTING value 2, src/dynlight.h): after part_vertices' base pass, the object's two lights (dyn_obj, view
 * space, dyn_object_prepare) added per vertex: the normal through the vertex's first node, as the lighting does. OpenCE's model point lights carry
 * no gel (rasterizer_xbox.c :1092-1150). Only lit parts call it (draw_part: not the flat glass, glow or screen colours). */
/* EXPERIMENTAL soft head self-shadow (user request 2026-10-21; NOT OpenCE: OpenCE objects never receive object shadows). For a shadow volume hero
 * (shadow_hero_capture), every vertex below the head (bip01 head, node 12 of Halo's biped skeleton) along world down is darkened by a feathered
 * column: full core within HEAD_SS_INNER x the head sphere's radius of the column's axis, fading to nothing at HEAD_SS_OUTER, and fading out over
 * HEAD_SS_LENGTH wu below the head. The head's own vertices are left alone. Per vertex: one dot, one square root, a smoothstep (SH4ZAM). */
#define HEAD_SS_NODE 12
#define HEAD_SS_INNER 0.7f
#define HEAD_SS_OUTER 1.8f
#define HEAD_SS_LENGTH 1.4f
#define HEAD_SS_DARK 0.45f
static struct { int on; float c[3], down[3], inner, outer; } head_ss;
static void dir_to_camera(const float d[3], float out[3]);
static void head_ss_prepare(const model_t *m, const placement_t *pl) {
    head_ss.on = 0;
    if (!draw_ctx.skinned || m->nodes <= HEAD_SS_NODE || !m->node_r || !m->node_c || !(m->node_r[HEAD_SS_NODE] > 0.0f)) return;
    const shz_vec4_t c = shz_vec4_init(m->node_c[HEAD_SS_NODE * 3], m->node_c[HEAD_SS_NODE * 3 + 1], m->node_c[HEAD_SS_NODE * 3 + 2], 1.0f);
    for (int a = 0; a < 3; a++) head_ss.c[a] = shz_vec4_dot(draw_ctx.row[HEAD_SS_NODE][a], c);
    static const float down[3] = { 0.0f, 0.0f, -1.0f };
    dir_to_camera(down, head_ss.down);
    const float r = m->node_r[HEAD_SS_NODE] * shz_fabsf(pl->scale);
    head_ss.inner = HEAD_SS_INNER * r;
    head_ss.outer = HEAD_SS_OUTER * r;
    head_ss.on = 1;
}
static __attribute__((noinline)) void head_ss_part_vertices(const model_t *m, const uint8_t *src, uint32_t vertex_count) {
    const draw_ctx_t *c = &draw_ctx;
    const uint32_t alpha = (uint32_t)draw_alpha << 24;
    const shz_vec3_t hc = shz_vec3_init(head_ss.c[0], head_ss.c[1], head_ss.c[2]), dn = shz_vec3_init(head_ss.down[0], head_ss.down[1], head_ss.down[2]);
    for (uint32_t i = 0; i < vertex_count; i++) {
        const uint8_t *vb = src + i * 24;
        if (c->skinned && vb[20] == HEAD_SS_NODE) continue;   /* the head does not shade itself */
        float *o = &xf[i * XF_STRIDE];
        const shz_vec3_t p = shz_vec3_sub(shz_vec3_init(o[0], o[1], o[2]), hc);
        const float t = shz_vec3_dot(p, dn);   /* distance below the head along world down */
        if (t <= 0.0f || t >= HEAD_SS_LENGTH) continue;
        const float perp2 = shz_vec3_dot(p, p) - t * t;
        if (perp2 >= head_ss.outer * head_ss.outer) continue;
        const float d = shz_sqrtf(perp2 > 0.0f ? perp2 : 0.0f);
        const float core = 1.0f - shz_smoothstepf_safe(d, head_ss.inner, head_ss.outer);   /* the feathered edge */
        const float k = 1.0f - HEAD_SS_DARK * core * (1.0f - t * (1.0f / HEAD_SS_LENGTH));
        o[5] *= k; o[6] *= k; o[7] *= k;
        if (!(xf_out[i] & (OUT_NEAR | OUT_GUARD)))
            xf_argb[i] = pack_rgb(alpha, o[5], o[6], o[7]);
    }
    (void)m;
}

static __attribute__((noinline)) void dyn_part_vertices(const model_t *m, const uint8_t *src, uint32_t vertex_count) {
    const draw_ctx_t *c = &draw_ctx;
    const uint32_t alpha = (uint32_t)draw_alpha << 24;
    for (uint32_t i = 0; i < vertex_count; i++) {
        const uint8_t *vb = src + i * 24;
        unsigned n0 = c->skinned ? vb[20] : 0;
        if (n0 >= m->nodes) n0 = 0;
        const float *e = c->node[n0].elem;
        const int8_t *n = (const int8_t *)(vb + 12);
        const float nx = (float)n[0], ny = (float)n[1], nz = (float)n[2];
        float *o = &xf[i * XF_STRIDE];
        float rgb[3] = { 0.0f, 0.0f, 0.0f };
        dynlight_shade(&dyn_obj, o[0], o[1], o[2], e[0] * nx + e[3] * ny + e[6] * nz, e[1] * nx + e[4] * ny + e[7] * nz,
                       e[2] * nx + e[5] * ny + e[8] * nz, rgb);
        if (rgb[0] + rgb[1] + rgb[2] <= 0.0f) continue;
        o[5] += rgb[0]; o[6] += rgb[1]; o[7] += rgb[2];
        if (!(xf_out[i] & (OUT_NEAR | OUT_GUARD)))
            xf_argb[i] = pack_rgb(alpha, o[5], o[6], o[7]);
    }
}

/* Screens (CE fidelity plan B3): a transparent generic / chicago shader (sotr, schi, scex) without the transparent-lit bit is drawn by OpenCE without
 * lighting (shaders.c shader_get_vertex_shader_permutation :250-345: permutation 5, the lit one, only with the bit). The port room-shaded them;
 * draw_part now gives such a part a flat colour at SCREEN_GLOW (the user's 2026-10-19 ruling against full-bright self-lit glows: the engine
 * exhaust's level, level.c update_glow_time; OpenCE's own level is the texture at 1.0). The lit list comes from bsp/<name>.dyl (export_dynamic_lights.py). */
#define SCREEN_GLOW 0.58f
static int draw_unlit;   /* the part being drawn is such a screen (draw_regions) */
static int shader_unlit_screen(const model_t *m, int shader) {
    if (shader < 0 || shader >= m->shaders || m->cortana || m->holo) return 0;   /* Cortana and the holo stand keep their own tuned levels */
    uint32_t tag;
    memcpy(&tag, m->data + m->off[4] + (unsigned)shader * 16, 4);
    const char *cls = asset_tag_class(tag);   /* classes are stored reversed */
    if (!cls || (memcmp(cls, "rtos", 4) && memcmp(cls, "ihcs", 4) && memcmp(cls, "xecs", 4))) return 0;
    return !dynlight_shader_lit(&dyn_set, tag);
}

/* One part through draw_ctx. Detail mode (draw_detail, object detail): the same part again under a detail layer header, the
 * base pass's exact transform, outcodes, cull and clip (noinline: one copy of the position code, so z matches the opaque pass
 * bit for bit); only the UV (the base uv times detail_su / sv, less the first vertex's whole texels, as draw_chunk) and the
 * colour (detail_fade.h 1 - f, no lighting or flashlight: the base pass has them) differ. */
/* Texture animation of a part (texanim.h) after the base pass wrote xf: the uv through this frame's transform, the colour by the fade gain
 * (the packed copy of an unclipped vertex as well). Before the reflection / matcap / ring passes, which write their own uv (the ring sheen keeps
 * the base uv: its mask moves with the map, as OpenCE's oT1). */
static __attribute__((noinline)) void texanim_part_apply(const texanim_xf_t *t, uint32_t vertex_count, int uv) {
    const uint32_t alpha = (uint32_t)draw_alpha << 24;
    const float gain = t->gain < 0.0f ? 0.0f : t->gain;
    if (!uv && gain == 1.0f) return;
    for (uint32_t i = 0; i < vertex_count; i++) {
        float *o = &xf[i * XF_STRIDE];
        if (uv) texanim_apply(t, &o[3], &o[4]);   /* a fade-only record (TEXANIM_GAIN without TEXANIM_UV) leaves the uv as it was */
        if (gain != 1.0f) {
            o[5] *= gain; o[6] *= gain; o[7] *= gain;
            if (!(xf_out[i] & (OUT_NEAR | OUT_GUARD))) xf_argb[i] = pack_rgb(alpha, o[5], o[6], o[7]);
        }
    }
}
/* Detail mode: OpenCE's detail uv is the ANIMATED base uv x the detail scale (rasterizer_xbox_models.c:2107-2141, oT1 = t x c[-84]), less the
 * first vertex's whole texels as draw_part does. */
static __attribute__((noinline)) void texanim_detail_uv(const texanim_xf_t *t, const uint8_t *src, uint32_t vertex_count, float us, float vs_) {
    float fu = 0.0f, fv = 0.0f;
    for (uint32_t i = 0; i < vertex_count; i++) {
        const int16_t *uv = (const int16_t *)(src + i * 24 + 16);
        float u = uv[0] * us, v = uv[1] * vs_;
        texanim_apply(t, &u, &v);
        u *= detail_su; v *= detail_sv;
        if (!i) { fu = shz_floorf(u); fv = shz_floorf(v); }
        xf[i * XF_STRIDE + 3] = u - fu;
        xf[i * XF_STRIDE + 4] = v - fv;
    }
}

static __attribute__((noinline)) void draw_part(const model_t *m, const uint8_t *part, int use_nrm, int cull) {
    uint32_t first_vertex, vertex_count, first_index, index_count;
    memcpy(&first_vertex, part + 4, 4);
    memcpy(&vertex_count, part + 8, 4);
    frame_transforms += vertex_count;
    memcpy(&first_index, part + 12, 4);
    memcpy(&index_count, part + 16, 4);
    const draw_ctx_t *c = &draw_ctx;
    const uint8_t *src = m->data + m->off[7] + first_vertex * 24;
    const float us = m->uscale * (1.0f / 32767.0f), vs_ = m->vscale * (1.0f / 32767.0f);
    float du = 0.0f, dv = 0.0f, fu = 0.0f, fv = 0.0f;
    if (detail_mode && vertex_count) {
        const int16_t *uv0 = (const int16_t *)(src + 16);
        du = us * detail_su; dv = vs_ * detail_sv;
        fu = shz_floorf(uv0[0] * du); fv = shz_floorf(uv0[1] * dv);
    }
    int loaded = -1;
    const float kx = frustum_x, ky = frustum_y, gkx = GUARD * frustum_x, gky = GUARD * frustum_y, nz = near_z, fz = frame_far_z;
    const uint32_t alpha = (uint32_t)draw_alpha << 24;
    const int timed = show_stats >= 2;
    uint64_t part_t0 = timed ? timer_us_gettime64() : 0;
    if (!detail_mode) {   /* the base pass: specialised loops (part_vertices) */
        int mode = PV_FLAT;
        float fr = 1.0f, fg = 1.0f, fb = 1.0f, sh_base = 0.0f, sh_mul = 0.0f;
        if (draw_kind == 4) { fr = glass_rgb[0]; fg = glass_rgb[1]; fb = glass_rgb[2]; }   /* glass: the record's tint pass colour, else the old wash */
        else if (m->cortana && draw_kind == 2) fr = fg = fb = brightness * cortana_level;
        else if (m->holo && draw_kind == 2) fr = fg = fb = brightness * holo_flicker;
        else if (draw_unlit) fr = fg = fb = brightness * SCREEN_GLOW;   /* an unlit sotr / schi screen (shader_unlit_screen) */
        else if (use_nrm && draw_kind != KIND_MULTIPLY) {   /* multiply stays flat white: the texel alone scales the frame */
            /* Space shots have no local lightmap. Lift the ship's ambient term so its dark Xbox texture remains visible against the sky. */
            const int space = cinema_mode && space_exterior;
            const float k = space ? 1.3f * brightness : brightness;
            sh_base = (space ? 0.65f : 0.45f) * k;
            sh_mul = (space ? 0.35f : 0.55f) * k;
            /* the flashlight lights actors and scenery too, not additive glow */
            const int flashed = flash_models && flash.power > 0.0f && draw_kind != 2 && c->flash_near;
            mode = c->lit ? (flashed ? PV_LIT_FLASH : PV_LIT) : flashed ? PV_FLASH : PV_SHADE;
        }
        if (c->skinned) {
            if (mode == PV_FLAT) part_vertices(m, src, vertex_count, 1, PV_FLAT, fr, fg, fb, 0, 0);
            else if (mode == PV_SHADE) part_vertices(m, src, vertex_count, 1, PV_SHADE, 0, 0, 0, sh_base, sh_mul);
            else if (mode == PV_FLASH) part_vertices(m, src, vertex_count, 1, PV_FLASH, 0, 0, 0, sh_base, sh_mul);
            else if (mode == PV_LIT) part_vertices(m, src, vertex_count, 1, PV_LIT, 0, 0, 0, 0, 0);
            else part_vertices(m, src, vertex_count, 1, PV_LIT_FLASH, 0, 0, 0, 0, 0);
        } else {
            if (mode == PV_FLAT) part_vertices(m, src, vertex_count, 0, PV_FLAT, fr, fg, fb, 0, 0);
            else if (mode == PV_SHADE) part_vertices(m, src, vertex_count, 0, PV_SHADE, 0, 0, 0, sh_base, sh_mul);
            else if (mode == PV_FLASH) part_vertices(m, src, vertex_count, 0, PV_FLASH, 0, 0, 0, sh_base, sh_mul);
            else if (mode == PV_LIT) part_vertices(m, src, vertex_count, 0, PV_LIT, 0, 0, 0, 0, 0);
            else part_vertices(m, src, vertex_count, 0, PV_LIT_FLASH, 0, 0, 0, 0, 0);
        }
        if (dyn_obj.count && mode != PV_FLAT) dyn_part_vertices(m, src, vertex_count);   /* OBJECT LIGHTING value 2: the object's dynamic lights */
        if (head_ss.on && mode != PV_FLAT) head_ss_part_vertices(m, src, vertex_count);   /* experimental soft head self-shadow of a volume hero */
        texanim_xf_t ta_xf;
        const texanim_rec_t *ta_rec = m->ta ? texanim_part(m, part, &ta_xf) : NULL;
        if (ta_rec) texanim_part_apply(&ta_xf, vertex_count, (ta_rec->flags & TEXANIM_UV) != 0);
        if (env_mode == 2)   /* the x10 ring sheen (draw_ring_part) */
            ring_vertices(m, src, vertex_count);
        else if (env_mode == 3)   /* the matcap pass (draw_matcap_part) */
            matcap_vertices(m, src, vertex_count);
        else if (env_mode >= 4)   /* the glass reflection (draw_glass_part): 4 the sphere map, 5 the chrome matcap */
            glass_vertices(m, src, vertex_count, env_mode == 4);
        else if (env_mode)   /* the reflection pass (draw_env_part passes use_nrm 0: the flat loop above): the same positions, its own uv and colour */
            env_vertices(m, src, vertex_count);
    } else
    for (uint32_t i = 0; i < vertex_count; i++) {
        const uint8_t *vb = src + i * 24;
        SHZ_PREFETCH(vb + 48);
        const float *vs = (const float *)vb;
        const int8_t *n = (const int8_t *)(vb + 12);
        const int16_t *uv = (const int16_t *)(vb + 16);
        unsigned n0 = 0, n1 = 0;
        float w = 1.0f;
        if (c->skinned) {   /* two node blend: node0 * weight0 + node1 * (1 - weight0) */
            n0 = vb[20]; n1 = vb[21];
            w = *(const uint16_t *)(vb + 22) * (1.0f / 32767.0f);   /* 2-aligned like the int16 uv above (it was a real _memcpy call per vertex) */
            if (n0 >= m->nodes) n0 = 0;
            if (n1 >= m->nodes) n1 = n0;
        }
        if ((int)n0 != loaded) {
            shz_xmtrx_load_3x4(&c->node[n0]);
            loaded = (int)n0;
        }
        shz_vec3_t p = shz_xmtrx_transform_point3(shz_vec3_init(vs[0], vs[1], vs[2]));
        if (w < 0.999f && n1 != n0) {   /* node 1's image by three dot products: XMTRX keeps node 0 for the next vertex */
            shz_vec4_t v4 = shz_vec4_init(vs[0], vs[1], vs[2], 1.0f);
            shz_vec3_t q = shz_vec3_init(shz_vec4_dot(c->row[n1][0], v4), shz_vec4_dot(c->row[n1][1], v4), shz_vec4_dot(c->row[n1][2], v4));
            p = shz_vec3_add(shz_vec3_scale(p, w), shz_vec3_scale(q, 1.0f - w));
        }
        float *o = &xf[i * XF_STRIDE];
        o[0] = p.x; o[1] = p.y; o[2] = p.z;
        xf_out[i] = outcode_k(p.x, p.y, p.z, kx, ky, gkx, gky, nz, fz);
        if (m->distant) xf_out[i] &= ~(1u << 1); /* retain near/side clipping */
        if (detail_mode) {
            o[3] = uv[0] * du - fu;
            o[4] = uv[1] * dv - fv;
            float dc = detail_fade_colour(detail_fade_at(detail_fade_p, shz_vec3_magnitude(p)));
            if (detail_mask) dc = detail_mask_colour(dc, vb[15], detail_mask == MODEL_DETAIL_MASK_RED_INVERSE);
            o[5] = o[6] = o[7] = dc;
            continue;
        }
        o[3] = uv[0] * us;
        o[4] = uv[1] * vs_;
        float shade = 1.0f;
        if (use_nrm && draw_kind != 4) {
            float d = shz_vec3_dot(shz_vec3_init((float)n[0], (float)n[1], (float)n[2]), c->light[n0]);
            float lit = d > 0 ? d : 0;
            /* Space shots have no local lightmap. Lift the ship's ambient term
             * so its dark Xbox texture remains visible against the sky. */
            shade = cinema_mode && space_exterior
                  ? (0.65f + 0.35f * lit) * 1.3f * brightness
                  : (0.45f + 0.55f * lit) * brightness;
        }
        float r, g, b;
        if (draw_kind == 4) {
            r = .65f; g = .78f; b = .90f;
        } else if (m->cortana && draw_kind == 2) {
            r = g = b = brightness * cortana_level;
        } else if (m->holo && draw_kind == 2) {
            r = g = b = brightness * holo_flicker;
        } else {
            r = g = b = shade;
            if (use_nrm && flash_models && flash.power > 0.0f && draw_kind != 2) {   /* the flashlight lights actors and scenery too, not additive glow */
                float f = flashlight_term(&flash, p.x, p.y, p.z);
                r += f; g += f; b += f;
            }
        }
        o[5] = r; o[6] = g; o[7] = b;
        if (!(xf_out[i] & (OUT_NEAR | OUT_GUARD))) {   /* a triangle of such vertices needs no clipping: project and pack once here (mstrip_send) */
            float inv = shz_invf_fsrra(p.z);
            float *s = &xf_scr[i * 4];
            s[0] = scr_cx + p.x * inv * scr_sx;
            s[1] = scr_cy - p.y * inv * scr_sy;
            s[2] = inv;
            xf_argb[i] = pack_rgb(alpha, r, g, b);
        }
    }
    if (detail_mode && m->ta && vertex_count) {   /* the detail layer follows the animated base uv (texanim_detail_uv) */
        texanim_xf_t ta_xf;
        const texanim_rec_t *ta_rec = texanim_part(m, part, &ta_xf);
        if (ta_rec && (ta_rec->flags & TEXANIM_UV)) texanim_detail_uv(&ta_xf, src, vertex_count, us, vs_);
    }
    uint64_t part_t1 = timed ? timer_us_gettime64() : 0;
    const uint16_t *idx = (const uint16_t *)(m->data + m->off[8]) + first_index;
    prof_parts++;
    prof_part_tris += index_count / 3;
    if (show_stats == STATS_ASSETS) asset_stats_part(&asset_stats, m->tag, vertex_count, index_count / 3);
    uint32_t s1 = UINT32_MAX, s2 = UINT32_MAX;   /* the running strip's last two vertices */
    mstrip_open = 0;
    const pvr_poly_hdr_t *const rain = detail_mode || env_mode ? NULL : rain_hdr;   /* Cortana's code rain: record what is sent (rain_replay) */
    uint32_t rain_n = 0;
    const uint8_t reject = env_mode >= 3 ? OUT_PLANES | OUT_DARK : OUT_PLANES;   /* the matcap and glass passes also drop a triangle that adds nothing */
    for (uint32_t i = 0; i + 2 < index_count && verts_left > 6; i += 3) {
        const uint32_t a = idx[i], b = idx[i + 1], cc = idx[i + 2];
        if (a >= vertex_count || b >= vertex_count || cc >= vertex_count)
            continue;
        if (xf_out[a] & xf_out[b] & xf_out[cc] & reject)
            continue;
        if (cull && back_facing(&xf[a * XF_STRIDE], &xf[b * XF_STRIDE], &xf[cc * XF_STRIDE]))
            continue;
        /* a triangle with no corner at the near plane or past the guard band needs no clipping: clip_emit would pass it on as it is */
        if (!((xf_out[a] | xf_out[b] | xf_out[cc]) & (OUT_NEAR | OUT_GUARD))) {
            if (detail_mode) { mstrip_close(); emit(&xf[a * XF_STRIDE], &xf[b * XF_STRIDE], &xf[cc * XF_STRIDE]); continue; }   /* its own oargb */
            uint32_t next = UINT32_MAX;   /* the corner not on the strip's last edge, when the triangle has that edge */
            if (mstrip_open) {
                if ((a == s1 && b == s2) || (a == s2 && b == s1)) next = cc;
                else if ((b == s1 && cc == s2) || (b == s2 && cc == s1)) next = a;
                else if ((a == s1 && cc == s2) || (a == s2 && cc == s1)) next = b;
            }
            if (next != UINT32_MAX) {
                mstrip_put(next);
                if (rain && rain_n < RAIN_SEQ_MAX) rain_seq[rain_n++] = (uint16_t)next;
                s1 = s2; s2 = next;
            } else {
                mstrip_close();
                mstrip_put(a); mstrip_put(b); mstrip_put(cc);
                if (rain && rain_n + 4 <= RAIN_SEQ_MAX) { rain_seq[rain_n++] = RAIN_BREAK; rain_seq[rain_n++] = (uint16_t)a; rain_seq[rain_n++] = (uint16_t)b; rain_seq[rain_n++] = (uint16_t)cc; }
                s1 = b; s2 = cc;
            }
            frame_triangles++;
        } else {
            mstrip_close();
            clip_emit(&xf[a * XF_STRIDE], &xf[b * XF_STRIDE], &xf[cc * XF_STRIDE]);
        }
    }
    mstrip_close();
    if (rain && rain_n && rain_n < RAIN_SEQ_MAX - 4)   /* a part that filled the record is left as it is: a half strip set would show seams */
        rain_replay(vertex_count, rain_n);
    if (timed) {
        uint64_t part_t2 = timer_us_gettime64();
        prof_part_vtx_us += (uint32_t)(part_t1 - part_t0);
        prof_part_tri_us += (uint32_t)(part_t2 - part_t1);
    }
}

/* A region's permutation for an object of this variant, as OpenCE objects.c object_select_random_region_permutations_by_variant:
 * one of the variant's permutations not flagged "cannot be chosen randomly", else one of variant 0's. OpenCE picks among several
 * at random; the port takes the first, and an object without a variant keeps the region's first permutation. */
static unsigned region_permutation(const model_t *m, unsigned first, unsigned count, int variant) {
    if (variant <= 0)
        return first;
    for (int want = variant; want >= 0; want = want ? 0 : -1)
        for (unsigned k = first; k < first + count && k < m->perms; k++) {
            const uint8_t *perm = m->data + m->off[2] + k * 48;
            uint32_t flags;
            int16_t v;
            memcpy(&flags, perm + 40, 4);
            memcpy(&v, perm + 44, 2);
            if (!(flags & 1) && v == want)
                return k;
        }
    return first;
}

/* models.c:832 model_get_marker_by_name for one instance: the model-level marker `name` (case-insensitive) whose instance's
 * region shows that permutation for `variant`. -> its node and the marker's local matrix. 0 when there is none (OpenCE's
 * node 0 fallback, objects.c:1979, only counts for an empty name). */
static int model_marker(const model_t *m, const char *name, int variant, unsigned *node, anim_mat_t *local) {
    for (unsigned i = 0; i < m->markers; i++) {
        const uint8_t *r = m->data + m->off[3] + i * 68;
        if (r[34] == 0xFF || strncasecmp((const char *)r, name, 32)) continue;   /* 0xFF: a permutation marker */
        int16_t nd;
        uint16_t first, count;
        memcpy(&nd, r + 32, 2);
        if (nd < 0 || nd >= m->nodes || r[34] >= m->regions) continue;
        memcpy(&first, m->data + m->off[1] + r[34] * 40 + 32, 2);
        memcpy(&count, m->data + m->off[1] + r[34] * 40 + 34, 2);
        if (!count || region_permutation(m, first, count, variant) - first != r[35]) continue;
        float q[4], t[3];
        memcpy(q, r + 36, 16); memcpy(t, r + 52, 12);
        *node = (unsigned)nd;
        anim_mat_from(q, t, local);
        return 1;
    }
    return 0;
}

/* A node's bind pose in model space: the default transforms down its parent chain (as cinematic_mount's bind[]). */
static void model_node_bind(const model_t *m, unsigned node, anim_mat_t *out) {
    unsigned chain[ANIM_MAX_NODES], n = 0;
    for (int k = (int)node; k >= 0 && n < ANIM_MAX_NODES && k < m->nodes; ) {
        chain[n++] = (unsigned)k;
        int16_t parent;
        memcpy(&parent, m->data + m->off[0] + 44 * k, 2);
        k = parent >= 0 && parent < k ? parent : -1;
    }
    anim_mat_identity(out);
    while (n--) {
        const uint8_t *nd = m->data + m->off[0] + 44 * chain[n];
        float q[4], t[3];
        anim_mat_t local, next;
        memcpy(t, nd + 8, 12); memcpy(q, nd + 20, 16);
        anim_mat_from(q, t, &local);
        anim_mat_mul(out, &local, &next);
        *out = next;
    }
}

/* A placement's model -> world matrix (row-major r, scale, position) as anim_mat_t. */
static void placement_matrix(const placement_t *pl, anim_mat_t *place) {
    float *e = place->elem;
    for (int k = 0; k < 3; k++) {   /* columns: the images of the model's x, y, z axes */
        e[k * 3 + 0] = pl->r[k] * pl->scale;
        e[k * 3 + 1] = pl->r[3 + k] * pl->scale;
        e[k * 3 + 2] = pl->r[6 + k] * pl->scale;
    }
    e[9] = pl->pos[0]; e[10] = pl->pos[1]; e[11] = pl->pos[2];
}

/* scnr local_north (scenario_definitions.h:253), read once from tags.pak: the struct is 3 tag references (16 each), the sky block (12),
 * type + flags (4), the scenario references block (12), then local_north at byte 76. a10's is 0.0 (checked in the shipped tags.pak);
 * 0 is also the fallback when the pak cannot be read. */
static float scenario_local_north(void) {
    static float north;
    static int done;
    if (done)
        return north;
    done = 1;
    if (!asset_tag_count() && asset_tagindex_open(map_file("tagindex.bin")) < 0)
        return north;
    uint32_t index = UINT32_MAX;
    for (uint32_t i = 0; i < asset_tag_count() && index == UINT32_MAX; i++) {
        const char *c = asset_tag_class(i);
        if (c && !memcmp(c, "rncs", 4))
            index = i;
    }
    asset_pak pak;
    if (index == UINT32_MAX || asset_pak_open(&pak, map_file("tags.pak")) < 0)
        return north;
    const asset_entry *e = asset_pak_find(&pak, index);
    float value;
    if (e && e->size >= 80 && !fseek((FILE *)pak.file, (long)e->offset + 76, SEEK_SET) && fread(&value, 4, 1, (FILE *)pak.file) == 1 &&
        value > -7.0f && value < 7.0f)
        north = value;
    asset_pak_close(&pak);
    return north;
}

/* A weapon's ammo / compass digit (rasterizer_xbox_transparent_geometry.c:2453, chicago numeric): the base bitmap tag holds one bitmap
 * per digit; numeric_counter (aim.c) gives the bitmap from counter = clamp(floor(limit * value + 0.5), 0, limit). value is the shader
 * animation function 0 (the weapon's ammo, rounds loaded / maximum: weapons.c:991) or, for an 8 bitmap plate, function 3 (the compass:
 * objects.c:2365-2377, 0.5 + signed_angular_difference(scenario local_north, atan2(forward.i, forward.j)) / 2pi pinned to 0..1, the last
 * value kept while |forward.k| >= 0.995). The bitmap count is the load-time scan of load_model.
 * Departures (docs/HUD.md): only the held first-person gun and arms show the player's ammo and heading. OpenCE reads each object's own
 * animation values; this port does not track a dropped or placed weapon's rounds_loaded, so every other model (a weapon on the floor,
 * an actor's rifle) shows a full magazine and the compass at north (value 1.0 / 0.5). The compass heading is the camera's forward,
 * not the weapon object's node 0 forward (the first-person gun follows the aim). */
static int numeric_entry(const model_t *m, unsigned shader) {
    int frames = m->num_frames[shader];
    if (frames <= 0)
        return m->tex[shader];
    int held = 0;
    for (unsigned k = 0; k < WPN_TYPES; k++) held |= m == gun_models[k] || m == hand_models[k];
    float value;
    if (frames == 8) {
        static float last_compass = 0.5f;
        if (held && fabsf(fwd_axis[2]) < 0.995f) {
            float d = shz_atan2f(fwd_axis[0], fwd_axis[1]) - scenario_local_north();   /* signed_angular_difference(local_north, heading) */
            if (d >= 3.14159265f) d -= 6.2831853f;
            if (d <= -3.14159265f) d += 6.2831853f;
            last_compass = 0.5f + 0.15915494f * d;
            last_compass = last_compass < 0.0f ? 0.0f : last_compass > 1.0f ? 1.0f : last_compass;
        }
        value = held ? last_compass : 0.5f;
    } else if (held) {
        int capacity = weapon_mag_capacity(&weapon);
        value = capacity > 0 ? (float)weapon.mag / (float)capacity : 0.0f;
    } else {
        value = 1.0f;
    }
    return m->num_first[shader] + numeric_counter(m->num_limit[shader], value, m->num_digit[shader], frames);
}

/* The reflection pass's header: the sphere map additive over the frame (rasterizer_xbox_models.c: colour = base x light + cube x tint x mask, the
 * second term is this pass), TR list, no z write, depth GEQUAL so it lands on exactly the pixels its own base pass drew, modulated by the vertex
 * colour (tint x mask), bilinear, uv clamped (the sphere map's edge is the -Z pole), no fog (the base pass has it, an additive layer must not add
 * the fog colour). Built per draw: a few microseconds a frame for the one visor, and no header kept per texture entry. */
static void env_header(const gpu_texture *t, const pak_texture *e, pvr_poly_hdr_t *out) {
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, pvr_format(e), e->side, TEX_H(e), t->mem, PVR_FILTER_BILINEAR);
    c.gen.culling = PVR_CULLING_NONE;
    c.gen.fog_type = PVR_FOG_DISABLE;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;   /* the visor is convex: 2 to 11 texels per pixel, the chain stops the shimmer */
    c.txr.env = PVR_TXRENV_MODULATE;
    c.txr.uv_clamp = PVR_UVCLAMP_UV;
    c.blend.src = PVR_BLEND_ONE;
    c.blend.dst = PVR_BLEND_ONE;
    pvr_poly_compile(out, &c);
}

/* The tessellated alternative k (1: 4x, 2: 16x triangles) of a part with a reflection: part record bytes 32..35 hold the alternative's part index + 1
 * (u16 each, env_levels.h); NULL when absent, out of range, or not the same shader. */
static const uint8_t *env_alt_part(const model_t *m, const uint8_t *part, unsigned k) {
    uint16_t alt;
    memcpy(&alt, part + 32 + 2 * (k - 1), 2);
    if (!alt || alt > m->parts)
        return NULL;
    const uint8_t *a = m->data + m->off[6] + (alt - 1u) * 40;
    return memcmp(a, part, 2) == 0 ? a : NULL;
}

/* The lighting reflection tint { alpha, r, g, b } of the placement being drawn (OpenCE render_lighting.reflection_tint_color): from the lightmap under the
 * object when the BSP has an object light grid (objlight.h, object_lights.c:2323-2386), else the OpenCE default (0.5, 1, 1, 1). Bounding sphere = the model
 * box's centre and half diagonal (HYPOTHESIS for OpenCE's object bounding sphere; the placement's yaw is ignored). */
static float draw_env_light[4] = { ENV_LIGHT_ALPHA, ENV_LIGHT_RGB, ENV_LIGHT_RGB, ENV_LIGHT_RGB };
/* The object's bounding sphere as the light grid queries take it (centre over its position at the box's mid height, half diagonal). */
static float object_sphere(const model_t *m, const placement_t *pl, float c[3]) {
    c[0] = pl->pos[0]; c[1] = pl->pos[1]; c[2] = pl->pos[2] + 0.5f * (m->lo[2] + m->hi[2]) * pl->scale;
    shz_vec3_t d = shz_vec3_init(m->hi[0] - m->lo[0], m->hi[1] - m->lo[1], m->hi[2] - m->lo[2]);
    return 0.5f * shz_sqrtf(shz_vec3_dot(d, d)) * pl->scale;
}
static void env_light_update(const model_t *m, const placement_t *pl, const objlight_lighting_t *L) {
    if (L) {   /* the placement's tracked lighting (placement_lighting): the same sample, smoothed as OpenCE smooths it */
        memcpy(draw_env_light, L->reflection_tint, sizeof(draw_env_light));
        return;
    }
    float c[3];
    float r = object_sphere(m, pl, c);
    objlight_reflection_tint(&light_grid, c, r, draw_env_light);
}

/* The object's lighting this frame (render_objects.c object_render_state_refresh, OpenCE trace in objlight.h): the five point sample at its
 * bounding sphere, moved toward by 0.03 per tick (0.012 for the shadow vector). Both passes of a frame share one update (light_frame). The
 * sample is taken again only when the object moved more than LIGHT_REQUERY (a standing object costs no query); a jump past LIGHT_JUMP (a
 * placement slot reused by another body, a teleport) takes the new sample whole, as OpenCE's rebuild does. NULL without a grid. */
#define LIGHT_REQUERY 0.05f
#define LIGHT_JUMP 2.0f
static const objlight_lighting_t *placement_lighting(uint32_t index, const model_t *m, const placement_t *pl) {
    if (!light_grid.layer_count || !placement_light || index >= placement_capacity)
        return NULL;
    placement_light_t *L = &placement_light[index];
    if (L->st.primed && L->frame == light_frame)
        return &L->st.lighting;
    float c[3];
    float r = object_sphere(m, pl, c);
    shz_vec3_t moved = shz_vec3_sub(shz_vec3_init(c[0], c[1], c[2]), shz_vec3_init(L->centre[0], L->centre[1], L->centre[2]));
    float moved2 = shz_vec3_dot(moved, moved);
    if (!L->st.primed || moved2 > LIGHT_JUMP * LIGHT_JUMP) {
        objlight_object(&light_grid, c, r, 0, &L->desired);
        L->st.primed = 0;
        objlight_state_update(&L->st, &L->desired, 1);
        memcpy(L->centre, c, sizeof(c));
    } else {
        if (moved2 > LIGHT_REQUERY * LIGHT_REQUERY) {
            objlight_object(&light_grid, c, r, 0, &L->desired);
            memcpy(L->centre, c, sizeof(c));
        }
        uint32_t ticks = gameplay.tick - L->tick;
        objlight_state_update(&L->st, &L->desired, ticks < 1 ? 1 : ticks > 30 ? 30 : ticks);
    }
    L->frame = light_frame;
    L->tick = gameplay.tick;
    return &L->st.lighting;
}

/* ---- dynamic lights (src/dynlight.h; the OpenCE trace and the departures are there) ---- */
/* Each .dyl object row is the static placement with its model tag and .pl position; each light the marker's matrix at the creation pose: the
 * placement times the marker node's bind pose times the marker (object_lights.c light_reconnect_to_map; scenery and devices never reconnect).
 * HYPOTHESIS: a machine's creation pose is its bind pose (OpenCE poses it at its initial position first). */
static void dyn_bind(void) {
    free(material_si); free(material_si_tex); material_si = NULL; material_si_tex = NULL;
    if (dyn_set.si_count && counts[0] && (material_si = malloc(counts[0] * sizeof(*material_si))) &&
        (material_si_tex = malloc(counts[0] * sizeof(*material_si_tex)))) {   /* the BSP materials' self-illumination rows and masks (draw_self_illum) */
        unsigned n = 0;
        for (uint32_t i = 0; i < counts[0]; i++) {
            const dynlight_si_t *r = dynlight_self_illum(&dyn_set, materials[i].shader);
            material_si[i] = r ? (int16_t)(r - dyn_set.si) : -1;
            material_si_tex[i] = r ? find_entry(r->bitmap, DYNLIGHT_SI_DATA_INDEX) : -1;
            n += material_si_tex[i] >= 0;
        }
        printf("Self-illumination: %u of %u materials\n", n, (unsigned)counts[0]);
    }
    if (!dyn_set.object_count) return;
    unsigned unbound = 0, unplaced = 0;
    for (uint32_t i = 0; i < dyn_set.object_count; i++) {
        const dynlight_object_def_t *o = &dyn_set.objects[i];
        dyn_set.placement[i] = -1;
        for (uint32_t j = 0; j < static_placement_count; j++) {
            const placement_t *pl = &placements[j];
            const float dx = pl->pos[0] - o->pos[0], dy = pl->pos[1] - o->pos[1], dz = pl->pos[2] - o->pos[2];
            if (models[pl->model].tag == o->model_tag && dx * dx + dy * dy + dz * dz < 1e-4f) { dyn_set.placement[i] = (int16_t)j; break; }
        }
        unbound += dyn_set.placement[i] < 0;
        memset(&dyn_set.state[i], 0, sizeof(dyn_set.state[i]));
    }
    for (uint32_t i = 0; i < dyn_set.light_count; i++) {
        const dynlight_light_def_t *L = &dyn_set.lights[i];
        const int j = dyn_set.placement[L->object];
        dyn_set.placed[i] = 0;
        if (j < 0) continue;
        const placement_t *pl = &placements[j];
        const model_t *m = &models[pl->model];
        unsigned node = 0;
        anim_mat_t local, place, bind, a, world;
        anim_mat_identity(&local);
        if (L->marker[0] && !model_marker(m, L->marker, pl->variant, &node, &local)) {   /* object_get_marker_by_name :1952-1990: node 0's matrix */
            unplaced++;
            node = 0;
            anim_mat_identity(&local);
        }
        placement_matrix(pl, &place);
        model_node_bind(m, node, &bind);
        anim_mat_mul(&place, &bind, &a);
        anim_mat_mul(&a, &local, &world);
        const float *e = world.elem;
        const shz_vec3_t f = shz_vec3_normalize(shz_vec3_init(e[0], e[1], e[2])), u = shz_vec3_normalize(shz_vec3_init(e[6], e[7], e[8]));
        float *p = dyn_set.pose[i];
        p[0] = e[9]; p[1] = e[10]; p[2] = e[11];
        p[3] = f.x; p[4] = f.y; p[5] = f.z;
        p[6] = u.x; p[7] = u.y; p[8] = u.z;
        dyn_set.cluster[i] = (int16_t)cluster_at(p);
        dyn_set.placed[i] = 1;
    }
    printf("Dynamic lights: %u lights on %u objects (%u objects without a placement, %u lights at node 0: no such marker in this permutation)\n",
           (unsigned)dyn_set.light_count, (unsigned)dyn_set.object_count, unbound, unplaced);
}

static int dyn_cluster_visible(int cluster, void *user) {
    (void)user;
    return cluster >= 0 && cluster < (int)counts[1] && cluster < 256 && visible[cluster];
}

/* Once a frame (render_world): the objects' incoming values (the device function modes, devices.c:273-350, else the exported constant), their
 * object functions at this game time, then this frame's lights (lights_preprocess_scene). Nothing unless OBJECT LIGHTING is value 2. */
static void dyn_frame_update(void) {
    dyn_lights_on = 0;
    dyn_frame.count = 0;
    dyn_obj.count = 0;
    if (object_lighting_mode != VIDEO_LIGHTING_LIGHTS || !dyn_set.light_count) return;
    const int live = campaign_mode && !cinema_mode;
    const uint32_t ticks = live ? gameplay.tick : (uint32_t)(timer_ms_gettime64() * 30 / 1000);
    for (uint32_t i = 0; i < dyn_set.object_count; i++) {
        const int j = dyn_set.placement[i];
        const placement_t *pl = j >= 0 ? &placements[j] : NULL;
        dyn_set.present[i] = pl && !pl->absent;
        if (!dyn_set.present[i]) continue;
        const dynlight_object_def_t *o = &dyn_set.objects[i];
        const device_t *dev = live && pl->device >= 0 && pl->device < DEVICE_NAMES ? &devices.dev[pl->device] : NULL;
        objfunc_device_t din;
        if (dev) {
            /* _device_function_locked (devices.c:306-332): unpowered, or a machine that does not operate automatically / is one sided / whose
             * change-once group changed, reads locked, unless it is fully open. (_machine_never_appears_locked_bit is not in the port's flags.) */
            float locked = dev->power == 0.0f ? 1.0f : 0.0f;
            if (dev->position_group >= 0 && (unsigned)dev->position_group < devices.group_count) {
                const device_group_t *g = &devices.groups[dev->position_group];
                if (dev->mflags & 3u) locked = 1.0f;
                if ((g->flags & DEVICE_GROUP_ONCE) && (g->flags & DEVICE_GROUP_CHANGED)) locked = 1.0f;
                if (dev->position == 1.0f) locked = 0.0f;
            }
            din = (objfunc_device_t){ dev->power, dev->power_velocity, dev->position, dev->position_velocity, dev->v_pow, dev->v_pos,
                                      (float)dev->delay_ticks, dev->delay_max, locked };
        }
        for (int k = 0; k < 4; k++)   /* no live device (a cutscene): its device inputs read 0 (HYPOTHESIS: the cutscene's machines are unpowered) */
            dyn_set.incoming[i][k] = o->in_mode[k] ? (dev ? objfunc_device_input(o->in_mode[k], &din) : 0.0f) : o->in_const[k];
    }
    dynlight_update_functions(&dyn_set, ticks);
    dynlight_frame(&dyn_set, &dyn_frame, cam, (float)ticks * (1.0f / 30.0f), dyn_cluster_visible, NULL);
    dyn_lights_on = dyn_frame.count > 0;
    dyn_world_left = DYN_WORLD_BUDGET;
}

/* find_point_lights_for_object (object_lights.c :1994-2056): the object's two brightest reaching lights, into view space for part_vertices'
 * pass (dyn_part_vertices). Called after build_ctx; dyn_obj.count goes back to 0 after the placement is drawn. */
static void dyn_object_prepare(const model_t *m, const placement_t *pl, uint32_t index) {
    dyn_obj.count = 0;
    if (!dyn_lights_on) return;
    float c[3];
    const float r = object_sphere(m, pl, c);
    int idx[DYNLIGHT_PER_OBJECT];
    const int n = dynlight_pick(&dyn_frame, &dyn_set, c, r, (int)index, idx);
    const float *ve = view_mat.elem;   /* column major: element 3 k + j is world axis k's j-th view coordinate, translation at 9..11 */
    for (int k = 0; k < n; k++) {
        dynlight_draw_light_t *d = &dyn_obj.l[dyn_obj.count++];
        dynlight_draw_world(&dyn_set, &dyn_frame.l[idx[k]], OBJ_LIGHT_GAIN * brightness, d);
        const float p[3] = { d->pos[0], d->pos[1], d->pos[2] }, f[3] = { d->fwd[0], d->fwd[1], d->fwd[2] };
        for (int j = 0; j < 3; j++) {
            d->pos[j] = ve[j] * p[0] + ve[3 + j] * p[1] + ve[6 + j] * p[2] + ve[9 + j];
            d->fwd[j] = ve[j] * f[0] + ve[3 + j] * f[1] + ve[6 + j] * f[2];
        }
        d->gel = NULL;   /* the model lights have no gel (rasterizer_xbox.c :1092-1150) */
    }
}

/* One part's reflection pass (the Chief's visor and armor, env_reflect.h): the part, or at level 2 / 3 its tessellated alternative (same surface, 4x / 16x
 * triangles, masks fitted again), through draw_part in env mode: the base pass's exact transform, outcodes, cull and clip. Needs the base map resident (the
 * opaque pass skips a part without it) and the sphere map. */
static void draw_env_part(const model_t *m, const uint8_t *part, unsigned shader, unsigned level) {
    const model_env_t *ev = &m->env[shader];
    if (m->tex[shader] < 0 || !textures[m->tex[shader]].mem)   /* resident only: the opaque pass already tried (and sized) the base map */
        return;
    gpu_texture *t = texture_for(env_texture(ev, level));
    if (!t)
        return;
    const uint8_t *alt1 = level >= ENV_LEVEL_TESS ? env_alt_part(m, part, 1) : NULL, *alt2 = level >= ENV_LEVEL_FULL ? env_alt_part(m, part, 2) : NULL;
    unsigned mesh = env_mesh_for_level(level, alt1 != NULL, alt2 != NULL);
    if (pose_part_culled(m, mesh ? (mesh == 2 ? alt2 : alt1) : part))   /* the part draw_part would take */
        return;
    float perp[3], para[3];   /* shader tint x lighting.reflection_tint.rgb (rasterizer_xbox_models.c:1748-1800), per channel with the lightmap lit tint */
    for (int k = 0; k < 3; k++) { perp[k] = ev->perp_tint[k] * draw_env_light[1 + k]; para[k] = ev->para_tint[k] * draw_env_light[1 + k]; }
    env_shade_init(&env_shade, perp, ev->perp_brightness, para, ev->para_brightness,
                   env_reflection_fraction(draw_env_distance, ev->falloff, ev->cutoff), draw_env_light[0], 1.0f, ev->mask_scale);
    env_shade_pole(&env_shade, mesh);
    pvr_poly_hdr_t header;
    env_header(t, &entries[ev->tex], &header);
    pvr_prim(&header, sizeof(header));
    if (mesh)
        part = mesh == 2 ? alt2 : alt1;   /* the tessellated alternative replaces the part; draw_part below is the one call site (test_object_detail_runtime counts them) */
    env_mode = 1;
    draw_part(m, part, 0, m->cull[shader]);
    env_mode = 0;
}

/* The x10 ring's water sheen (ENV_LEVEL_RING, tools/assets/ring_sheen.py): OpenCE's `halo inner ring` cube reflection, masked per pixel by the
 * multipurpose RED. Dreamcast adaptation: one additive GEQUAL pass of the part with the mask as its texture (base uv, wrapped: the ring repeats the
 * map six times) and as vertex colour env_vertex's tints and Fresnel times the sphere map sampled along R (env_probe.h), so the glint is Gouraud
 * between vertices; the coastlines are the mask's. Always drawn: no quality setting (the user's ruling 2026-10-20). */
static void draw_ring_part(const model_t *m, const uint8_t *part, unsigned shader) {
    const model_env_t *ev = &m->env[shader];
    if (m->tex[shader] < 0 || !textures[m->tex[shader]].mem)   /* resident only: the opaque pass drew the base */
        return;
    gpu_texture *t = texture_for(ev->mask);
    ring_probe = env_probe_for(ev->tex);
    if (!t || !ring_probe || pose_part_culled(m, part))
        return;
    float perp[3], para[3];
    for (int k = 0; k < 3; k++) { perp[k] = ev->perp_tint[k] * draw_env_light[1 + k]; para[k] = ev->para_tint[k] * draw_env_light[1 + k]; }
    env_shade_init(&env_shade, perp, ev->perp_brightness, para, ev->para_brightness,
                   env_reflection_fraction(draw_env_distance, ev->falloff, ev->cutoff), draw_env_light[0], 1.0f, ev->mask_scale);
    env_shade.pole_start = 2.0f;   /* no -Z cap fade: it hides sphere uv interpolation, and this pass samples the map at each vertex */
    pvr_poly_hdr_t header;
    env_header(t, &entries[ev->mask], &header);
    header.mode2 &= ~(3u << 15);   /* uv wrap, not env_header's clamp (KOS PVR_TA_PM2_UVCLAMP) */
    pvr_prim(&header, sizeof(header));
    env_mode = 2;
    draw_part(m, part, 0, m->cull[shader]);
    env_mode = 0;
}

/* The model matcap pass (matcap.h): an enemy's sheen record (ARMOUR REFLECTIONS MEDIUM or FULL, env_reflect.py SHEEN_ENV_SPEC) or the ridden vehicle's
 * reflection shaders (VEHICLE REFLECTIONS BASIC), one additive GEQUAL pass of the part over its own base pass, on the near mesh only (draw_regions lod 0;
 * the mask is baked on it). OpenCE's data says how much: the record's tints and brightness times the lighting's reflection tint, the shader's falloff /
 * cutoff fraction (none when it is 0: rasterizer_xbox_models.c:2046), the multipurpose RED mask per vertex. The picture is the shared chrome, tinted by the
 * sphere map's mean (env_probe.h). MATCAP_MODEL_BUDGET caps the transformed vertices per frame, enemies and the ridden vehicle together (the vehicle
 * draws first: placement priority); the TR list keeps FX_VERTEX_RESERVE. */
#define MATCAP_MODEL_BUDGET 4000
static uint32_t matcap_model_left;   /* set when the translucent model pass starts */
static pvr_ptr_t matcap_tex;
static pvr_poly_hdr_t matcap_hdr;
static uint8_t matcap_tex_state;   /* 0 untried, 1 ready, 2 no VRAM */
/* level_pvr_start / menu_pvr_start re-initialise the PVR, which takes the texture memory with it: the picture is made again on next use. */
static void matcap_tex_forget(void) { matcap_tex = NULL; matcap_tex_state = 0; }
/* The chrome picture (matcap_texture, 8 KB) and its header: env_header's (TR list, no culling, no fog: the base pass has it, no z write, depth GEQUAL,
 * modulated by the vertex colour, bilinear, uv clamped, ONE / ONE), lazily on first use. */
static int matcap_tex_ready(void) {
    if (matcap_tex_state == 0) {
        matcap_tex_state = 2;
        uint16_t *texels = memalign(32, MATCAP_SIDE * MATCAP_SIDE * sizeof(uint16_t));
        if (!texels)
            return 0;
        matcap_texture(texels, MATCAP_SIDE);
        matcap_tex = pvr_mem_malloc(MATCAP_SIDE * MATCAP_SIDE * sizeof(uint16_t));
        if (matcap_tex) {
            pvr_txr_load(texels, matcap_tex, MATCAP_SIDE * MATCAP_SIDE * sizeof(uint16_t));
            pvr_poly_cxt_t c;
            pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, MATCAP_SIDE, MATCAP_SIDE, matcap_tex, PVR_FILTER_BILINEAR);
            c.gen.culling = PVR_CULLING_NONE;
            c.gen.fog_type = PVR_FOG_DISABLE;
            c.depth.write = PVR_DEPTHWRITE_DISABLE;
            c.depth.comparison = PVR_DEPTHCMP_GEQUAL;
            c.txr.env = PVR_TXRENV_MODULATE;
            c.txr.uv_clamp = PVR_UVCLAMP_UV;
            c.blend.src = PVR_BLEND_ONE;
            c.blend.dst = PVR_BLEND_ONE;
            pvr_poly_compile(&matcap_hdr, &c);
            matcap_tex_state = 1;
        }
        free(texels);
    }
    return matcap_tex_state == 1;
}

static void draw_matcap_part(const model_t *m, const uint8_t *part, unsigned shader) {
    const model_env_t *ev = &m->env[shader];
    if (m->tex[shader] < 0 || !textures[m->tex[shader]].mem)   /* resident only: the opaque pass drew the base */
        return;
    const env_probe_t *p = env_probe_for(ev->tex);
    const float fraction = env_reflection_fraction(draw_env_distance, ev->falloff, ev->cutoff);   /* the elite's 10 / 12 wu fade */
    uint32_t vertex_count;
    memcpy(&vertex_count, part + 8, 4);
    if (!p || fraction <= 0.0f || vertex_count > matcap_model_left || verts_left <= FX_VERTEX_RESERVE + vertex_count || !matcap_tex_ready() ||
        pose_part_culled(m, part))
        return;
    float perp[3], para[3];   /* shader tint x lighting.reflection_tint.rgb (rasterizer_xbox_models.c:1748-1800) */
    for (int k = 0; k < 3; k++) { perp[k] = ev->perp_tint[k] * draw_env_light[1 + k]; para[k] = ev->para_tint[k] * draw_env_light[1 + k]; }
    env_shade_init(&env_shade, perp, ev->perp_brightness, para, ev->para_brightness, fraction, draw_env_light[0], 1.0f, ev->mask_scale);
    env_shade.pole_start = 2.0f;   /* no rim fade on a model */
    /* unfogged layer (as the walls): scaled by what the fog leaves at the object's depth along the view (the PVR fog table's) */
    const float fog_keep = fog_on && fog_sent_valid ? 1.0f - shz_saturatef(atmofog_density_clipped(&fog_sent, fog_sent_clip, draw_env_distance > 0.0f ? draw_env_distance : 0.0f)) : 1.0f;
    if (fog_keep <= 0.0f)
        return;
    for (int k = 0; k < 3; k++) matcap_mean[k] = p->mean[k] * MATCAP_GAIN * fog_keep;
    uint64_t t0 = show_stats ? timer_us_gettime64() : 0;
    pvr_prim(&matcap_hdr, sizeof(matcap_hdr));
    env_mode = 3;
    draw_part(m, part, 0, m->cull[shader]);
    env_mode = 0;
    matcap_model_left -= vertex_count;
    prof_mc_obj += vertex_count;
    if (show_stats) prof_refl_us += (uint32_t)(timer_us_gettime64() - t0);
}

/* One model glass part's reflection pass, after its tint and base passes (draw_regions; docs/CAMPAIGN_PRESENTATION.md "Glass"): OpenCE's additive cube
 * reflection (rasterizer_xbox_transparent_geometry.c:2958-3156). FULL (VEHICLE REFLECTIONS for a vehicle's glass, WALL REFLECTIONS for every other
 * object's): the baked sphere map (env_header); below FULL the chrome matcap tinted by the map's mean. Shares GLASS_VERTEX_BUDGET with the level's
 * glass; the TR list keeps FX_VERTEX_RESERVE. No pose cull here: the base pass just passed it. */
static void draw_glass_part(const model_t *m, const uint8_t *part, const model_env_t *ev, int cull) {
    uint32_t vertex_count;
    memcpy(&vertex_count, part + 8, 4);
    if (ev->tex < 0 || !(ev->perp_brightness > 0.0f || ev->para_brightness > 0.0f) || vertex_count > glass_left ||
        verts_left <= FX_VERTEX_RESERVE + vertex_count)
        return;
    glass_shade_set(ev->perp_tint, ev->perp_brightness, ev->para_tint, ev->para_brightness);
    gpu_texture *t = glass_refl_mode(draw_glass_vehicle ? vehicle_refl : env_refl, VIDEO_REFL_FULL, 1) == GLASS_REFL_SPHERE ? texture_for(ev->tex) : NULL;
    int mode = 4;
    if (t) {
        pvr_poly_hdr_t header;
        env_header(t, &entries[ev->tex], &header);
        pvr_prim(&header, sizeof(header));
        glass_mean[0] = glass_mean[1] = glass_mean[2] = 1.0f;
    } else {   /* below FULL, or the sphere map found no VRAM: the matcap */
        const env_probe_t *p = env_probe_for(ev->tex);
        if (!p || !matcap_tex_ready())
            return;
        for (int k = 0; k < 3; k++) glass_mean[k] = p->mean[k] * MATCAP_GAIN;
        pvr_prim(&matcap_hdr, sizeof(matcap_hdr));
        mode = 5;
    }
    glass_left -= vertex_count;
    const uint8_t kind = draw_kind, alpha = draw_alpha;
    draw_kind = 0;
    draw_alpha = 255;
    env_mode = mode;
    draw_part(m, part, 0, cull);
    env_mode = 0;
    draw_kind = kind;
    draw_alpha = alpha;
}

static void draw_regions(const model_t *m, int lod, int translucent, int variant) {
    for (unsigned r = 0; r < m->regions; r++) {
        uint16_t first_perm, perm_count;
        memcpy(&first_perm, m->data + m->off[1] + r * 40 + 32, 2);
        memcpy(&perm_count, m->data + m->off[1] + r * 40 + 34, 2);
        if (!perm_count || first_perm >= m->perms)
            continue;
        unsigned perm = region_permutation(m, first_perm, perm_count, variant);
        int16_t geom[2];
        memcpy(geom, m->data + m->off[2] + perm * 48 + 32, 4);
        int16_t g = geom[lod] >= 0 ? geom[lod] : geom[1 - lod];
        if (!lod && m->tier.rows) g = (int16_t)model_tier_geom(&m->tier, perm, draw_tier, g, m->geoms);   /* OBJECT DETAIL hero tier, or the cinematic Chief's */
        if (g < 0 || g >= m->geoms)
            continue;
        uint16_t first_part, part_count;
        memcpy(&first_part, m->data + m->off[5] + g * 8, 2);
        memcpy(&part_count, m->data + m->off[5] + g * 8 + 2, 2);
        for (unsigned q = 0; q < part_count && first_part + q < m->parts; q++) {
            const uint8_t *part = m->data + m->off[6] + (first_part + q) * 40;
            int16_t shader;
            uint16_t part_flags;
            memcpy(&shader, part, 2);
            memcpy(&part_flags, part + 2, 2);
            if (translucent && m->env && !detail_mode && draw_fade <= 0.0f && shader >= 0 && shader < m->shaders &&
                m->env[shader].min_level == ENV_LEVEL_RING && m->env[shader].tex >= 0 && m->kind[shader] == 0) {
                draw_ring_part(m, part, (unsigned)shader);
                continue;
            }
            if (translucent && m->env && !lod && !detail_mode && draw_fade <= 0.0f && shader >= 0 && shader < m->shaders) {
                if (draw_env_on &&   /* VEHICLE / ARMOUR REFLECTIONS (draw_models); the level picks visor or armour below */
                    env_texture(&m->env[shader], draw_env_level) >= 0 && m->kind[shader] == 0 &&
                    (cinema_mode || !(part_flags & PART_CINEMATIC_ONLY))) {
                    draw_env_part(m, part, (unsigned)shader, draw_env_level);   /* the reflection pass over the opaque pass's part (an opaque shader is not drawn in this one); the far mesh has none */
                    continue;
                }
                if (draw_matcap && m->kind[shader] == 0 && m->env[shader].tex >= 0 &&   /* the enemy's or the ridden vehicle's matcap (draw_models) */
                    (m->env[shader].min_level == ENV_LEVEL_SHEEN || draw_veh_matcap) && (cinema_mode || !(part_flags & PART_CINEMATIC_ONLY))) {
                    draw_matcap_part(m, part, (unsigned)shader);
                    continue;
                }
            }
            if (shader < 0 || shader >= m->shaders || (draw_fade > 0.0f ? !translucent : (m->kind[shader] != 0) != translucent))
                continue;   /* a fading body draws every part in the translucent pass */
            if (!cinema_mode && (part_flags & PART_CINEMATIC_ONLY))
                continue;
            if (detail_mode) {   /* object detail (draw_detail): the parts the opaque pass drew, under their shader's detail layer */
                const model_detail_t *dt = m->detail ? &m->detail[shader] : NULL;
                if (!dt || dt->tex < 0 || m->num_limit[shader] || model_detail_near_sq > dt->far_sq || !texture_for(m->tex[shader]))
                    continue;   /* no layer, past its grey mips, or the opaque pass skipped the part (no base texture) */
                gpu_texture *dtex = texture_for(dt->tex);
                if (!dtex) continue;
                detail_su = dt->su;
                detail_sv = dt->sv;
                detail_mask = dt->mask;
                const pvr_poly_hdr_t *header = dt->func == DETAIL_FUNC_MUL ? &dtex->detail_mul : &dtex->detail_mul2;
                detail_offset_n = dt->func == DETAIL_FUNC_MUL ? DETAIL_NEUTRAL_MUL : DETAIL_NEUTRAL_MUL2;
                pvr_prim(header, sizeof(*header));
                draw_part(m, part, 0, m->cull[shader]);
                continue;
            }
            uint8_t kind = m->kind[shader];
            int tex_scope = m->character ? TEXCAP_SCOPE_ACTOR : TEXCAP_SCOPE_NONE;   /* the performance cap reaches actors only */
            gpu_texture *t = texture_for_scope(m->num_limit[shader] ? numeric_entry(m, (unsigned)shader) : m->tex[shader], tex_scope);
            if (!t && m->num_limit[shader]) t = texture_for_scope(m->tex[shader], tex_scope);   /* digit upload failed: the static bitmap, not a blank part */
            if (!t && kind != 4) { draw_part_missing = 1; continue; }
            if (pose_part_culled(m, part)) continue;   /* beyond one plane with every node it moves: the triangle loop would reject all of it */
            /* glass (ENV_LEVEL_GLASS, docs "Glass"): OpenCE's tint pass, the base (diffuse / frost) pass if it has a map, the reflection (draw_glass_part) */
            const model_env_t *glass = translucent && m->has_glass && m->env[shader].glass && draw_fade <= 0.0f ? &m->env[shader] : NULL;
            if (glass && glass->tint) {
                glass_rgb_set(glass->tint);
                draw_kind = 4;   /* draw_part's flat glass colour */
                draw_alpha = 255;
                prim_world(&glass_tint_header);
                draw_part(m, part, 0, m->cull[shader]);
                glass_rgb_reset();
            }
            if (glass && !t) {   /* no diffuse map: the tint pass was its base */
                draw_glass_part(m, part, glass, m->cull[shader]);
                draw_kind = 0;
                draw_alpha = 255;
                continue;
            }
            draw_kind = kind;
            draw_alpha = kind == 4 ? 72 : 255;
            if (draw_fade > 0.0f) draw_alpha = (uint8_t)(draw_alpha * draw_fade);
            pvr_poly_hdr_t mul;
            if (t && kind == KIND_MULTIPLY) mul = multiply_header(&t->tr);
            const pvr_poly_hdr_t *header = !t ? &glass_header :
                !translucent ? &t->op : kind == 2 ? (m->cortana ? &t->add_full : &t->add) : kind == KIND_MULTIPLY ? &mul : &t->tr;
            prim_world(header);   /* the model fog (rasterizer_xbox_models.c); additive parts stay unfogged */
            if (m->cortana && kind == 2 && translucent && !lod && hero_tier >= MODEL_TIER_BALANCED && draw_fade <= 0.0f) {   /* her code rain: OBJECT DETAIL Balanced and up */
                gpu_texture *rt = texture_for(m->rain_tex);
                if (rt) {
                    rain_hdr = &rt->add_full;
                    rain_phase = shz_fmodf(fx_time, RAIN_PERIOD) * (1.0f / RAIN_PERIOD);
                }
            }
            draw_unlit = use_lighting && kind != 0 && kind != 4 && kind != KIND_MULTIPLY && shader_unlit_screen(m, shader);   /* B3: an unlit screen */
            draw_part(m, part, use_lighting, m->cull[shader]);
            draw_unlit = 0;
            rain_hdr = NULL;
            if (glass)
                draw_glass_part(m, part, glass, m->cull[shader]);   /* the reflection over the diffuse / frost base */
            draw_alpha = 255;
            draw_kind = 0;
        }
    }
}

/* A biped's idle: its graph's base animation at the placement's time, down the graph's tree, onto the model's nodes. */
static void pose_placement(const model_t *m, const animator_t *a, int cinema_anim, float mouth_aperture, anim_mat_t skin[]) {
    anim_orient_t o[ANIM_MAX_NODES];
    anim_mat_t world[ANIM_MAX_NODES], root;
    const anim_set_t *set = cinema_anim ? &m->cinema_set : &m->graph->set;
    const rig_t *rig = cinema_anim ? m->cinema_rig : m->rig;
    anim_mat_identity(&root);
    anim_orient_base(set, a->anim, a->t, o);
    if (mouth_aperture > 0.0f && m->mouth_anim >= 0) {
        if (cinema_anim)
            anim_orient_overlay_mapped(&m->graph->set, m->mouth_anim, 0, mouth_aperture, m->rig->map, m->nodes, o);
        else
            anim_orient_overlay(&m->graph->set, m->mouth_anim, 0, mouth_aperture, o);
    }
    anim_world(set, o, &root, world);
    rig_skin(rig, world, skin);
}

/* A biped's layered pose (M4), the order of OpenCE units.c:unit_preprocess_node_orientations (11327): the base clip, the fire overlay
 * (an actor's weapon overlay, actor_fire; -1: none; CONFIRMED apply site units.c:11358, docs/WEAPON_AUDIT.md M4), the soft ping overlay at full weight
 * (overlay_animation_apply, models/model_animations.c:1101, 11368-11376), then the blend against the pose the last state change left
 * (objects.c:2623-2640 interpolate_node_orientations, weight (index + 1) / count; DC: the from pose is recomputed from the frozen
 * prev clip and time, not snapshotted, so a retrigger inside a running blend blends from the older pose: a labelled approximation).
 * The weight is 1 (no blend) when blend_weight >= 1 or prev_anim < 0. */
typedef struct {
    int base_anim; float base_t;
    int fire_anim, fire_frame;
    int overlay_anim, overlay_frame;
    int prev_anim; float prev_t, blend_weight;
} pose_layers_t;

static void pose_layers(const model_t *m, const pose_layers_t *l, anim_mat_t skin[]) {
    anim_orient_t o[ANIM_MAX_NODES], from[ANIM_MAX_NODES];
    anim_mat_t world[ANIM_MAX_NODES], root;
    const anim_set_t *set = &m->graph->set;
    anim_mat_identity(&root);
    anim_orient_base(set, l->base_anim, l->base_t, o);
    if (l->fire_anim >= 0) anim_orient_overlay(set, l->fire_anim, l->fire_frame, 1.0f, o);
    if (l->overlay_anim >= 0) anim_orient_overlay(set, l->overlay_anim, l->overlay_frame, 1.0f, o);
    if (l->prev_anim >= 0 && l->blend_weight < 1.0f) {
        anim_orient_base(set, l->prev_anim, l->prev_t, from);
        anim_orient_blend(from, o, set->node_count, l->blend_weight);
    }
    anim_world(set, o, &root, world);
    rig_skin(m->rig, world, skin);
}

/* The gameplay animator of a live actor: the blend is (index + 1) / count while count is non-zero (objects.c:3843 index++ per tick,
 * then the animation is cleared at index >= count). The overlay frame is a whole tick (one frame per 30 Hz tick, no time scaling). */
static void pose_actor(const model_t *m, const gameplay_animator_t *an, const actor_fire_t *fire, anim_mat_t skin[]) {
    int fire_anim = fire && fire->active ? fire->clip : -1;   /* the weapon overlay: after the base clip, before the soft ping (units.c:11358) */
    pose_layers_t l = { an->base.anim, an->base.t, fire_anim, fire_anim >= 0 ? fire->frame : 0, an->overlay.anim, (int)an->overlay.t,
                        an->blend.prev_anim, an->blend.prev_t, 1.0f };
    if (an->blend.count) l.blend_weight = (float)(an->blend.index + 1u) / (float)an->blend.count;
    pose_layers(m, &l, skin);
}

/* A body (corpse_pool slot): the death clip at its pose time, held at frame_count - 2 like the dying biped (units.c:10351-10391:
 * result 2 at the last frame, --frame_index; the pose is built from the counter, objects.c:2529), blended 3 ticks from the pose the
 * actor was in when it died. */
#define DEATH_BLEND_TICKS 3   /* units.c:6804 object_start_interpolation(unit, 3) for a ping / kill */
#define STATE_BLEND_TICKS 6   /* units.c:10027-10050 unit_animation_compute_interpolation_frame_count: an ordinary state change (idle <-> move, a
                               * hard ping's return to its desired state, the dying state set from the seat's landing-dead clip) */
static float corpse_hold_time(const model_t *m, const corpse_t *c, uint32_t tick) {
    float t = corpse_pose_time(c, tick);
    int hold = anim_dying_hold_frame(&m->graph->set, c->clip);
    return hold >= 0 && t > (float)hold ? (float)hold : t;
}

static void pose_corpse(const model_t *m, const corpse_t *c, int slot, anim_mat_t skin[]) {
    uint32_t age = gameplay.tick > c->start_tick ? gameplay.tick - c->start_tick : 0;
    pose_layers_t l = { c->clip, corpse_hold_time(m, c, gameplay.tick), -1, 0, -1, 0,
                        corpse_blend[slot].prev_anim, corpse_blend[slot].prev_t, 1.0f };
    unsigned ticks = corpse_blend[slot].ticks;
    if (age < ticks) l.blend_weight = (float)(age + 1u) / (float)ticks;
    pose_layers(m, &l, skin);
}

/* Dead bodies fade (Dreamcast departure, the user's rulings 2026-10-19; docs/PERF_NOTES.md): OpenCE keeps a dead unit as a persistent object
 * and collects garbage only under pressure and never while a player sees it (objects.c objects_garbage_collection 4104-4252, corpse.h).
 * The port is CPU bound on skinned vertices and a body costs what a live actor costs to draw, so every actor body (enemies and marines
 * alike) holds its last frame CORPSE_FADE_DELAY ticks after its death clip ends, fades out over CORPSE_FADE_TICKS on the translucent list,
 * then leaves the pool. Only hero assets (HERO_MODELS) and the player's own body stay. */
#define CORPSE_FADE_DELAY 30   /* 1 s at 30 ticks */
#define CORPSE_FADE_TICKS 15
static float corpse_fade_alpha(const corpse_t *c) {
    if (c->is_player || c->placed)   /* the scenario's placed-dead bodies are _object_cannot_be_garbage (units.c:4786): they stay (budget: docs/CAMPAIGN_RUNTIME.md) */
        return 1.0f;
    const char *name = asset_tag_name(c->model_tag);
    for (unsigned h = 0; name && h < sizeof(HERO_MODELS) / sizeof(HERO_MODELS[0]); h++)
        if (!strcmp(name, HERO_MODELS[h])) return 1.0f;
    uint32_t start = c->start_tick + c->clip_frames + CORPSE_FADE_DELAY;
    if (gameplay.tick <= start) return 1.0f;
    uint32_t t = gameplay.tick - start;
    return t >= CORPSE_FADE_TICKS ? 0.0f : 1.0f - (float)t * (1.0f / CORPSE_FADE_TICKS);
}

/* Characters behind walls (Dreamcast departure, the user's ruling 2026-10-19; docs/PERF_NOTES.md): OpenCE draws an object whose cluster the
 * portals reach (render visibility), so a crewman behind a bulkhead in a visible room is drawn whole, about 1 ms of skinned vertices. A
 * gameplay actor or a body is skipped only when it is wholly hidden: seven sight rays from the eye (coll_trace_vision: the solid BSP hull;
 * glass and force fields, material types 9 and 10, let the ray through) to its feet, chest and head and to both sides of its chest and
 * head (its radius plus a margin, across the view) are all blocked. A partly visible enemy is always drawn (the user's rule: never cull a
 * target that peeks out). Never culled: an actor shooting at the player, anything closer than OCCL_NEAR. Each is re-tested every
 * OCCL_RETEST frames, staggered, and stays drawn OCCL_HOLD frames after a ray last reached it, so nobody pops in late stepping out of
 * cover. Doors and scenery do not hide anything (not in the ray). Cutscenes are not tested. */
#define OCCL_RETEST 4
#define OCCL_HOLD 15
#define OCCL_NEAR 4.0f
#define OCCL_SLOTS (GP_MAX_ACTORS + CORPSE_MAX)
static struct { uint32_t tested, seen; uint8_t valid; } occl[OCCL_SLOTS];
static uint32_t occl_frame, prof_occluded, occluded_f;

static int sight_ray_clear(const float to[3]) {
    float from[3] = { cam[0], cam[1], cam[2] }, end[3] = { to[0], to[1], to[2] };
    for (int hop = 0; hop < 3; hop++) {   /* through at most a few panes of glass */
        coll_trace_t t;
        if (!coll_trace_vision(from, end, &t)) return 1;
        if (t.material != 9 && t.material != 10) return 0;
        for (int k = 0; k < 3; k++) from[k] += (end[k] - from[k]) * t.fraction;
        float dx = end[0] - from[0], dy = end[1] - from[1], dz = end[2] - from[2];
        float len2 = dx * dx + dy * dy + dz * dz;
        if (len2 < 1e-4f) return 1;
        float step = 0.02f * shz_inv_sqrtf(len2);   /* past the pane */
        for (int k = 0; k < 3; k++) from[k] += (end[k] - from[k]) * step;
    }
    return 1;
}

static int placement_shooter(const placement_t *pl);

/* 1: the placement is a gameplay actor or a body that no sight ray reached lately. translucent: the second pass reuses the first's answer. */
static int character_hidden(const placement_t *pl, int translucent) {
    if (cinema_mode || !coll_loaded()) return 0;
    int slot;
    float h, rad;
    if (pl->actor >= 0 && pl->actor < GP_MAX_ACTORS) {
        slot = pl->actor; h = gameplay.actors[pl->actor].height; rad = gameplay.actors[pl->actor].radius;
        if (placement_shooter(pl)) return 0;   /* shooting at the player: always drawn */
    } else if (pl->corpse) { slot = GP_MAX_ACTORS + pl->corpse - 1; h = 0.3f; rad = 0.5f; }   /* a body lies flat: wide, low */
    else return 0;
    if (h <= 0.0f) h = 0.6f;
    if (rad <= 0.0f) rad = 0.2f;
    float dx = pl->pos[0] - cam[0], dy = pl->pos[1] - cam[1], d2 = dx * dx + dy * dy;
    if (d2 < OCCL_NEAR * OCCL_NEAR) { occl[slot].valid = 0; return 0; }
    if (!translucent && (!occl[slot].valid || occl_frame - occl[slot].tested >= OCCL_RETEST)) {
        if (!occl[slot].valid) occl[slot].seen = occl_frame;   /* a new actor starts drawn */
        occl[slot].valid = 1;
        occl[slot].tested = occl_frame - (uint32_t)(slot & (OCCL_RETEST - 1));   /* staggered */
        /* across the view in XY: the side points sit on the silhouette's edges, a margin past the body radius */
        float inv = shz_inv_sqrtf(d2), sx = -dy * inv * (rad + 0.1f), sy = dx * inv * (rad + 0.1f);
        static const float pts[7][2] = { { 0.95f, 0 }, { 0.55f, 0 }, { 0.1f, 0 }, { 0.55f, 1 }, { 0.55f, -1 }, { 0.9f, 1 }, { 0.9f, -1 } };
        for (int r = 0; r < 7; r++) {
            float p[3] = { pl->pos[0] + sx * pts[r][1], pl->pos[1] + sy * pts[r][1], pl->pos[2] + h * pts[r][0] };
            if (sight_ray_clear(p)) { occl[slot].seen = occl_frame; break; }
        }
    }
    int hidden = occl_frame - occl[slot].seen > OCCL_HOLD;
    if (hidden && !translucent) prof_occluded++;
    return hidden;
}

static int chunk_key_cmp(const void *a, const void *b);

/* Root remains source-rate motion; only the root-relative limb picture is sampled.
 * Return world centre/basis so view selection, distance and drawing share the same transform. */
static void card_root_transform(const placement_t *pl, const anim_mat_t *root, const float local_centre[3],
                                float centre[3], float r[9]) {
    /* pl->r and r are row-major; a row-major 3x3 read as a SH4ZAM (column-major) matrix is the transpose,
     * so the _transpose transform is the row-major matrix times a vector. */
    const shz_mat3x3_t *place = (const shz_mat3x3_t *)pl->r;
    for (int col = 0; col < 3; col++) {
        shz_vec3_t axis = shz_mat3x3_transform_vec3_transpose(place, root->col[col]);
        r[col] = axis.x; r[3 + col] = axis.y; r[6 + col] = axis.z;
    }
    shz_vec3_t shift = shz_vec3_add(
        shz_mat3x3_transform_vec3_transpose(place, root->col[3]),
        shz_mat3x3_transform_vec3_transpose((const shz_mat3x3_t *)r,
                                            shz_vec3_init(local_centre[0], local_centre[1], local_centre[2])));
    shz_vec3_t world = shz_vec3_add(shz_vec3_init(pl->pos[0], pl->pos[1], pl->pos[2]),
                                    shz_vec3_scale(shift, pl->scale));
    centre[0] = world.x; centre[1] = world.y; centre[2] = world.z;
}

/* Only a placement that asks for a card (byte 29 / REPRESENTATION 2) may be drawn as one. A model's atlas is per model (a sibling placement asked for it), so an unmarked or mesh placement
 * of the same model must not inherit it: Default stays the mesh rules (OpenCE draws every object as a mesh), and a mesh
 * actor needs no card pose either. */
static int far_scenery(const placement_t *pl);
static int placement_may_card(const model_t *m, const placement_t *pl) {
    if (m->machine || pl->kind == 5) return 0;   /* doors, gates and other machines are never cards */
    if (far_scenery(pl)) return 0;               /* trees, rocks and other static scenery: the low LOD, never a card (the user's ruling 2026-10-19) */
    return pl->representation == 2;
}

/* A live actor engaging the player (gameplay.c: GP_ATTACK with the player as target). */
/* ... and an enemy carrying a sniper rifle at any time (the user's ruling 2026-10-19: a sniper can hit the player from far off, so the
 * player must see him to shoot back). Such placements skip every range, pixel, list and far-plane cull and the wall cull; they still
 * draw their lowest version past the character LOD line. */
static int actor_shooter(int actor) {
    if (cinema_mode || actor < 0 || actor >= GP_MAX_ACTORS) return 0;
    const gameplay_actor_t *a = &gameplay.actors[actor];
    if (!a->occupied || a->state == GP_DEAD) return 0;
    if (a->state == GP_ATTACK && a->target == -1) return 1;
    return a->weapon == WPN_SNIPER && faction_hostile_to_player(a->faction);   /* an enemy of the player: a sentinel allied by a script is not */
}
static int placement_shooter(const placement_t *pl) { return actor_shooter(pl->actor); }

/* How far a placement is considered: a card-capable placement with a resident atlas out to CARD_FAR, the rest MODEL_FAR,
 * unless the .pl row carries its own draw distance (placement_t.cull, tenths of a wu; cinematics ignore it, draw_models
 * never applies reach there). */
#define CULL_UNIT 0.1f
/* OBJECT DISTANCE (VIDEO WORLD tab; Dreamcast departure, the user's rulings 2026-10-19 and 2026-10-20). OpenCE has no draw distance for objects: it
 * culls a model only by detail_cutoff_pixels[0] (models/models.c, render_model) and by the structure's PVS and per-cluster frustum
 * (structures/structure_visibility.c, structure_visibility_find_objects), and it fades nothing in (render_objects.c: the only fade is a shadow's).
 * The Xbox skins and lights models in the vertex shader (rasterizer/xbox/rasterizer_xbox.c, rasterizer_set_model_lighting / _skinning); the PVR has none, so
 * every object vertex is SH4 work (about 2-3 us each, PERF_NOTES). The slider caps that work for the objects that are many and rarely matter:
 * props (static scenery: rocks, trees, crates), vehicles, and allied / neutral bipeds. Enemies keep the MODEL_FAR rule, shooters and snipers are
 * never culled (placement_shooter). object_far is video_object_distance[], 0 = the far clip; the reach never passes far_gameplay. Within the
 * last REACH_FADE share of the reach the object fades in on the translucent list instead of popping. */
static float object_far;   /* video_apply_options: wu, 0 = far_gameplay */
static int scenery_option = VIDEO_DRAW_DEFAULT;
/* Where far scenery switches to its low version per draw distance (the user's ruling 2026-10-19): 60% (Performance) always low, 80% at
 * 16 wu, 100% at 24 wu; the 5% steps between (2026-10-21) go linearly, 50% and 55% always low like 60%. */
static const float scenery_low_by_option[VIDEO_DRAW_COUNT] = { 0.0f, 0.0f, 0.0f, 4.0f, 8.0f, 12.0f, 16.0f, 18.0f, 20.0f, 22.0f, 24.0f };
static float object_reach(void) {
    return object_far > 0.0f && object_far < far_gameplay ? object_far : far_gameplay;
}

static int far_scenery(const placement_t *pl) {   /* forward declared above placement_may_card; the seated Chief is not scenery (he took its reach and low LOD) */
    return !cinema_mode && pl->kind == 0 && !pl->cinema_anim && !pl->cull && pl->actor < 0 && !pl->corpse && !pl->vehicle && !pl->seated;
}

/* The fade (the user's ruling 2026-10-19: fade in, never pop): within the last REACH_FADE share of the reach the object is drawn on the
 * translucent list at an alpha that ramps to 0 at the reach. 1 = opaque. */
#define REACH_FADE 0.15f
static float reach_fade(float reach, float dist2) {
    float start = reach * (1.0f - REACH_FADE);
    if (dist2 <= start * start) return 1.0f;
    float a = (reach - shz_sqrtf(dist2)) * shz_invf(reach * REACH_FADE);
    return a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a;
}

/* 1: the vehicle in vehicles.v[slot] keeps the far clip and never fades: the player aboard (driver, gunner or passenger), or a shooter at its
 * controls or in any seat (placement_shooter: a Banshee or Ghost attacking the player must not vanish while its pilot is drawn). */
static int vehicle_reach_exempt(int slot) {
    const vehicle_t *v = &vehicles.v[slot];
    if (slot == player_vehicle || v->driver == 0 || v->gunner == 0) return 1;
    if (v->driver > 0 && actor_shooter(v->driver - 1)) return 1;
    if (v->gunner > 0 && actor_shooter(v->gunner - 1)) return 1;
    for (int s = 0; s < VEHICLE_MAX_SEATS; s++) {
        if (v->rider[s] == 1) return 1;
        if (v->rider[s] == 2 && v->rider_actor[s] && actor_shooter(v->rider_actor[s] - 1)) return 1;
    }
    return 0;
}

/* The reach the OBJECT DISTANCE rules give a placement, in wu; 0 when none applies (then MODEL_FAR / CARD_FAR / the .pl cull stand). *fades: 1 when
 * the last REACH_FADE share is an alpha ramp. Vehicles and the Chief in a vehicle first (placement_reach is vehicle, then the rest).
 *  - vehicle: the slider, or the far clip without a fade when vehicle_reach_exempt (a gameplay vehicle is a mesh out to the far plane, never a card;
 *    its pixel cutoffs cull it, vehicle_lod);
 *  - the seated Chief: his vehicle's, so the far clip (he was far scenery: faded and went low past 16 wu);
 *  - an AI rider (actor_vehicle): the vehicle's reach and exemption, so the crew is drawn while the Warthog is;
 *  - an actor that is not hostile to the player and not a shooter (marines, neutrals): the slider; hostile ones keep MODEL_FAR;
 *  - far scenery: the slider. */
static float object_reach_rule(const model_t *m, const placement_t *pl, int *fades) {
    *fades = 0;
    if (cinema_mode || m->distant) return 0.0f;
    if (pl->vehicle) {
        if (vehicle_reach_exempt(pl->vehicle - 1)) return far_gameplay;
        *fades = 1;
        return object_reach();
    }
    if (pl->seated) return far_gameplay;
    if (pl->actor >= 0) {
        if (pl->actor >= GP_MAX_ACTORS || pl->cull || pl->corpse) return 0.0f;
        int veh = actor_vehicle[pl->actor];
        if (veh) {
            if (vehicle_reach_exempt(veh - 1)) return far_gameplay;
            *fades = 1;
            return object_reach();
        }
        if (actor_shooter(pl->actor) || faction_hostile_to_player(gameplay.actors[pl->actor].faction) || placement_may_card(m, pl)) return 0.0f;
        *fades = 1;
        return object_reach();
    }
    if (far_scenery(pl)) {
        *fades = 1;
        return object_reach();
    }
    /* Doors, panels and light fixtures (machine, control, light fixture rows): their old MODEL_FAR reach, faded over its last REACH_FADE instead of
     * popping (the user's ask 2026-10-21; trees and rocks already fade). Not the slider: same reach, same vertex cost. A fading door draws in the
     * translucent pass only, so door_drawn stays unset and the door gate floods through it. */
    if (pl->kind >= 5 && pl->kind <= 7 && !pl->cinema_anim && !pl->cull && !pl->corpse && !placement_may_card(m, pl)) {
        *fades = 1;
        return MODEL_FAR;
    }
    return 0.0f;
}

static float placement_reach(const model_t *m, const placement_t *pl, int translucent) {
    int fades;
    float rule = object_reach_rule(m, pl, &fades);
    if (rule > 0.0f) return rule;
    if (pl->cull) return (float)pl->cull * CULL_UNIT;
    return !translucent && m->card_mem && placement_may_card(m, pl) ? CARD_FAR : MODEL_FAR;
}

/* ---- closed doors stop the portal flood (portal_door.h; docs/CULLING.md "Closed doors") ----
 * Dreamcast DEPARTURE. OpenCE structure_visibility_traverse_cluster (structure_visibility.c:1745-1820) floods through every camera facing portal; a closed
 * door is just an opaque object the depth buffer resolves, and structure_visibility.c takes no door, machine or occluder input. The SH4 transforms every
 * vertex of the rooms behind it first (the a10a start spends about half its BSP vertices on four closed doors' rooms). Smallest adaptation: skip the
 * portal while a covering machine is shut and was drawn whole last frame, and keep what the camera sees directly next to the door (the leak rule: chunks
 * and static objects reaching the camera's side of the portal's plane near it, which owners behind the door would otherwise take with them). Difference:
 * pixels the door's edge lets through (it is only required to cover the portal to 0.02 wu and 99.5%) show the sky colour instead of the room; so does an opening
 * whose door the object vertex budget drops or whose texture is missing. Any doubt floods. */

/* At the BSP load (load_models, after devices_bind and placement_visibility): per portal the door placement that covers it. Campaign gameplay only: a
 * cutscene has no devices and draws its own doors. */
static void portal_doors_build(void) {
    free(portal_door); free(chunk_gate); free(group_gate); free(placement_gate); free(door_drawn);
    portal_door = NULL; chunk_gate = group_gate = placement_gate = NULL; door_drawn = NULL; placement_gate_count = 0;
    portal_door_count = portal_door_covered = portal_door_skips = 0;
    door_gate_seen = 0;
    door_stamp = 1;
    if (!campaign_mode || cinema_mode || !portals || !portal_verts || !counts[5] || !counts[6] || counts[5] > 0x7fffu || !placements) return;
    portal_door_cand_t *cand = malloc((placement_count ? placement_count : 1) * sizeof(*cand));
    portal_door = calloc(counts[5], sizeof(*portal_door));
    if (!cand || !portal_door) { free(cand); free(portal_door); portal_door = NULL; return; }
    uint32_t n = 0;
    for (uint32_t k = 0; k < placement_count; k++) {
        const placement_t *pl = &placements[k];
        const model_t *m = &models[pl->model];
        if (pl->kind != 5 || pl->device < 0 || pl->device >= DEVICE_NAMES || !m->data || !device_posable(m) || m->has_translucent) continue;
        const device_t *dev = &devices.dev[pl->device];
        if (!dev->valid || !dev->bound || (dev->dflags & DEVICE_F_REVERSED)) continue;
        portal_door_cand_t *c = &cand[n++];
        c->model = m->data;
        memcpy(c->pos, pl->pos, sizeof(c->pos));
        memcpy(c->r, pl->r, sizeof(c->r));
        c->scale = pl->scale;
        c->id = (int32_t)k;
    }
    portal_door_count = counts[5];
    for (uint32_t p = 0; p < counts[5]; p++) {
        portal_door_t *pd = &portal_door[p];
        const bsp_portal *pt = &portals[p];
        pd->placement = -1;
        pd->slot = -1;
        if (!n || pt->front < 0 || pt->back < 0 || pt->front >= (int)counts[1] || pt->back >= (int)counts[1] || pt->vert_count < 3 ||
            pt->vert_count > PORTAL_DOOR_VERTS || pt->first_vert + pt->vert_count > counts[6]) continue;
        const float *pv = &portal_verts[pt->first_vert * 3];
        int32_t id = portal_door_pick(pv, pt->vert_count, pt->centroid, cand, n);
        if (id < 0) continue;
        const placement_t *pl = &placements[id];
        if (!(pl->reach[pt->front >> 5] >> (pt->front & 31) & 1) || !(pl->reach[pt->back >> 5] >> (pt->back & 31) & 1)) continue;   /* the door is drawn from both clusters or it is not trusted */
        if (portal_door_covered >= PORTAL_DOOR_SLOTS || !portal_door_plane_init(&pd->plane, pv, pt->vert_count)) continue;   /* no leak bits left, or no plane: it floods */
        pd->placement = (int16_t)id;
        pd->device = pl->device;
        pd->slot = (int8_t)portal_door_covered;
        portal_door_bounds(pv, pt->vert_count, pd->lo, pd->hi);
        portal_door_covered++;
    }
    free(cand);
    chunk_gate = calloc(counts[2] ? counts[2] : 1, sizeof(*chunk_gate));
    placement_gate = calloc(placement_count ? placement_count : 1, sizeof(*placement_gate));
    door_drawn = calloc(placement_count ? placement_count : 1, sizeof(*door_drawn));
    if (portal_door_covered && (!chunk_gate || !placement_gate || !door_drawn)) {   /* out of memory: nothing is gated */
        free(portal_door); portal_door = NULL; portal_door_covered = 0;
    }
    if (!portal_door_covered) {
        free(chunk_gate); free(placement_gate); free(door_drawn);
        chunk_gate = placement_gate = NULL; door_drawn = NULL;
    } else {
        uint32_t list[PORTAL_DOOR_SLOTS], n_list = 0;
        for (uint32_t p = 0; p < counts[5]; p++)
            if (portal_door[p].placement >= 0) list[n_list++] = p;
        for (uint32_t i = 0; i < counts[2]; i++) {   /* the leak rule, once per BSP: portal_door.h */
            const bsp_chunk *c = &chunks[i];
            const int culled = bsp_wound && !materials[c->material].two_sided;
            for (uint32_t j = 0; j < n_list; j++) {
                const portal_door_t *pd = &portal_door[list[j]];
                chunk_gate[i] |= (uint64_t)portal_door_leak_chunk(&pd->plane, c->lo, c->hi, (const float *)&vertices[c->first_vertex], sizeof(bsp_vertex) / sizeof(float),
                                                                  c->vertex_count, &indices[c->first_index], c->index_count, bsp_strips, culled) << (2 * pd->slot);
            }
        }
        if (chunk_group_first && (group_gate = calloc(counts[2] ? counts[2] : 1, sizeof(*group_gate))))
            for (uint32_t i = 0; i < counts[2]; i++) group_gate[chunk_group_first[i]] |= chunk_gate[i];
        for (uint32_t k = 0; k < placement_count; k++) {   /* a static object: its bounding sphere, as placement_visibility's */
            const placement_t *pl = &placements[k];
            const float rad = models[pl->model].radius * fabsf(pl->scale);
            for (uint32_t j = 0; j < n_list; j++) {
                const portal_door_t *pd = &portal_door[list[j]];
                placement_gate[k] |= (uint64_t)portal_door_leak_sphere(&pd->plane, pl->pos, rad) << (2 * pd->slot);
            }
        }
        placement_gate_count = placement_count;
    }
    printf("portal doors: %lu of %lu portals covered by a door machine\n", (unsigned long)portal_door_covered, (unsigned long)counts[5]);
}

static void door_gate_frame(void) {
    portal_door_skips = 0;
    door_gate_seen = 0;
    for (uint32_t p = 0; portal_door && p < portal_door_count; p++) portal_door[p].hit = 0;
}

/* 1: portal_walk must not flood this portal now. The door machine of the portal exists, sits at its bind pose (the exact test of device_posed, so what
 * is drawn is the closed door), is surely inside its draw reach, was drawn whole by the last opaque pass (door_drawn: every part textured, list room),
 * and the eye is not at the portal. A gate that fires remembers (slot, camera side) in door_gate_seen for the leak rule. */
static int door_gates_portal(uint32_t portal) {
    if (!portal_door || portal >= portal_door_count || cinema_mode) return 0;
    portal_door_t *pd = &portal_door[portal];
    if (pd->placement < 0 || (uint32_t)pd->placement >= static_placement_count) return 0;
    const placement_t *pl = &placements[pd->placement];
    if (pl->kind != 5 || pl->device != pd->device || pl->device < 0 || pl->device >= DEVICE_NAMES) return 0;
    const model_t *m = &models[pl->model];
    const device_t *dev = &devices.dev[pl->device];
    portal_door_state_t st = {
        .placed = !pl->hidden && !pl->absent,
        .device_ok = dev->valid && !dev->absent && device_posable(m) && !(dev->dflags & DEVICE_F_REVERSED),
        .power_overlay = m->device_power_anim >= 0,
        .position = dev->position, .velocity = dev->position_velocity, .power = dev->power,
    };
    if (!portal_door_closed(&st) || portal_door_eye_at(cam, pd->lo, pd->hi)) return 0;
    const shz_vec3_t to_door = shz_vec3_init(pl->pos[0] - cam[0], pl->pos[1] - cam[1], pl->pos[2] - cam[2]);
    if (!portal_door_in_reach(shz_vec3_magnitude_sqr(to_door), placement_reach(m, pl, 0))) return 0;
    if (!door_drawn || (uint32_t)pd->placement >= placement_gate_count || door_drawn[pd->placement] != door_stamp) return 0;   /* not drawn whole last frame: any doubt floods */
    door_gate_seen |= 1ull << (2 * pd->slot + portal_door_side(&pd->plane, cam));
    if (!pd->hit) { pd->hit = 1; portal_door_skips++; }
    return 1;
}

static const motion_card_t *placement_motion(const model_t *m, const placement_t *pl,
                                            impostor_sample_t *sample, float centre[3], float r[9]) {
    if (!placement_may_card(m, pl) || !pl->cinema_anim || pl->anim.anim < 0) return NULL;
    const motion_card_t *card = m->motion_cards;
    while (card && card->clip != (unsigned)pl->anim.anim) card = card->next;
    if (!card) return NULL;
    if (card->lazy && m->motion_slot_owner != card) return NULL;   /* its atlas is not in the slot (motion_cards_prepare loads it before the scene) */
    impostor_motion_sample(&card->motion, pl->anim.t, sample);
    anim_mat_t root;
    anim_mat_from(sample->rotation, sample->translation, &root);
    card_root_transform(pl, &root, sample->centre, centre, r);
    /* Cutscenes require cards above the compact yaw ring too; nearest baked view approximates elevation. */
    float delta[3] = {cam[0] - centre[0], cam[1] - centre[1], cam[2] - centre[2]};
    shz_vec3_t direction = shz_vec3_init(delta[0],delta[1],delta[2]);
    float up = shz_vec3_dot(shz_vec3_init(r[2],r[5],r[8]), direction);
    float distance = shz_vec3_magnitude_sqr(direction);
    return cinema_mode || card->motion.atlas.cels > 8 || up * up <= distance * .25f ? card : NULL;
}

static uint32_t frame_card_missing;
/* The weapon an armed actor holds, at its hand: world = place * skin[hand] * bind[hand] * marker (bind pose when not posed).
 * The weapon origin is the grip (grip marker "" in every a10 weapon class, objects.c:3969). */
static void capture_held(const model_t *m, const placement_t *pl, const anim_mat_t *skin) {
    const gameplay_actor_t *a = &gameplay.actors[pl->actor];
    if (a->weapon >= WPN_TYPES || a->state == GP_DEAD || !m->hand_ok || held_count >= GP_MAX_ACTORS) return;
    int w = held_models[a->weapon];
    if (w < 0) return;   /* no model of it in this BSP; its card, or failing that its mesh, is chosen when drawn (draw_held_cards) */
    anim_mat_t place, local, world;
    placement_matrix(pl, &place);
    if (skin) anim_mat_mul(&skin[m->hand_node], &m->hand_local, &local);
    else local = m->hand_local;
    anim_mat_mul(&place, &local, &world);
    held_card_t *h = &held_cards[held_count++];
    h->model = (uint16_t)w;
    memcpy(h->pos, world.elem + 9, 12);
    shz_mat3x3_transpose((const shz_mat3x3_t *)world.elem, (shz_mat3x3_t *)h->r);   /* column-major -> row-major */
}

/* An armed actor drawn as its own card (or whose pose is the bind pose, far away): the weapon still goes to the hand of the bind pose. */
static void capture_held_card(const model_t *m, const placement_t *pl) {
    capture_held(m, pl, NULL);
}

/* The object's bounding sphere, as the screen rectangle of its box, against the portal rectangle of each visible cluster it
 * reaches (compute_visibility's cluster_rect). 1 when the box reaches the eye (no rectangle, as chunk_in_view). */
static int placement_in_rects(const placement_t *pl, float rad) {
    float q[8][3], r[4];
    shz_xmtrx_load_3x4(&view_mat);
    for (int i = 0; i < 8; i++) {
        shz_vec3_t v = shz_xmtrx_transform_point3(shz_vec3_init(pl->pos[0] + (i & 1 ? rad : -rad), pl->pos[1] + (i & 2 ? rad : -rad),
                                                                pl->pos[2] + (i & 4 ? rad : -rad)));
        q[i][0] = v.x; q[i][1] = v.y; q[i][2] = v.z;
    }
    if (!screen_rect((const float (*)[3])q, 8, r))
        return 1;
    for (uint32_t k = 0; k < counts[1] && k < 256; k++) {
        if (!(pl->reach[k >> 5] >> (k & 31) & 1) || !has_rect[k])
            continue;
        const float *cr = cluster_rect[k];
        if (r[0] < cr[2] && r[2] > cr[0] && r[1] < cr[3] && r[3] > cr[1])
            return 1;
    }
    return 0;
}

/* The two costliest opaque-pass placements of the frame (VERBOSE HOT rows): what is drawn, how big, how far. */
static struct { uint32_t tag, tris; float dist; int cluster; } hot_model[2];

static void draw_models(int translucent) {
    uint32_t n = 0;
    if (!translucent) {
        memset(hot_model, 0, sizeof(hot_model));
        occl_frame++;
        door_stamp++;   /* the door gate asks the previous pass's stamp of door_drawn */
        card_count = 0;
        held_count = 0;
        vehicle_tris_frame = 0;
        model_detail_count = 0;
        model_detail_skin_used = 0;
        frame_card_missing = 0;
        if (placement_card) memset(placement_card, 0, placement_count);
        if (placement_matcap) memset(placement_matcap, 0, placement_count);
        matcap_skin_used = 0;
    } else
        matcap_model_left = MATCAP_MODEL_BUDGET;
    for (uint32_t k = 0; k < placement_count; k++) {
        const placement_t *pl = &placements[k];
        if(pl->hidden || pl->absent) continue;
        const model_t *m = &models[pl->model];
        int reach_fades = 0;
        if (translucent) (void)object_reach_rule(m, pl, &reach_fades);
        if (placement_may_card(m, pl) && !device_posed(m, pl)) {
            if (translucent) continue; /* one card, even for a model with only translucent shaders (a posed machine is a mesh in both passes) */
        } else if (!(translucent ? m->has_translucent || m->has_env || reach_fades || (placement_matcap && placement_matcap[k]) || (pl->corpse && corpse_fade_alpha(&corpse_pool.c[pl->corpse - 1]) < 1.0f)
                                 : m->has_opaque) ||
                   (translucent && placement_card[k] && !reach_fades)) continue;   /* a fading body is drawn whole in the translucent pass; so is an object inside its OBJECT DISTANCE fade */
        float dx = pl->pos[0] - cam[0], dy = pl->pos[1] - cam[1], dz = pl->pos[2] - cam[2];
        float dist2 = shz_vec3_dot(shz_vec3_init(dx, dy, dz), shz_vec3_init(dx, dy, dz));
        float reach = placement_reach(m, pl, translucent);
        /* A live actor shooting at the player is never culled for range (unfair otherwise): card, else far mesh, any quality. */
        int shooter = placement_shooter(pl);
        if (!cinema_mode && !m->distant && !shooter && dist2 > reach * reach)
            continue;
        /* only what is in a cluster the camera can see (portals, as the world); outside every cluster it must be close */
        {
            uint32_t any = 0;
            for (int w = 0; w < 8; w++) any |= pl->reach[w] & vis_bits[w];
            int has_cluster = 0;
            for (int w = 0; w < 8; w++) has_cluster |= pl->reach[w] != 0;
            /* a static object a gated portal's leak rule marks (portal_door.h): reaching the camera's side of a closed door, it skips the cluster tests */
            const int leaked = door_gate_seen && k < placement_gate_count && (placement_gate[k] & door_gate_seen) != 0;
            /* A cutscene clip actor (a row past static_placement_count, cinematic_models) moves every frame and has no reach (cluster -1): frustum only.
             * The static rows of a cutscene BSP keep their load reach and take the gameplay cluster and portal tests: OpenCE render_objects.c:423
             * find_rendered_objects -> structure_visibility.c:723 has no cutscene exception. The a10b bridge facing rear drew 85 objects / 30k
             * triangles of the rooms behind (blast doors, doors, racked rifles) instead of 14 / 2.3k. Outside every cluster a static row still draws. */
            const int cine_actor = cinema_mode && k >= static_placement_count;
            if (!cine_actor && !m->distant && !leaked && (has_cluster ? !any : (!cinema_mode && !shooter && !pl->vehicle && dist2 > (MODEL_FAR * 0.5f) * (MODEL_FAR * 0.5f))))
                continue;
            /* OpenCE structure_visibility_find_objects: the sphere against the frustum of each rendered cluster it is in
             * (render_frustum_sphere_visible), the frustum being what that cluster shows through its portals. Here: the
             * sphere's screen rectangle against the cluster's portal rectangle (chunk_in_view does the same for the world). */
            if (!cine_actor && !m->distant && !leaked && has_cluster && portal_rects_on && !placement_in_rects(pl, m->radius * pl->scale))
                continue;
        }
        shz_vec3_t eye = shz_vec3_dot3(shz_vec3_init(dx, dy, dz),
            shz_vec3_init(right_axis[0], right_axis[1], right_axis[2]),
            shz_vec3_init(up_axis[0], up_axis[1], up_axis[2]),
            shz_vec3_init(fwd_axis[0], fwd_axis[1], fwd_axis[2]));
        float x = eye.x, y = eye.y, z = eye.z;
        float rad = m->radius*pl->scale;
        /* OpenCE updates bounds from animated object nodes. Our cached radius
         * and placement origin describe the bind pose, not a walking clip.
         * Until animated bounds are exported, clip these actors per triangle. */
        if (!pl->cinema_anim && (z < -rad || (x > (z + rad) * frustum_x + rad) || (x < -(z + rad) * frustum_x - rad) ||
            (y > (z + rad) * frustum_y + rad) || (y < -(z + rad) * frustum_y - rad)))
            continue;
        /* OpenCE render_model: nothing below detail_cutoff_pixels[0] (projected diameter, render_frustum_sphere_diameter_in_pixels);
         * the value travels in impostors.pak, so only models with a card know it. Zero for most a10 models. */
        if (!pl->cinema_anim && !shooter && m->card && m->card->cutoff0 > 0.0f && focal * 2.0f * rad < m->card->cutoff0 * (z > 0.1f ? z : 0.1f))
            continue;   /* a shooter is never too small to draw */
        if (pl->corpse) corpse_mark_visible(&corpse_pool, pl->corpse - 1, corpse_frame);   /* it passed the range, cluster and frustum culls: "seen" (objects.c:4208 object_visible_to_any_player) */
        placement_order[n].d = dist2;
        placement_order[n++].i = (uint16_t)k;
    }
    qsort(placement_order, n, sizeof(chunk_key_t), chunk_key_cmp);
    /* Reserve submission for Halo and soldiers before nearer props spend the list.
     * PVR depth still resolves ship/ring occlusion normally. */
    uint32_t priority = 0;
    for (uint32_t k = 0; k < n; k++) {
        if (models[placements[placement_order[k].i].model].distant ||
            placements[placement_order[k].i].movie_star || placements[placement_order[k].i].kind == 1 ||
            placements[placement_order[k].i].vehicle) {   /* P-C6: a gameplay ship is few triangles and must not starve behind scenery */
            chunk_key_t key = placement_order[k];
            memmove(&placement_order[priority + 1], &placement_order[priority],
                    (k - priority) * sizeof(*placement_order));
            placement_order[priority++] = key;
        }
    }
    uint32_t start = verts_left, floor = verts_left > OBJECT_VERTEX_BUDGET ? verts_left - OBJECT_VERTEX_BUDGET : 0;
    for (uint32_t k = 0; k < n; k++) {
        const placement_t *pl = &placements[placement_order[k].i];
        const model_t *m = &models[pl->model];
        float dist2 = placement_order[k].d;
        float fade = pl->corpse ? corpse_fade_alpha(&corpse_pool.c[pl->corpse - 1]) : 1.0f;
        int reach_fades;
        const float object_reach_wu = object_reach_rule(m, pl, &reach_fades);   /* 0: no OBJECT DISTANCE rule (enemies, bodies, .pl cull, cutscenes) */
        if (reach_fades) {
            if (dist2 > object_reach_wu * object_reach_wu) continue;   /* past the reach: nothing (trees and rocks are never cards, the user's ruling 2026-10-19) */
            fade = reach_fade(object_reach_wu, dist2);
            if (translucent && fade >= 1.0f && !m->has_translucent && (!m->has_env || far_scenery(pl))) continue;   /* let in by the first loop only in case it fades (or draws its reflection) */
        }
        if (fade < 1.0f && !translucent) continue;   /* a fading body or object: the translucent pass draws all of it */
        if (character_hidden(pl, translucent)) continue;   /* behind a wall: no sight ray reached it lately */
        impostor_sample_t motion_sample;
        float motion_centre[3], motion_basis[9];
        const motion_card_t *motion = placement_motion(m, pl, &motion_sample, motion_centre, motion_basis);
        if (motion) {
            float dx = motion_centre[0] - cam[0], dy = motion_centre[1] - cam[1], dz = motion_centre[2] - cam[2];
            dist2 = dx*dx + dy*dy + dz*dz;
        }
        anim_mat_t skin[ANIM_MAX_NODES];
        /* A machine off its bind pose (device_posed) is posed at any range: an open door far away stays open. */
        int posed_device = !cinema_mode && device_posed(m, pl);
        int posed_vehicle = pl->vehicle && vehicle_posable(m);   /* at any range: a parked Warthog far away keeps its wheels, as an open door stays open */
        int posed = posed_device || posed_vehicle || (pl->anim.anim >= 0 &&
                    (pl->cinema_anim ? m->cinema_rig != NULL : m->graph && m->rig) &&
                    (cinema_mode || pl->corpse || pl->seated || (pl->actor >= 0 && object_reach_wu > 0.0f) || dist2 < MODEL_ANIM_FAR * MODEL_ANIM_FAR));   /* a body never falls back to the bind pose (a standing T-pose popping in); nor does an ally or rider inside its OBJECT DISTANCE (its reach passes MODEL_ANIM_FAR) */
        /* Cinematics keep meshes and use cards only where an actor asks for one (REPRESENTATION 2).
         * Gameplay retains its normal distance and vertex-budget LOD policy. */
        float size = m->radius * pl->scale * focal;
        /* A model with Halo LOD tiers (the Chief, the vehicles; model_tier.h): OpenCE models.c:1046-1051 render_model draws the next lower
         * geometry (the far mesh, super low) once the projected diameter drops below the near slot's detail_cutoff_pixels; render_cameras.c:340-354
         * measures it at the view depth, render_objects.c:454-469 gives a cinematic movie star REAL_MAX. The far mesh is forced rather than a card
         * or a drop. A gameplay vehicle keeps vehicle_lod, the same cutoff with its occupied / pressure rules. */
        const int halo_lod_far = !pl->vehicle && model_tier_far(&m->tier, focal, pl->scale,
                                                shz_vec3_dot(shz_vec3_init(pl->pos[0] - cam[0], pl->pos[1] - cam[1], pl->pos[2] - cam[2]),
                                                             shz_vec3_init(fwd_axis[0], fwd_axis[1], fwd_axis[2])),
                                                cinema_mode && pl->movie_star);
        impostor_choice_t choice = {
            .has_card = !translucent && (motion != NULL ||
                        (!pl->cinema_anim && m->card_mem != NULL && placement_may_card(m, pl))),
            .force_card = placement_may_card(m, pl),
            /* Mesh override (OpenCE's only behaviour): the user chose it in dce-map-editor. */
            .force_mesh = pl->representation == 1 || halo_lod_far,
            /* Never replace source limb animation with an idle picture. */
            .locked = m->distant || (cinema_mode && pl->representation != 2 && !halo_lod_far) ||
                      (pl->cinema_anim && !motion && !cinema_mode) ||
                      posed_device,   /* the card is baked closed: an open or moving machine is never a card */
            .animated = posed,
            .beyond_mesh = !cinema_mode && !m->distant && dist2 > MODEL_FAR * MODEL_FAR && object_reach_wu <= 0.0f,   /* an object under an OBJECT DISTANCE rule was culled at its reach */
            .list_full = verts_left <= floor + 60,
            .pressure = lod_pressure,
            .hero = m->hero,
            .radius_px = dist2 > 1e-6f ? size * shz_inv_sqrtf(dist2) : 1e9f,
            .distance_sq = dist2,
            .spent = start - verts_left,
            .budget = OBJECT_VERTEX_BUDGET,
            /* VIDEO MORE object detail is gameplay only, like draw distance: cutscenes keep the High set (0 = defaults). */
            .lod_pixels = cinema_mode ? 0.0f : object_detail->lod_pixels,
            .card_pixels = cinema_mode ? 0.0f : object_detail->card_pixels,
            .card_distance = cinema_mode ? 0.0f : object_detail->card_distance,
            .actor = pl->actor >= 0,
            .shooter = placement_shooter(pl),
            .keep_far = cinema_mode && m->character && !m->hero && !translucent && verts_left > CINEMA_WORLD_RESERVE,
            .all_cards = !cinema_mode && object_detail->all_cards,
            .always_far = !cinema_mode && object_detail->always_far,
        };
        int mode;
        if (pl->vehicle) {   /* P-B3: OpenCE render_model's cutoffs on the projected diameter (vehicle_lod), never a card */
            const vehicle_t *vv = &vehicles.v[pl->vehicle - 1];
            int occupied = vehicle_occupied(vv);
            float pixels = dist2 > 1e-6f ? 2.0f * size * shz_inv_sqrtf(dist2) : 1e9f;
            int lod = vehicle_lod(&vehicle_defs.types[vv->type], pixels, occupied, lod_pressure);
            if (lod == VEHICLE_LOD_NEAR && !occupied && verts_left <= floor + 60) lod = VEHICLE_LOD_FAR;   /* the object share is spent: the low mesh (a ship never vanishes while the list has room, P-C6) */
            else if (lod != VEHICLE_LOD_NONE && verts_left <= 60) lod = VEHICLE_LOD_NONE;   /* only a truly full list drops it */
            mode = lod == VEHICLE_LOD_NEAR ? IMPOSTOR_DRAW_NEAR : lod == VEHICLE_LOD_FAR ? IMPOSTOR_DRAW_FAR : IMPOSTOR_DRAW_NONE;
        } else mode = impostor_choose(&choice);
        if (m->tier.far_pixels > 0.0f && !pl->vehicle && !choice.list_full && (mode == IMPOSTOR_DRAW_NEAR || mode == IMPOSTOR_DRAW_FAR))
            mode = halo_lod_far ? IMPOSTOR_DRAW_FAR : IMPOSTOR_DRAW_NEAR;   /* OpenCE's switch alone, not the port's pixel and budget rules */
        if (mode == IMPOSTOR_DRAW_NEAR && far_scenery(pl) && dist2 >= scenery_low_by_option[scenery_option] * scenery_low_by_option[scenery_option])
            mode = IMPOSTOR_DRAW_FAR;   /* far scenery: its low version past the draw distance's LOD line (always at 60%) */
        {   /* the editor's per-instance detail for every model (placement_lod.h; Auto keeps the character LOD rule above). Heroes and,
             * in a cinematic, movie stars are exempt: OpenCE render_objects.c:454-469 gives a movie star the highest LOD */
            placement_lod_in_t lod_in = {
                .mode = mode, .lod = placement_lod(pl), .exempt = m->hero || (cinema_mode && pl->movie_star),
                .character = m->character, .auto_low = actor_tris_low || dist2 > ACTOR_LOW_DISTANCE * ACTOR_LOW_DISTANCE,
                .list_full = choice.list_full,
            };
            mode = placement_lod_mode(&lod_in);
        }
        if (mode == IMPOSTOR_DRAW_FAR && far_scenery(pl) && impostor_camera_inside(pl->r, pl->pos, pl->scale, m->lo, m->hi, cam))
            mode = IMPOSTOR_DRAW_NEAR;   /* the camera is inside the model (a30 start in pod_of_death): its low LOD has no interior, so the near one (docs/VEHICLES.md) */
        if (!translucent && shadow_cap && mode != IMPOSTOR_DRAW_NONE && shadow_caster(m, pl))   /* drawn as a mesh or a card: it casts (render_object) */
            shadow_enqueue(placement_order[k].i, dist2, cinema_mode && pl->movie_star ? 1e30f : 2.0f * choice.radius_px);
        if (mode == IMPOSTOR_DRAW_CARD) {
            card_queue[card_count++] = placement_order[k].i;
            placement_card[placement_order[k].i] = 1;
            if (!translucent && pl->actor >= 0 && !cinema_mode) capture_held_card(m, pl);   /* the card has no gun in its hand: the weapon's card goes there */
            continue;
        }
        if (mode == IMPOSTOR_DRAW_NONE) {
            if (!translucent && choice.force_card && !choice.has_card) frame_card_missing++;
            continue;
        }
        const uint8_t mc_mark = placement_matcap ? placement_matcap[placement_order[k].i] : 0;   /* the enemy matcap (below) */
        if (translucent && mc_mark && mode == IMPOSTOR_DRAW_FAR)
            mode = IMPOSTOR_DRAW_NEAR;   /* the opaque pass drew the near mesh: the matcap goes over that one */
        if (translucent && mc_mark && mc_mark <= MATCAP_SKIN_SLOTS && posed)
            memcpy(skin, matcap_skin[mc_mark - 1], (m->nodes < ANIM_MAX_NODES ? m->nodes : ANIM_MAX_NODES) * sizeof(anim_mat_t));   /* the opaque pass's pose, not a second one */
        else if (posed_vehicle) {
            vehicle_pose_t vp;
            vehicle_node_pose(&vehicle_defs, &vehicles.v[pl->vehicle - 1], &vp);
            PROFILE_JOB(FP_ANIMATION, pose_vehicle(m, &vp, skin));
        } else if (posed_device)
            PROFILE_JOB(FP_ANIMATION, pose_device(m, &devices.dev[pl->device], skin));
        else if (posed && pl->corpse)
            PROFILE_JOB(FP_ANIMATION, pose_corpse(m, &corpse_pool.c[pl->corpse - 1], pl->corpse - 1, skin));
        else if (posed && pl->actor >= 0 && !cinema_mode)
            PROFILE_JOB(FP_ANIMATION, pose_actor(m, &gameplay.actors[pl->actor].anim,
                         actor_fire[pl->actor].id == gameplay.actors[pl->actor].id ? &actor_fire[pl->actor] : NULL, skin));
        else if (posed)
            PROFILE_JOB(FP_ANIMATION, pose_placement(m, &pl->anim, pl->cinema_anim, pl->mouth_aperture, skin));
        if (!translucent && placement_matcap && mode == IMPOSTOR_DRAW_NEAR && fade >= 1.0f && m->has_sheen && m->env && armour_refl >= VIDEO_REFL_MEDIUM) {
            /* An enemy with a sheen record inside its shader's reflection fraction (the elite's 12 wu cutoff) takes the matcap pass: the translucent pass
             * admits it and copies this pose. */
            const float along = shz_vec3_dot(shz_vec3_init(pl->pos[0] - cam[0], pl->pos[1] - cam[1], pl->pos[2] - cam[2]), shz_vec3_init(fwd_axis[0], fwd_axis[1], fwd_axis[2]));
            int shines = 0;
            for (unsigned i = 0; i < m->shaders && !shines; i++)
                shines = m->env[i].tex >= 0 && m->env[i].min_level == ENV_LEVEL_SHEEN && env_reflection_fraction(along, m->env[i].falloff, m->env[i].cutoff) > 0.0f;
            if (shines) {
                uint8_t mark = MATCAP_POSE_AGAIN;
                if (posed && matcap_skin_used < MATCAP_SKIN_SLOTS) {
                    memcpy(matcap_skin[matcap_skin_used], skin, (m->nodes < ANIM_MAX_NODES ? m->nodes : ANIM_MAX_NODES) * sizeof(anim_mat_t));
                    mark = (uint8_t)++matcap_skin_used;
                }
                placement_matcap[placement_order[k].i] = mark;
            }
        }
        /* VIDEO MORE OBJECT LIGHTING: OpenCE's lightmap lighting, or the fixed sun (Performance); space shots keep their lifted sun (no lightmap there) */
        const int lightmap_lit = object_lighting_mode >= VIDEO_LIGHTING_LIGHTMAP && !(cinema_mode && space_exterior);   /* value 2 adds the dynamic lights */
        const objlight_lighting_t *light = lightmap_lit || m->has_env || m->has_sheen ? placement_lighting(placement_order[k].i, m, pl) : NULL;
        /* VEHICLE REFLECTIONS BASIC: the ridden vehicle gets the matcap pass (draw_matcap_part, the shared chrome); MEDIUM / FULL keep the real pass.
         * Dreamcast departure (CPU, VRAM): matcap.h. */
        draw_veh_matcap = pl->vehicle && m->has_env && vehicle_refl == VIDEO_REFL_BASIC && (int)pl->vehicle - 1 == player_vehicle;
        draw_matcap = (m->has_sheen && armour_refl >= VIDEO_REFL_MEDIUM && (!translucent || mc_mark)) || draw_veh_matcap;   /* the enemy matcap: Balanced and up (ARMOUR REFLECTIONS MEDIUM / FULL), drawn only over a near mesh the opaque pass marked */
        build_ctx(m, pl, posed ? skin : NULL, lightmap_lit ? light : NULL);
        dyn_object_prepare(m, pl, placement_order[k].i);   /* its dynamic lights (OBJECT LIGHTING value 2), count 0 otherwise */
        if (m->ta) texanim_object(m, pl, placement_order[k].i);   /* texanim.h: this object's function values for its animated shaders */
        uint32_t tris_before = frame_triangles;
        const uint32_t parts_before = prof_parts;   /* ASSETS tier: did this placement draw a part */
        draw_fade = fade < 1.0f ? fade : 0.0f;
        draw_no_far = placement_shooter(pl);
        draw_glass_vehicle = pl->vehicle != 0;   /* a vehicle's glass follows VEHICLE REFLECTIONS (draw_glass_part) */
        /* Posed node-sphere cull: after the pose and build_ctx (the capture_held and bookkeeping below still run), before any vertex work. */
        const int pose_skip = pose_cull_setup(m, pl);
        prof_pcull[PCULL_CINEMA] += pl->cinema_anim != 0;
        prof_pcull[PCULL_SKIPPED] += pose_skip;
        /* shadow volume heroes (items 7a / 7b): the limbs for draw_shadow_volumes, and the hero's own opaque parts receive (a labelled departure) */
        const int sv_hero = !translucent && shadow_hero_of(m, pl) && shadow_hero_capture(m, pl, placement_order[k].i);
        if (sv_hero) head_ss_prepare(m, pl); else head_ss.on = 0;
        if ((m->has_env || draw_matcap) && !pose_skip) {   /* OpenCE's camera_distance for the reflection fraction (rasterizer_xbox_models.c:1736): the object along the camera forward */
            draw_env_distance = shz_vec3_dot(shz_vec3_init(pl->pos[0] - cam[0], pl->pos[1] - cam[1], pl->pos[2] - cam[2]),
                                             shz_vec3_init(fwd_axis[0], fwd_axis[1], fwd_axis[2]));
            draw_env_vehicle = pl->vehicle != 0;
            /* VEHICLE REFLECTIONS: BASIC the vehicle the player rides, MEDIUM also those within REFLECTION DISTANCE, FULL every one (a vehicle has no
             * tessellated mesh: the full level). ARMOUR REFLECTIONS: the visor / armour mesh level (env_levels.h), OFF none. */
            draw_env_on = draw_env_vehicle
                ? !draw_veh_matcap && (vehicle_refl == VIDEO_REFL_FULL || (vehicle_refl != VIDEO_REFL_OFF && (int)pl->vehicle - 1 == player_vehicle) ||
                  (vehicle_refl == VIDEO_REFL_MEDIUM && dist2 <= reflection_reach * reflection_reach))
                : armour_refl != VIDEO_REFL_OFF;
            draw_env_level = draw_env_vehicle ? ENV_LEVEL_FULL : env_level_for(env_level, cinema_mode, pl->seated);
            env_light_update(m, pl, light);
        }
        draw_part_missing = 0;
        /* The cinematic Chief's near tier (model_tier_cinematic, OBJECT DETAIL Balanced and up): OpenCE's movie star super high, any other
         * cinematic Chief its detail_cutoff_pixels ladder. Everything else, and the Chief in gameplay (a Warthog seat), OBJECT DETAIL's hero_tier. */
        const unsigned tier = cinema_mode && m->chief
            ? model_tier_cinematic(&m->tier, hero_tier, focal, pl->scale,
                                   shz_vec3_dot(shz_vec3_init(pl->pos[0] - cam[0], pl->pos[1] - cam[1], pl->pos[2] - cam[2]),
                                                shz_vec3_init(fwd_axis[0], fwd_axis[1], fwd_axis[2])), pl->movie_star)
            : hero_tier;
        draw_tier = tier;
        prim_mod_cmd = sv_hero ? shadow_mod_cmd : 0;
        draw_regions(m, mode == IMPOSTOR_DRAW_FAR, translucent, pl->variant);
        dyn_obj.count = 0;
        head_ss.on = 0;
        prim_mod_cmd = 0;
        draw_tier = hero_tier;
        if (!translucent && door_drawn && pl->kind == 5 && placement_order[k].i < placement_gate_count && !draw_part_missing && verts_left > 6)
            door_drawn[placement_order[k].i] = door_stamp;   /* a machine drawn whole (every part had its texture, the list had room): the door gate may trust it next frame */
        pose_cull.on = 0;
        draw_fade = 0.0f;
        draw_no_far = 0;
        draw_matcap = draw_veh_matcap = 0;
        if (pl->vehicle || pl->seated) vehicle_tris_frame += frame_triangles - tris_before;   /* the stats box: what the vehicles and their riders cost */
        if (!translucent && show_stats == STATS_ASSETS && prof_parts != parts_before) asset_stats_instance(&asset_stats, m->tag, mode == IMPOSTOR_DRAW_FAR);
        if (!translucent) {
            uint32_t tris = frame_triangles - tris_before;
            if (tris > hot_model[1].tris) {
                const int slot = tris > hot_model[0].tris ? 0 : 1;
                if (slot == 0) hot_model[1] = hot_model[0];
                hot_model[slot].tag = m->tag; hot_model[slot].tris = tris; hot_model[slot].dist = shz_sqrtf(dist2); hot_model[slot].cluster = pl->cluster;
            }
        }
        if (!translucent && pl->actor >= 0 && !cinema_mode) capture_held(m, pl, posed ? skin : NULL);
#if DETAIL_PASS
        /* Object detail: only a placement drawn whole (verts_left never fell to draw_part's stop, else the layer would land on
         * whatever lies behind a missing triangle), opaque (not fading) and unposed (draw_detail rebuilds the bind-pose draw_ctx: same z),
         * or the Chief posed with a free pose slot (the copy rebuilds the same draw_ctx). The Chief (ARMOUR DETAIL; OFF: none) reaches as
         * far as his layers' grey mips (OpenCE has no distance cut), everything else DETAIL DISTANCE. */
        if (!translucent && m->detail && verts_left > 6 && !pose_skip && fade >= 1.0f && model_detail_count < MODEL_DETAIL_MAX &&
            (m->chief ? armour_detail : detail_far > 0.0f) && (!posed || (m->chief && model_detail_skin_used < MODEL_DETAIL_SKIN_SLOTS))) {
            float rad = m->radius * pl->scale, d = shz_sqrtf(dist2) - rad;
            if (m->chief ? d <= 0.0f || d * d < model_detail_reach_sq(m) : d < detail_far) {
                model_detail_queue_t *q = &model_detail_queue[model_detail_count++];
                q->placement = placement_order[k].i;
                q->lod = mode == IMPOSTOR_DRAW_FAR;
                q->tier = (uint8_t)tier;
                q->skin = 0;
                if (posed) {
                    memcpy(model_detail_skin[model_detail_skin_used], skin, (m->nodes < ANIM_MAX_NODES ? m->nodes : ANIM_MAX_NODES) * sizeof(anim_mat_t));
                    q->skin = (uint8_t)++model_detail_skin_used;
                }
                q->near_sq = d > 0.0f ? d * d : 0.0f;
            }
        }
#endif
    }
}

/* The cards the opaque pass chose, in the translucent list (blended ARGB1555 cut-outs; this PVR setup has no punch-through
 * list). Each faces the screen with the baked view nearest to the camera (impostor_pick), its up rolled from that view. */
static uint32_t frame_cards;
/* One impostor card: the view nearest the camera (impostor_pick, in model space through rot), its quad facing the camera at
 * `centre`, pulled toward the camera by `bias` (impostor_card), on the translucent list. 0 when culled. */
static int emit_card(const impostor_t *im, unsigned first_cell, const pvr_poly_hdr_t *hdr, const float centre[3],
                     const shz_mat3x3_t *rot, float half, float bias, uint32_t argb) {
    float local[3], view[3], vu[3], vr[3], q[4][3], uv[4];
    shz_vec3_t offset = shz_vec3_sub(shz_vec3_init(cam[0], cam[1], cam[2]),
                                     shz_vec3_init(centre[0], centre[1], centre[2]));
    shz_vec3_t in_model = shz_mat3x3_transform_vec3(rot, offset);   /* model = r^T * world */
    local[0] = in_model.x; local[1] = in_model.y; local[2] = in_model.z;
    unsigned cel = impostor_pick(im, local);
    const float *c = im->cel[cel];
    shz_vec3_t card_right = shz_mat3x3_transform_vec3_transpose(rot, shz_vec3_init(c[3], c[4], c[5]));
    shz_vec3_t card_up = shz_mat3x3_transform_vec3_transpose(rot, shz_vec3_init(c[6], c[7], c[8]));
    shz_vec3_t axis_r = shz_vec3_init(right_axis[0], right_axis[1], right_axis[2]);
    shz_vec3_t axis_u = shz_vec3_init(up_axis[0], up_axis[1], up_axis[2]);
    shz_vec3_t axis_f = shz_vec3_init(fwd_axis[0], fwd_axis[1], fwd_axis[2]);
    shz_vec3_t in_view = shz_vec3_neg(shz_vec3_dot3(offset, axis_r, axis_u, axis_f));
    shz_vec3_t in_right = shz_vec3_dot3(card_right, axis_r, axis_u, axis_f);
    shz_vec3_t in_up = shz_vec3_dot3(card_up, axis_r, axis_u, axis_f);
    view[0] = in_view.x; view[1] = in_view.y; view[2] = in_view.z;
    vr[0] = in_right.x; vr[1] = in_right.y; vr[2] = in_right.z;
    vu[0] = in_up.x; vu[1] = in_up.y; vu[2] = in_up.z;
    if (view[2] - half > FAR_Z || !impostor_card(view, vu, vr, half, bias, near_z, q))
        return 0;
    impostor_uv(im, cel + first_cell, uv);
    prim_fogged(hdr);   /* a card stands in for the model: the same fog (Cortana's additive card stays unfogged) */
    for (int i = 0; i < 4; i++) {   /* TL, TR, BL, BR */
        float inv = shz_invf_fsrra(q[i][2]);
        pvr_vertex_t v;
        v.flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v.oargb = 0;
        v.argb = argb;
        v.x = 320.0f * rscale_x + q[i][0] * inv * focal * xsq * rscale_x;
        v.y = 240.0f * rscale - q[i][1] * inv * focal * rscale;
        v.z = inv;
        v.u = (i & 1) ? uv[2] : uv[0];
        v.v = (i & 2) ? uv[3] : uv[1];
        pvr_prim(&v, sizeof(v));
    }
    verts_left = verts_left > 4 ? verts_left - 4 : 0;
    frame_vertices += 4;
    frame_triangles += 2;
    return 1;
}

/* A weapon or grenade model as its own mesh (Dreamcast fallback, the user's ruling 2026-10-21: every weapon but the Chief's is its card, "fallback to
 * models if VRAM is full"): drawn on the translucent list at fade 0.996 (draw_regions draws every part there, nearly opaque), at pos with the
 * placement rotation r (row-major, as held_card_t.r). Its textures upload lazily (texture_for_scope) from the slack fit_room leaves. Far past
 * WEAPON_MESH_NEAR it takes the model's low geometry. A model with no textures resident draws nothing for those parts (draw_regions). */
#define WEAPON_MESH_NEAR 14.0f
static void draw_weapon_mesh(int w, const float pos[3], const float r[9]) {
    if (w < 0 || w >= (int)model_count || verts_left <= 12) return;
    const model_t *m = &models[w];
    if (!m->data) return;
    float dx = pos[0] - cam[0], dy = pos[1] - cam[1], dz = pos[2] - cam[2];
    placement_t tmp;
    memset(&tmp, 0, sizeof(tmp));
    tmp.model = (uint16_t)w;
    tmp.actor = -1;
    tmp.scale = 1.0f;
    tmp.anim.anim = -1;
    memcpy(tmp.pos, pos, sizeof(tmp.pos));
    memcpy(tmp.r, r, sizeof(tmp.r));
    build_ctx(m, &tmp, NULL, NULL);
    pose_cull.on = 0;
    draw_part_missing = 0;
    draw_fade = 0.996f;
    draw_regions(m, dx * dx + dy * dy + dz * dz > WEAPON_MESH_NEAR * WEAPON_MESH_NEAR, 1, 0);
    draw_fade = 0.0f;
}

/* How far a weapon lying on the ground is drawn (wu): drops of dead actors and of the player; the flat card is small but must be found. */
#define DROPPED_WEAPON_REACH 60.0f

/* The weapons armed actors hold (capture_held): Dreamcast departure, a card instead of OpenCE's attached weapon object, with no
 * bias (the gun sits at its own depth against the hand and body, docs/IMPOSTORS.md held weapons). A card that is not resident (VRAM) is the
 * weapon's mesh instead (draw_weapon_mesh). */
static void draw_held_cards(uint32_t argb) {
    uint32_t actor_cards = held_count;
    /* weapons lying on the ground that no placement shows (drops of the player and of dead actors, model_tag 0): the weapon's card
     * flat on the ground at the pickup */
    for (int i = 0; i < GP_MAX_PICKUPS && held_count < GP_MAX_ACTORS + GP_MAX_PICKUPS; i++) {
        const gameplay_pickup_t *p = &gameplay.pickups[i];
        if (!p->occupied || p->model_tag || p->kind < GP_PICKUP_WEAPON || p->kind >= GP_PICKUP_AMMO) continue;
        unsigned wk = p->kind - GP_PICKUP_WEAPON;
        int w = held_models[wk];
        if (w < 0 || !models[w].card_mem) {   /* not held by an actor here: the weapon's placed pickups in this BSP already have its card */
            uint32_t tag = weapon_def(wk)->model_tag;
            int any = -1;
            for (uint32_t m = 0; m < model_count && tag != WPN_NONE; m++)
                if (models[m].tag == tag) {
                    if (any < 0) any = (int)m;
                    if (models[m].card_mem && models[m].card) { w = (int)m; break; }
                }
            if (w < 0 || !models[w].card_mem) w = w >= 0 ? w : any;   /* no card anywhere: the model, drawn as its mesh */
        }
        float dx = p->pos[0] - cam[0], dy = p->pos[1] - cam[1];
        if (w < 0 || dx * dx + dy * dy > DROPPED_WEAPON_REACH * DROPPED_WEAPON_REACH) continue;
        held_card_t *h = &held_cards[held_count++];
        static const float flat[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
        h->model = (uint16_t)w;
        memcpy(h->r, flat, sizeof(flat));
        h->pos[0] = p->pos[0]; h->pos[1] = p->pos[1]; h->pos[2] = p->pos[2] + 0.08f;
    }
    for (uint32_t k = 0; k < held_count && verts_left > 12; k++) {
        const held_card_t *h = &held_cards[k];
        const model_t *m = &models[h->model];
        const impostor_t *im = m->card;
        if (!im || !m->card_mem) {   /* the atlas is not resident (VRAM): the weapon is its mesh */
            draw_weapon_mesh(h->model, h->pos, h->r);
            continue;
        }
        const shz_mat3x3_t *rot = (const shz_mat3x3_t *)h->r;   /* row-major read column-major: _transpose is r * v */
        shz_vec3_t world = shz_vec3_add(shz_vec3_init(h->pos[0], h->pos[1], h->pos[2]),
            shz_mat3x3_transform_vec3_transpose(rot, shz_vec3_init(im->centre[0], im->centre[1], im->centre[2])));
        float centre[3] = { world.x, world.y, world.z };
        if (emit_card(im, 0, &m->card_hdr, centre, rot, im->half, 0.0f, argb))
            frame_cards++;
    }
    held_count = actor_cards;   /* the dropped weapons are captured again next frame */
}

static void draw_cards(void) {
    frame_cards = 0;
    float b = brightness < 1.0f ? brightness : 1.0f;
    uint32_t grey = (uint32_t)(b * 255.0f);
    uint32_t argb = 0xff000000u | grey << 16 | grey << 8 | grey;
    for (uint32_t k = 0; k < card_count && verts_left > 12; k++) {
        const placement_t *pl = &placements[card_queue[k]];
        const model_t *m = &models[pl->model];
        const impostor_t *im = m->card;
        const float *r = pl->r, s = pl->scale;
        float centre[3];
        impostor_sample_t sample;
        float basis[9];
        const motion_card_t *motion = placement_motion(m, pl, &sample, centre, basis);
        if (!motion && (!im || pl->cinema_anim)) continue;
        /* r is row-major; read as a SH4ZAM (column-major) matrix it is the transpose, so _transpose is r * v. */
        const shz_mat3x3_t *rot = (const shz_mat3x3_t *)r;
        if (motion) { im = &motion->motion.atlas; rot = (const shz_mat3x3_t *)basis; }
        else {   /* world = r * model */
            shz_vec3_t world = shz_vec3_add(shz_vec3_init(pl->pos[0], pl->pos[1], pl->pos[2]),
                shz_vec3_scale(shz_mat3x3_transform_vec3_transpose(rot,
                    shz_vec3_init(im->centre[0], im->centre[1], im->centre[2])), s));
            centre[0] = world.x; centre[1] = world.y; centre[2] = world.z;
        }
        float half = (motion ? sample.half : im->half) * s;
        uint32_t card_argb = argb;
        if (m->cortana) {   /* the same dimming as her mesh (CORTANA_DIM) */
            uint32_t g = (uint32_t)(b * cortana_level * 255.0f);
            card_argb = 0xff000000u | g << 16 | g << 8 | g;
        }
        if (motion && m->cortana) {   /* additive: the two poses either side of the frame, weighted, add up to one picture at any time (4 vertices more) */
            anim_mat_t root;
            anim_mat_from(sample.rotation, sample.translation, &root);
            for (unsigned i = 0; i < 2; i++) {
                if (sample.pair_weight[i] < 1.0f / 255.0f) continue;
                float c[3], q[9];
                card_root_transform(pl, &root, sample.pair_centre[i], c, q);
                uint32_t g = (uint32_t)(b * cortana_level * sample.pair_weight[i] * 255.0f);
                float h = sample.pair_half[i] * s;
                if (emit_card(im, sample.pair_cell[i], &motion->hdr, c, (const shz_mat3x3_t *)q, h, h * CARD_BIAS,
                              0xff000000u | g << 16 | g << 8 | g))
                    frame_cards++;
            }
            continue;
        }
        if (emit_card(im, motion ? sample.first_cell : 0, motion ? &motion->hdr : &m->card_hdr, centre, rot, half,
                      half * CARD_BIAS, card_argb))
            frame_cards++;
    }
    draw_held_cards(argb);
}

/* Upload the impostor atlases of the loaded models, most placed first, while VRAM stays above CARD_VRAM_RESERVE (model and
 * particle textures still upload lazily during play) and the atlases under CARD_VRAM_MAX. A model left without one keeps
 * the gameplay mesh rules. Required cutscene cards are validated at the existing loading boundary. */
#define CARD_VRAM_RESERVE (768u * 1024u)
/* A weapon an armed actor holds and the grenades (held_card models) keep a quarter of that: they are drawn as these cards or not at all, and the
 * 768 KB left every one of them out at 640x480 once the world textures had loaded (user boot 2026-10-21: weapons and grenades missing). A card
 * that still does not fit falls back to the mesh (draw_weapon_mesh), whose small textures upload lazily from what is left. */
#define CARD_VRAM_RESERVE_HELD (192u * 1024u)
#define CARD_VRAM_MAX ((cinema_mode ? 4096u : 2048u) * 1024u)
static void load_motion_cards(void);

/* Before the scene begins: a lazy clip card (Cortana's) whose clip a placement plays is copied from RAM into the model's one VRAM slot. The
 * render in flight may still read the slot, so it is waited for first (once per clip change, not per frame). */
static void motion_cards_prepare(void) {
    if (!cinema_mode) return;
    for (uint32_t i = 0; i < placement_count; i++) {
        const placement_t *pl = &placements[i];
        model_t *m = &models[pl->model];
        if (!m->motion_slot || !pl->cinema_anim || pl->anim.anim < 0 || pl->hidden || pl->representation != 2) continue;
        motion_card_t *card = m->motion_cards;
        while (card && card->clip != (unsigned)pl->anim.anim) card = card->next;
        if (!card || !card->lazy || m->motion_slot_owner == card) continue;
        pvr_wait_render_done();
        pvr_txr_load(card->tex_ram, m->motion_slot, m->motion_slot_bytes);
        pak_texture entry;
        memset(&entry, 0, sizeof(entry));
        entry.side = card->motion.atlas.side; entry.fmt = card->motion.atlas.fmt;
        entry.flags = card->motion.atlas.flags; entry.mips = card->motion.atlas.mips;
        gpu_texture texture;
        memset(&texture, 0, sizeof(texture)); texture.mem = m->motion_slot;
        make_headers(&texture, &entry);
        card->hdr = m->cortana ? texture.add_full : texture.tr;
        if (m->motion_slot_owner) m->motion_slot_owner->mem = NULL;
        card->mem = m->motion_slot; m->motion_slot_owner = card;
    }
}

/* A card is asked for by a cutscene actor (REPRESENTATION 2 of this BSP) or a .pl placement (byte 29 == 2). The mesh is
 * still needed when another instance of the model keeps it: the card actors then draw cards and the mesh actors meshes. */
static int model_card_requested(const model_t *m) { return !m->machine && (m->cinematic_card_requested || m->placement_card); }
static int model_mesh_requested(const model_t *m) {
    return m->cinematic_mesh_requested || (m->placement_mesh && m->placement_card);
}

/* The model's state for impostor.c's residency policy (pure, host-tested). */
static impostor_card_state_t model_card_state(const model_t *m) {
    impostor_card_state_t s = { .card_requested = model_card_requested(m),
                                .mesh_requested = model_mesh_requested(m),
                                .atlas = m->card_mem ? IMPOSTOR_ATLAS_RESIDENT : m->card_fail };
    if (cinema_mode && m->cinema_blob) {
        s.clips_needed = m->cinema_set.anim_count;
        for (unsigned clip = 0; clip < s.clips_needed; clip++) {
            const motion_card_t *card = m->motion_cards;
            while (card && card->clip != clip) card = card->next;
            if (card) s.clips_resident++;
        }
    }
    return s;
}

static void load_cards(void) {
    if (!model_count)
        return;
    int pak_ok = 0;
    uint32_t head[2], *table = NULL;
    uint16_t *uses = NULL;
    uint8_t *blob = NULL, *tex = NULL;
    FILE *f = fopen(map_file("impostors.pak"), "rb");
    if (!f || !read_at(f, 0, head, 8) || memcmp(head, "DCIP", 4) || head[1] > 1024 ||
        !(table = malloc(head[1] * 12 + 4)) || !(uses = calloc(model_count, sizeof(uint16_t))) ||
        !(blob = malloc(IMPOSTOR_HEADER + IMPOSTOR_MAX_CELS * IMPOSTOR_CEL_BYTES)) ||
        !loading_read(f, 8, table, head[1] * 12))
        goto done;
    pak_ok = 1;
    for (uint32_t i = 0; i < placement_count; i++) {
        if (uses[placements[i].model] < UINT16_MAX) uses[placements[i].model]++;
        if (far_scenery(&placements[i])) models[placements[i].model].far_card = 1;
    }
    /* Static atlases first (an explicit request or a held weapon, most used first), the scripted clip atlases after them
     * (load_motion_cards below): a requested model's static atlas is reserved before any clip can take its VRAM. */
    for (;;) {
        int pick = -1;
        for (uint32_t i = 0; i < model_count; i++) {
            int requested = model_card_requested(&models[i]);
            int held = models[i].held_card && !cinema_mode;   /* a weapon an armed actor holds: drawn only as its card */
            int far = models[i].far_card && !cinema_mode;      /* far scenery: the card stands in past the mesh reach */
            if ((requested || held || far) && !models[i].card_tried &&
                (pick < 0 || (held && !(models[pick].held_card && !cinema_mode)) ||
                 (held == (models[pick].held_card && !cinema_mode) && uses[i] > uses[pick]))) pick = (int)i;   /* held weapons and grenades before the scenery: they have no placement uses to rank by */
        }
        if (pick < 0)
            break;
        model_t *m = &models[pick];
        m->card_tried = 1;
        if (m->distant)
            continue;
        uint32_t row = 0;
        while (row < head[1] && table[row * 3] != m->tag) row++;
        if (row == head[1]) {
            m->card_fail = IMPOSTOR_ATLAS_NO_ROW;
            continue;
        }
        /* Far scenery is never drawn as a card (placement_may_card: the low LOD mesh to the far clip, the user's ruling 2026-10-19), so its atlas
         * would only take VRAM (up to CARD_VRAM_MAX) and could push a requested card out. Keep the parsed header: cutoff0 feeds draw_models'
         * pixel cull through m->card. No atlas, card_mem stays NULL (every card draw gates on it), card_only is not set. */
        const int far_only = m->far_card && !model_card_requested(m) && !(m->held_card && !cinema_mode);
        if (!far_only) m->card_only = 1;
        uint32_t offset = table[row * 3 + 1], size = table[row * 3 + 2];
        uint32_t want = size < IMPOSTOR_HEADER + IMPOSTOR_MAX_CELS * IMPOSTOR_CEL_BYTES ? size
                      : IMPOSTOR_HEADER + IMPOSTOR_MAX_CELS * IMPOSTOR_CEL_BYTES;
        impostor_t *im = malloc(sizeof(impostor_t));
        const char *label = asset_tag_name(m->tag);
        loading_show("Loading object card", label ? label : "impostors.pak");
        if (!im || !loading_read(f, offset, blob, want) || impostor_parse(im, blob, want) < 0 ||
            im->tex_offset + im->tex_size > size) {
            free(im);
            m->card_fail = IMPOSTOR_ATLAS_BAD;
            continue;
        }
        if (far_only) {
            if (m->card) free(im);
            else m->card = im;
            continue;
        }
        uint32_t bytes = (im->tex_size + 31) & ~31u;
        pvr_ptr_t mem = NULL;
        if (card_vram + bytes <= CARD_VRAM_MAX && pvr_mem_available() >= bytes + (m->held_card && !cinema_mode ? CARD_VRAM_RESERVE_HELD : CARD_VRAM_RESERVE) &&
            (tex = memalign(32, bytes)) && loading_read(f, offset + im->tex_offset, tex, im->tex_size) &&
            (mem = pvr_mem_malloc(bytes)))
            pvr_txr_load(tex, mem, bytes);
        free(tex);
        tex = NULL;
        if (!mem) {
            printf("Object card skipped (VRAM): tag %lu, %lu KB resident\n", (unsigned long)m->tag, (unsigned long)(card_vram / 1024));
            free(im);
            m->card_fail = IMPOSTOR_ATLAS_VRAM;
            continue;
        }
        pak_texture e;
        memset(&e, 0, sizeof(e));
        e.side = im->side; e.fmt = im->fmt; e.flags = im->flags; e.mips = im->mips;
        gpu_texture t;
        memset(&t, 0, sizeof(t));
        t.mem = mem;
        make_headers(&t, &e);
        m->card = im;
        m->card_mem = mem;
        m->card_bytes = bytes;
        m->card_hdr = m->cortana ? t.add_full : t.tr;   /* her card is light on black: additive (cortana_card.py) */
        card_vram += bytes;
    }
done:
    free(table); free(uses); free(blob);
    if (f) fclose(f);
    if (!pak_ok)   /* no usable impostors.pak: every requested static atlas is missing */
        for (uint32_t i = 0; i < model_count; i++)
            if (!models[i].card_mem && !models[i].card_fail && !models[i].distant &&
                model_card_requested(&models[i])) {
                models[i].card_tried = 1;
                models[i].card_fail = IMPOSTOR_ATLAS_NO_PAK;
            }
    if (cinema_mode) load_motion_cards();
}

/* Scene/clip keyed atlases: I/O and uploads only at loading boundaries. A requested card whose clips are missing, stale or
 * over budget degrades to the mesh (resolve_card_requests). */
#define MOTION_CARD_RAM_MAX (256u * 1024u)
static void load_motion_cards(void) {
    if (!cinema_mode) return;
    FILE *f = fopen(map_file("campaign/scripted_impostors.pak"), "rb");
    uint32_t head[2], *table = NULL;
    if (!f) return;
    if (!read_at(f, 0, head, 8) || memcmp(head, "DCSP", 4) || head[1] > 4096 ||
        !(table = malloc(head[1] * 12 + 4)) || !loading_read(f, 8, table, head[1] * 12) ||
        fseek(f, 0, SEEK_END)) goto done;
    long length = ftell(f);
    if (length < 0) goto done;
    for (uint32_t i = 0; i < model_count; i++) {
        model_t *m = &models[i];
        if (!m->cinematic_card_requested || !m->cinema_blob || m->motion_tried ||
            m->distant) continue;
        /* A requested model without its static atlas degrades to the mesh whatever its clips do: spend no VRAM on them. */
        if (!m->card_mem) continue;
        m->motion_tried = 1;
        unsigned loaded = 0;
        for (uint32_t j = 0; j < head[1]; j++) {
            uint32_t key = table[j*3], offset = table[j*3+1], size = table[j*3+2];
            unsigned clip = (key >> 16) & 255u;
            if (key >> 24 != stats_scene || (key & 65535u) != m->tag || clip >= m->cinema_set.anim_count) continue;
            const motion_card_t *resident = m->motion_cards;
            while (resident && resident->clip != clip) resident = resident->next;
            if (resident) { loaded++; continue; }
            if (size < 32 || size > 512u * 1024u || offset < 8 + head[1] * 12 ||   /* Cortana's 1024 square clip atlas is 352 KB */
                offset > (uint32_t)length || size > (uint32_t)length - offset) continue;
            uint8_t *blob = memalign(32, (size + 31) & ~31u);
            motion_card_t *card = calloc(1, sizeof(*card));
            if (!blob || !card) { free(blob); free(card); break; }
            loading_show("Loading scripted object card", asset_tag_name(m->tag));
            int valid = loading_read(f, offset, blob, size) &&
                        impostor_motion_parse(&card->motion, blob, size) == 0;
            uint32_t bytes = (card->motion.atlas.tex_size + 31) & ~31u;
            uint32_t metadata = card->motion.texture_offset;
            int lazy = m->cortana;   /* her clip atlases are 352 KB each: only one is in VRAM at a time (motion_cards_prepare) */
            if (!valid || card->motion.graph_crc != m->cinema_crc || card->motion.model_crc != m->model_crc ||
                card->motion.frames != anim_frame_count(&m->cinema_set, (int)clip) ||
                metadata > size || card->motion.atlas.tex_size > size - metadata ||
                (!lazy && (bytes + card_vram > CARD_VRAM_MAX || pvr_mem_available() < bytes + CARD_VRAM_RESERVE)) ||
                metadata + sizeof(*card) + motion_card_ram > MOTION_CARD_RAM_MAX ||
                !(card->data = malloc(metadata)) || (!lazy && !(card->mem = pvr_mem_malloc(bytes)))) {
                free(card->data); free(card); free(blob); continue;
            }
            if (lazy) {
                if (!m->motion_slot) {
                    if (bytes + card_vram > CARD_VRAM_MAX || pvr_mem_available() < bytes + CARD_VRAM_RESERVE ||
                        !(m->motion_slot = pvr_mem_malloc(bytes))) { free(card->data); free(card); free(blob); continue; }
                    m->motion_slot_bytes = bytes; card_vram += bytes;
                }
                card->tex_ram = memalign(32, bytes);
                if (!card->tex_ram) { free(card->data); free(card); free(blob); continue; }
                memset(card->tex_ram, 0, bytes);
                memcpy(card->tex_ram, blob + metadata, card->motion.atlas.tex_size);
                card->lazy = 1;
            } else {
                /* Texture DMA includes alignment padding at the end of our allocation. */
                memset(blob + size, 0, ((size + 31) & ~31u) - size);
                pvr_txr_load(blob + metadata, card->mem, bytes);
            }
            memcpy(card->data, blob, metadata);
            free(blob);
            /* Rebind borrowed root/pose pointers to retained metadata. */
            if (impostor_motion_parse(&card->motion, card->data, metadata) < 0) {
                pvr_mem_free(card->mem); free(card->data); free(card); continue;
            }
            card->bytes = bytes;
            if (!lazy) {
                pak_texture entry;
                memset(&entry, 0, sizeof(entry));
                entry.side = card->motion.atlas.side; entry.fmt = card->motion.atlas.fmt;
                entry.flags = card->motion.atlas.flags; entry.mips = card->motion.atlas.mips;
                gpu_texture texture;
                memset(&texture, 0, sizeof(texture)); texture.mem = card->mem;
                make_headers(&texture, &entry);
                card->hdr = m->cortana ? texture.add_full : texture.tr;
                card_vram += bytes;
            }
            card->metadata_bytes = metadata + sizeof(*card);
            card->clip = clip; card->next = m->motion_cards; m->motion_cards = card;
            motion_card_ram += card->metadata_bytes;
            loaded++;
        }
        printf("Scripted cards: scene %u model %lu clips %u/%u, atlas %lu KB metadata %lu KB\n",
               stats_scene, (unsigned long)m->tag, loaded, m->cinema_set.anim_count,
               (unsigned long)(card_vram / 1024), (unsigned long)(motion_card_ram / 1024));
    }
done:
    free(table); fclose(f);
}

/* Settle every card request once the atlases are loaded. OpenCE draws every object as a mesh (render_objects.c
 * render_object_list), so a card is the Dreamcast VRAM/vertex adaptation and a request that cannot be satisfied (no atlas
 * row, unreadable atlas, VRAM cap or reserve, missing clips, motion RAM cap) degrades PER MODEL to the mesh: the atlas is
 * released for the mesh textures, its placements lose representation 2, and the reason is logged. It never fails the
 * scene. Vehicles follow the same rule. */
static void resolve_card_requests(void) {
    for (uint32_t i = 0; i < model_count; i++) {
        model_t *m = &models[i];
        impostor_card_state_t state = model_card_state(m);
        int verdict = impostor_card_verdict(&state);
        m->card_degraded = verdict == IMPOSTOR_CARD_DEGRADE;
        if (verdict != IMPOSTOR_CARD_DEGRADE) continue;
        const char *name = asset_tag_name(m->tag);
        printf("Card request degraded to mesh: %s (tag %lu): %s", name ? name : "?", (unsigned long)m->tag,
               impostor_card_reason(&state));
        if (state.clips_needed) printf(" (clips %u/%u)", state.clips_resident, state.clips_needed);
        printf(", %lu KB atlas, %lu KB VRAM free\n", (unsigned long)(card_vram / 1024), (unsigned long)(pvr_mem_available() / 1024));
        free_cards(m);   /* its VRAM now belongs to the mesh textures */
        m->card_only = 0;
    }
    /* Placements read from the .pl file keep their request only when it was met; cutscene actors are rebuilt each frame. */
    for (uint32_t k = 0; k < static_placement_count; k++)
        placements[k].representation = (uint8_t)impostor_card_representation(
            placements[k].representation, models[placements[k].model].card_degraded ? IMPOSTOR_CARD_DEGRADE : IMPOSTOR_CARD_OK);
}

/* First-person weapon: the engine's own state machine and overlays (fp_weapon.c) over the pistol's graph, drawn as the pistol
 * and the Chief's hands, both models over that one graph. */
static fp_weapon_t fp;
static int fp_ready;                          /* the weapon and its graph are there */
static anim_mat_t fp_world[ANIM_MAX_NODES];   /* graph matrices of this frame, camera space (x forward, y left, z up) */
static float throttle_forward, throttle_left;
static int airborne;

static float fp_prev_reload;
static void viewmodel_init(void) {
    fp_prev_reload = 0.0f;
    viewmodel=gun_models[weapon.kind];armsmodel=hand_models[weapon.kind];
    fp_ready = viewmodel && viewmodel->graph && viewmodel->rig;
    if (fp_ready) {
        fp_init(&fp, &viewmodel->graph->set);
        fp_set_overheated(&fp, weapon.overheated);
        fp_message(&fp, FP_MSG_READY);
    }
}

/* fp_prev_reload (above): weapon.reload_t of the last frame; a chained shotgun reload is told from a new one by it */
static uint8_t fp_shotgun_empty;   /* the shotgun's reload began on an empty magazine: it ends with the pump (exit empty) */
static void viewmodel_update(float dt, int ev, int mag_before, int drew) {
    int reloading = weapon.reload_t > 0.0f;
    if (!fp_ready) {
        fp_prev_reload = weapon.reload_t;
        return;
    }
    const wpn_def_t *wd = weapon_def(weapon.kind);
    int shotgun = wd->type == 1;   /* weapon type shotgun (weapon_definitions.h) */
    fp_set_overheated(&fp, weapon.overheated);
    if (drew) fp_message(&fp, FP_MSG_READY);
    if (ev & WPN_EV_FIRE) fp_message(&fp, FP_MSG_FIRE);
    if (ev & WPN_EV_FIRE2) fp_message(&fp, FP_MSG_FIRE2);
    if (ev & WPN_EV_OVERHEAT) fp_message(&fp, FP_MSG_OVERHEATING);
    if (ev & WPN_EV_RELOAD) {
        if (shotgun) {   /* first_person_weapons.c:1520 the first cycle is the enter animation, the rest the shell animation */
            if (fp_prev_reload <= 0.0f) { fp_shotgun_empty = mag_before == 0; fp_message(&fp, FP_MSG_SHOTGUN_ENTER); }
            else fp_message(&fp, FP_MSG_RELOAD_EMPTY);
        } else fp_message(&fp, mag_before == 0 ? FP_MSG_RELOAD_EMPTY : FP_MSG_RELOAD_FULL);
    } else if (shotgun && fp_prev_reload > 0.0f && !reloading)   /* the last shell is in: pump (empty to begin with) or close */
        fp_message(&fp, fp_shotgun_empty ? FP_MSG_SHOTGUN_EXIT_EMPTY : FP_MSG_SHOTGUN_EXIT_FULL);
    fp_prev_reload = weapon.reload_t;
    fp_update(&fp, dt, throttle_forward, throttle_left, airborne, yaw, pitch);
    anim_mat_t root;
    anim_mat_identity(&root);
    fp_build(&fp, weapon.mag, &root, fp_world);
}

/* Advance the idle loops of animated bipeds near the camera. */
static void update_placement_anims(float dt) {
    for (uint32_t k = 0; k < placement_count; k++) {
        placement_t *pl = &placements[k];
        if (pl->anim.anim < 0 || (!cinema_mode && (pl->actor >= 0 || pl->corpse)))   /* actors and bodies have their own animator (sync_actor_models) */
            continue;
        float dx = pl->pos[0] - cam[0], dy = pl->pos[1] - cam[1], dz = pl->pos[2] - cam[2];
        if (dx * dx + dy * dy + dz * dz < MODEL_ANIM_FAR * MODEL_ANIM_FAR)
            anim_update(&models[pl->model].graph->set, &pl->anim, dt);
    }
}

/* The weapon's and hands' animations are in camera space (x forward, y left, z up; the gun is 0.12..0.2 wu ahead and 0.03..0.12
 * below the eye, the hands start 0.07 behind it) and were made for this field of view: the rig is drawn exactly at the eye, with the
 * rasterizer's first-person near plane (what is behind the eye is clipped, as in the game). */
#define VM_NEAR 0.01171875f   /* rasterizer_global_defaults.first_person_weapon_near_clip_distance */
/* The gun and arms skins are posed once a frame and read by both lists (opaque, translucent): rig_skin was run for each twice. The pose
 * inputs (fp_world, the rigs) do not change between the two calls. render_world clears fp_skin_ready. */
static anim_mat_t fp_skin_gun[ANIM_MAX_NODES], fp_skin_arms[ANIM_MAX_NODES];
static int fp_skin_ready;
/* The rig's placement: exactly at the eye, rig x -> forward, y -> left, z -> up (draw_viewmodel, and draw_hero_detail for the same z). */
static void viewmodel_place(placement_t *pl) {
    pl->scale = 1.0f;
    for (int i = 0; i < 3; i++) {
        pl->pos[i] = cam[i];
        pl->r[i * 3 + 0] = fwd_axis[i];
        pl->r[i * 3 + 1] = -right_axis[i];
        pl->r[i * 3 + 2] = up_axis[i];
    }
}
static void draw_viewmodel(int translucent) {
    if (!translucent) fp_arms_detail = 0;
    /* dead: the first person weapon is gone the tick the unit dies (first_person_weapons.c:654 render_update shows it only when the
     * director's perspective is first person, and the dead camera is neutral, camera/director.c:300-326) */
    if (!viewmodel || !walk_mode || cinema_mode || (campaign_mode && (!campaign_armed || gameplay.player.dead)) || cinematic_on || (scam.on && scam.have) || player_vehicle >= 0 || chasecam_busy(&chase_cam))
        return;   /* seated: the driver has no weapon (a seat of the Warthog allows none in v1) */
    placement_t pl;
    viewmodel_place(&pl);
    near_z = VM_NEAR;
    flash_models = 0;   /* Dreamcast choice: OpenCE lights the gun and arms too (ligh flags 25 lack dont_light_own_object), see docs */
    /* The first person gun and arms take the light at the camera (the light grid under the player's eye), tracked once per frame. */
    static objlight_state_t fp_light;
    static uint32_t fp_light_frame, fp_light_tick;
    const objlight_lighting_t *light = NULL;
    if (object_lighting_mode >= VIDEO_LIGHTING_LIGHTMAP && light_grid.layer_count) {
        if (fp_light_frame != light_frame) {
            uint32_t ticks = gameplay.tick - fp_light_tick;
            if (fp_light_frame + 1 != light_frame) fp_light.primed = 0;   /* not drawn last frame (a cutscene, a seat): take the sample whole */
            objlight_track(&fp_light, &light_grid, cam, 0.25f, 0, ticks < 1 ? 1 : ticks > 30 ? 30 : ticks);
            fp_light_frame = light_frame;
            fp_light_tick = gameplay.tick;
        }
        light = &fp_light.lighting;
    }
    if (fp_ready) {
        const int arms = armsmodel && armsmodel->rig;
        if (!fp_skin_ready) {
            rig_skin(viewmodel->rig, fp_world, fp_skin_gun);
            if (arms) rig_skin(armsmodel->rig, fp_world, fp_skin_arms);
            fp_skin_ready = 1;
        }
        build_ctx(viewmodel, &pl, fp_skin_gun, light);
        draw_regions(viewmodel, 0, translucent, 0);
        if (arms) {
            build_ctx(armsmodel, &pl, fp_skin_arms, light);
            draw_regions(armsmodel, 0, translucent, 0);
            if (!translucent) fp_arms_detail = armsmodel->detail && armour_detail && verts_left > 6;   /* drawn whole: draw_hero_detail lays them again */
        }
    } else {   /* no animations on the disc: the bare gun in front of the camera, bind pose */
        pl.scale = 1.5f;
        for (int i = 0; i < 3; i++)
            pl.pos[i] = cam[i] + fwd_axis[i] * 0.30f + right_axis[i] * 0.11f - up_axis[i] * 0.085f;
        build_ctx(viewmodel, &pl, NULL, light);
        draw_regions(viewmodel, 0, translucent, 0);
    }
    near_z = world_near_z;
    flash_models = flash_objects;
}

/* ---- weapon/impact/explosion particles (fx.c): camera-facing quads from the Halo particle sheets in bitmaps.pak ----
 * Drawn at the end of the translucent list so they depth-test against the world in both render paths. Additive sheets add
 * light (flash, sparks, fire); smoke blends. One header per sheet and blend, built when the sheet first loads. */
static pvr_poly_hdr_t fx_hdr[FX_SHEETS][2];
static uint8_t fx_hdr_state[FX_SHEETS];   /* 0 untried, 1 ready, 2 unavailable */
/* Data-driven sprites (fx_particle_t.tag != 0: attachment emitters, material effects): one header pair per bitmaps.pak tag and bitmap data
 * index (a sheet of two sub-bitmaps is two rows), alpha blend and add. */
#define FX_TAG_HEADERS 48
static struct { uint32_t tag; uint8_t bitmap, state; pvr_poly_hdr_t hdr[2]; } fx_tag_hdr[FX_TAG_HEADERS];
static unsigned fx_tag_hdr_count;
static void reset_fx_headers(void) { memset(fx_hdr_state,0,sizeof(fx_hdr_state)); fx_tag_hdr_count = 0; }

static const pvr_poly_hdr_t *fx_tag_header(uint32_t tag, unsigned bitmap, int additive) {
    unsigned i = 0;
    while (i < fx_tag_hdr_count && (fx_tag_hdr[i].tag != tag || fx_tag_hdr[i].bitmap != bitmap)) i++;
    if (i == fx_tag_hdr_count) {
        if (fx_tag_hdr_count >= FX_TAG_HEADERS) return NULL;   /* more sheets than slots this BSP: the rest are not drawn */
        fx_tag_hdr[i].tag = tag; fx_tag_hdr[i].bitmap = (uint8_t)bitmap; fx_tag_hdr[i].state = 2;
        fx_tag_hdr_count++;
        int entry = find_entry(tag, (int)bitmap);
        gpu_texture *t = texture_for(entry);
        if (t) {
            const pak_texture *e = &entries[entry];
            for (int add = 0; add < 2; add++) {
                pvr_poly_cxt_t c;
                pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, pvr_format(e), e->side, TEX_H(e), t->mem, PVR_FILTER_BILINEAR);
                c.gen.culling = PVR_CULLING_NONE;
                c.depth.write = PVR_DEPTHWRITE_DISABLE;
                c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;
                if (add) { c.blend.src = PVR_BLEND_ONE; c.blend.dst = PVR_BLEND_ONE; }
                pvr_poly_compile(&fx_tag_hdr[i].hdr[add], &c);
            }
            fx_tag_hdr[i].state = 1;
        }
    }
    return fx_tag_hdr[i].state == 1 ? &fx_tag_hdr[i].hdr[additive ? 1 : 0] : NULL;
}

static int fx_sheet_ready(unsigned sheet) {
    if (fx_hdr_state[sheet] == 0) {
        fx_hdr_state[sheet] = 2;
        int entry = find_entry(fx_sheet_tag(sheet), 0);
        gpu_texture *t = texture_for(entry);
        if (t) {
            const pak_texture *e = &entries[entry];
            for (int additive = 0; additive < 2; additive++) {
                pvr_poly_cxt_t c;
                pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, pvr_format(e), e->side, TEX_H(e), t->mem, PVR_FILTER_BILINEAR);
                c.gen.culling = PVR_CULLING_NONE;
                c.depth.write = PVR_DEPTHWRITE_DISABLE;
                c.txr.mipmap = (e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE;
                if (sheet == FX_SHEET_DECAL) {   /* OpenCE "double multiply" (the bullet hole decal tags): framebuffer * 2 * texel, the PVR's other-colour blend both ways */
                    c.blend.src = PVR_BLEND_DESTCOLOR;
                    c.blend.dst = PVR_BLEND_DESTCOLOR;   /* value 2 is the hardware "other colour": the source colour in the destination factor */
                    c.gen.specular = PVR_SPECULAR_ENABLE;   /* the offset colour carries the fade toward neutral (draw_decals) */
                } else if (additive) {
                    c.blend.src = PVR_BLEND_ONE;
                    c.blend.dst = PVR_BLEND_ONE;
                }
                pvr_poly_compile(&fx_hdr[sheet][additive], &c);
            }
            fx_hdr_state[sheet] = 1;
        }
    }
    return fx_hdr_state[sheet] == 1;
}


/* ---- projectiles and tracers (W7). They are drawn straight from the pool, not as particles (FX_MAX stays for impacts and smoke):
 * a streak is a quad stretched from the projectile's head to its tail, additive, tinted with the exported light colour. ---- */
typedef struct { float a[3], b[3], age, life, size; uint32_t rgb; uint8_t sheet; } tracer_t;
#define MAX_TRACERS 24
static tracer_t tracers[MAX_TRACERS];
static unsigned next_tracer;

static void add_tracer(const float a[3], const float b[3], float life, float size, uint32_t rgb) {
    tracer_t *t = &tracers[next_tracer++ % MAX_TRACERS];
    memcpy(t->a, a, 12); memcpy(t->b, b, 12);
    t->age = 0.0f; t->life = life; t->size = size; t->rgb = rgb; t->sheet = FX_SHEET_FLASH;
}

static void to_camera(const float p[3], float out[3]) {
    float dx = p[0] - cam[0], dy = p[1] - cam[1], dz = p[2] - cam[2];
    out[0] = dx * right_axis[0] + dy * right_axis[1] + dz * right_axis[2];
    out[1] = dx * up_axis[0] + dy * up_axis[1] + dz * up_axis[2];
    out[2] = dx * fwd_axis[0] + dy * fwd_axis[1] + dz * fwd_axis[2];
}

/* One collision ray along the reticle. Deliberately bounded by the ligh tag's 6 wu radius: it fills the PVR's coarse-vertex hole
 * at the actual crosshair impact, rather than extending the authored OpenCE flashlight range. */
static void flashlight_aim_update(void) {
    uint64_t now = timer_ms_gettime64();
    if (!flash_active() || flash.power <= 0.0f || !coll_loaded()) {
        flash_aim.hit = 0;
        flash_aim_next_ms = 0;
        return;
    }
    if (now < flash_aim_next_ms)
        return;
    flash_aim_next_ms = now + 33;   /* one point trace per 30 Hz tick at most */
    float end[3];
    for (int k = 0; k < 3; k++) end[k] = cam[k] + fwd_axis[k] * FLASHLIGHT_RADIUS;
    coll_trace_t t;
    if (!coll_trace(cam, end, 0.0f, &t) || t.fraction >= 1.0f) {
        flash_aim.hit = 0;
        return;
    }
    for (int k = 0; k < 3; k++) {
        flash_aim.pos[k] = cam[k] + (end[k] - cam[k]) * t.fraction;
        flash_aim.normal[k] = t.normal[k];
    }
    flash_aim.hit = shz_vec3_magnitude_sqr(shz_vec3_init(t.normal[0], t.normal[1], t.normal[2])) > 0.25f;
}

/* A small additive impact splash makes the crosshair hit visible even when its BSP triangle's vertices all lie outside the
 * spotlight. The existing Halo muzzle-flash sheet supplies a soft falloff; depth testing keeps it on the floor, wall or ceiling.
 * This is a Dreamcast-only rasterisation aid, not a second OpenCE light. NOT DRAWN since the user's ruling 2026-10-20 (the yellow card on the wall
 * was ugly; only the light stays): the call in render_world is removed, the function is kept for reference. */
static __attribute__((unused)) void draw_flashlight_aim(void) {
    if (!flash_aim.hit || flash.power <= 0.0f || verts_left <= 12 || !fx_sheet_ready(FX_SHEET_FLASH))
        return;
    float d[3];
    to_camera(flash_aim.pos, d);
    if (d[2] <= near_z || d[2] >= FLASHLIGHT_RADIUS)
        return;
    shz_vec3_t n = shz_vec3_normalize(shz_vec3_init(flash_aim.normal[0], flash_aim.normal[1], flash_aim.normal[2]));
    shz_vec3_t up = shz_vec3_init(up_axis[0], up_axis[1], up_axis[2]);
    shz_vec3_t tangent = shz_vec3_cross(up, n);
    if (shz_vec3_magnitude_sqr(tangent) < 0.01f)
        tangent = shz_vec3_cross(shz_vec3_init(right_axis[0], right_axis[1], right_axis[2]), n);
    tangent = shz_vec3_normalize(tangent);
    shz_vec3_t bitangent = shz_vec3_cross(n, tangent);
    float range = shz_sqrtf(shz_vec3_magnitude_sqr(shz_vec3_init(d[0], d[1], d[2])));
    float size = 0.28f + 0.11f * range;   /* roughly the authored 20 degree full-strength cone at the hit */
    float uv[4];
    fx_sprite_uv(FX_SHEET_FLASH, 0, uv);
    uint32_t vcol = (uint32_t)(flash.power * 64.0f) & 255u;
    uint32_t argb = 0xff000000u | vcol << 16 | vcol << 8 | vcol;
    pvr_prim(&fx_hdr[FX_SHEET_FLASH][1], sizeof(fx_hdr[0][0]));
    for (int k = 0; k < 4; k++) {
        float sx = (k & 1) ? size : -size, sy = (k & 2) ? -size : size;
        shz_vec3_t wp = shz_vec3_add(shz_vec3_add(shz_vec3_init(flash_aim.pos[0], flash_aim.pos[1], flash_aim.pos[2]),
                                                   shz_vec3_scale(n, 0.012f)),
                                      shz_vec3_add(shz_vec3_scale(tangent, sx), shz_vec3_scale(bitangent, sy)));
        float cv[3] = { wp.x, wp.y, wp.z };
        to_camera(cv, d);
        if (d[2] < near_z) return;
        float inv = shz_invf_fsrra(d[2]);
        pvr_vertex_t v;
        v.flags = k == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v.oargb = 0; v.argb = argb;
        v.x = 320.0f * rscale_x + d[0] * inv * focal * xsq * rscale_x;
        v.y = 240.0f * rscale - d[1] * inv * focal * rscale;
        v.z = inv;
        v.u = (k & 1) ? uv[2] : uv[0]; v.v = (k & 2) ? uv[3] : uv[1];
        pvr_prim(&v, sizeof(v));
    }
    verts_left -= 4;
    frame_vertices += 4;
    frame_triangles += 2;
}

/* One streak quad from head to tail (world points), half width `size` at the head, in sheet `sheet`. argb carries the fade. */
static void draw_streak(unsigned sheet, int add, const float head[3], const float tail[3], float size, uint32_t argb) {
    if (verts_left <= 12 || !fx_sheet_ready(sheet)) return;
    float h[3], t[3];
    to_camera(head, h); to_camera(tail, t);
    if (h[2] < near_z && t[2] < near_z) return;
    if (h[2] < near_z) { float k = (near_z - h[2]) / (t[2] - h[2]); for (int i = 0; i < 3; i++) h[i] += (t[i] - h[i]) * k; }
    if (t[2] < near_z) { float k = (near_z - t[2]) / (h[2] - t[2]); for (int i = 0; i < 3; i++) t[i] += (h[i] - t[i]) * k; }
    if (h[2] > FAR_Z && t[2] > FAR_Z) return;
    float ih = shz_invf_fsrra(h[2]), it = shz_invf_fsrra(t[2]);
    float hx = 320.0f * rscale + h[0] * ih * focal * xsq * rscale, hy = 240.0f * rscale - h[1] * ih * focal * rscale;
    float tx = 320.0f * rscale + t[0] * it * focal * xsq * rscale, ty = 240.0f * rscale - t[1] * it * focal * rscale;
    float dx = tx - hx, dy = ty - hy, len = sqrtf(dx * dx + dy * dy);
    if (len < 0.5f) { dx = 1.0f; dy = 0.0f; len = 1.0f; }
    float nx = -dy / len, ny = dx / len;
    float wh = size * focal * ih * rscale, wt = size * focal * it * rscale;
    if (wh < 0.6f) wh = 0.6f;
    if (wt < 0.4f) wt = 0.4f;
    float uv[4];
    fx_sprite_uv(sheet, 0, uv);
    pvr_prim(&fx_hdr[sheet][add], sizeof(fx_hdr[0][0]));
    const float px[4] = { hx + nx * wh, hx - nx * wh, tx + nx * wt, tx - nx * wt }, py[4] = { hy + ny * wh, hy - ny * wh, ty + ny * wt, ty - ny * wt };
    const float vi[4] = { ih, ih, it, it };
    for (int k = 0; k < 4; k++) {
        pvr_vertex_t v;
        v.flags = k == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v.oargb = 0; v.argb = argb;
        v.x = px[k] * fsaa_x; v.y = py[k]; v.z = vi[k];   /* the width is worked out in output pixels: only the result is stretched */
        v.u = (k & 1) ? uv[2] : uv[0];
        v.v = (k & 2) ? uv[3] : uv[1];
        pvr_prim(&v, sizeof(v));
    }
    verts_left = verts_left > 4 ? verts_left - 4 : 0;
    frame_vertices += 4;
    frame_triangles += 2;
}

static uint32_t rgb565_to_rgb(uint16_t c, float scale) {
    float r = (float)(c >> 11) * (1.0f / 31.0f), g = (float)(c >> 5 & 63u) * (1.0f / 63.0f), b = (float)(c & 31u) * (1.0f / 31.0f);
    r = fminf(r * scale, 1.0f); g = fminf(g * scale, 1.0f); b = fminf(b * scale, 1.0f);
    return (uint32_t)(r * 255.0f + 0.5f) << 16 | (uint32_t)(g * 255.0f + 0.5f) << 8 | (uint32_t)(b * 255.0f + 0.5f);
}

/* A thrown grenade as a card of its equipment model (grenade_models; Dreamcast departure, the model is a card as the held weapons are),
 * turning about the vertical as it flies; 0 when this BSP has no card for its type (the caller draws the old ball or glow). */
static int draw_grenade_card(const gameplay_projectile_t *p, int slot, const float head[3]) {
    for (unsigned g = 0; g < 2; g++) {
        const wpn_grenade_def_t *gd = weapon_grenade(g);
        if (!gd || gd->projectile_def != p->def) continue;
        int w = grenade_models[g];
        if (w < 0) return 0;
        const model_t *m = &models[w];
        float spin = (float)(gameplay.tick * 3 + slot * 7) * 0.35f, c = shz_cosf(shz_fmodf(spin, 6.2831853f)), s = shz_sinf(shz_fmodf(spin, 6.2831853f));
        const float r[9] = { c, -s, 0, s, c, 0, 0, 0, 1 };   /* row-major, as held_card_t.r */
        if (!m->card_mem || !m->card) {   /* the atlas is not resident (VRAM): the grenade is its mesh, never the dark dot */
            draw_weapon_mesh(w, head, r);
            return 1;
        }
        const shz_mat3x3_t *rot = (const shz_mat3x3_t *)r;
        shz_vec3_t world = shz_vec3_add(shz_vec3_init(head[0], head[1], head[2]),
            shz_mat3x3_transform_vec3_transpose(rot, shz_vec3_init(m->card->centre[0], m->card->centre[1], m->card->centre[2])));
        float centre[3] = { world.x, world.y, world.z };
        uint32_t grey = (uint32_t)((brightness < 1.0f ? brightness : 1.0f) * 255.0f);
        if (emit_card(m->card, 0, &m->card_hdr, centre, rot, m->card->half, 0.0f, 0xff000000u | grey << 16 | grey << 8 | grey)) frame_cards++;
        return 1;
    }
    return 0;
}

static void draw_projectiles(void) {
    if (!walk_mode || cinema_mode || !campaign_mode) return;
    float frac = gameplay.accumulator * 30.0f;   /* between the last tick and the next: GP_STEP seconds */
    if (frac > 1.0f) frac = 1.0f;
    for (int i = 0; i < GP_MAX_PROJECTILES; i++) {
        const gameplay_projectile_t *p = &gameplay.projectiles[i];
        const wpn_projectile_def_t *d = p->active ? weapon_projectile(p->def) : NULL;
        if (!d || d->render_class == WPN_RENDER_BULLET) continue;
        float head[3], tail[3];
        for (int k = 0; k < 3; k++) head[k] = p->prev[k] + (p->pos[k] - p->prev[k]) * frac;
        float speed = sqrtf(p->vel[0] * p->vel[0] + p->vel[1] * p->vel[1] + p->vel[2] * p->vel[2]);
        float tail_length = speed > 1.0e-4f ? fminf(speed * 0.6f, 0.9f) / speed : 0.0f;   /* up to a bit under one world unit of streak */
        for (int k = 0; k < 3; k++) tail[k] = head[k] - p->vel[k] * tail_length;
        uint32_t argb;
        float size;
        if (d->render_class == WPN_RENDER_BOLT) {   /* plasma bolts: the exported light colour, the charged bolt larger */
            size = d->guided_rad_per_tick > 0.0f ? 0.07f : d->vf < d->v0 ? 0.035f : 0.028f;
            argb = 0xff000000u | rgb565_to_rgb(d->light_rgb565, 1.0f);
            draw_streak(FX_SHEET_FLASH, 1, head, tail, size, argb);
        } else if (d->render_class == WPN_RENDER_GRENADE) {
            if (draw_grenade_card(p, i, head)) continue;
            if (d->flags & 4u) {   /* the plasma grenade glows blue */
                float pulse = 0.75f + 0.25f * shz_sinf(shz_fmodf((float)(gameplay.tick + i * 3) * 0.5f, 6.2831853f));   /* wrapped: -mfsca's ftrc overflows past ~3.8 h of ticks */
                argb = 0xff000000u | rgb565_to_rgb(d->light_rgb565 ? d->light_rgb565 : 0x3d9f, pulse);
                draw_streak(FX_SHEET_FLASH, 1, head, head, 0.05f, argb);
            } else
                draw_streak(FX_SHEET_SMOKE, 0, head, head, 0.022f, 0xff606058u);   /* a frag grenade: a dark ball */
        } else if (d->area_cutoff <= 0.0f && fx_sheet_ready(FX_SHEET_NEEDLE)) {
            /* A needle. OpenCE draws its model (weapons\needler\projectile, shader `needler luminous`, the `needler needles` map) and the
             * `needler contrail` contrail, both additive with WHITE vertex colour: the pink is the maps' own. Dreamcast: one additive quad of
             * the contrail map, 0.04 wu wide (the contrail's width); a stuck needle keeps a steady glow (OpenCE has no pulse). */
            draw_streak(FX_SHEET_NEEDLE, 1, head, (p->flags & GP_PF_ATTACHED) ? head : tail, 0.04f, 0xffffffffu);
        } else if (p->flags & GP_PF_ATTACHED) {   /* needles stuck in a body (fallback without the contrail map): a pulse */
            float pulse = 0.55f + 0.45f * sinf((float)(gameplay.tick * 2 + i) * 0.7f);
            argb = 0xff000000u | ((uint32_t)(220.0f * pulse) << 16) | ((uint32_t)(60.0f * pulse) << 8) | (uint32_t)(255.0f * pulse);
            draw_streak(FX_SHEET_FLASH, 1, head, head, 0.016f, argb);
        } else if (d->area_cutoff > 0.0f) {   /* the rocket: a bright head (its smoke trail is particles, spawned each tick) */
            draw_streak(FX_SHEET_FLASH, 1, head, tail, 0.03f, 0xffffc880u);
        } else {   /* a needle in flight: a short magenta streak */
            draw_streak(FX_SHEET_FLASH, 1, head, tail, 0.012f, 0xffe040ffu);
        }
    }
    for (int i = 0; i < MAX_TRACERS; i++) {
        tracer_t *t = &tracers[i];
        if (t->life <= 0.0f || t->age >= t->life) continue;
        float fade = 1.0f - t->age / t->life;
        float tail[3];   /* a bright segment 1.2 wu long that runs from the muzzle to the impact */
        float dx = t->b[0] - t->a[0], dy = t->b[1] - t->a[1], dz = t->b[2] - t->a[2];
        float len = sqrtf(dx * dx + dy * dy + dz * dz);
        if (len < 0.01f) continue;
        float at = len * (t->age / t->life), tail_at = fmaxf(at - 1.2f, 0.0f);
        float head[3] = { t->a[0] + dx * (at / len), t->a[1] + dy * (at / len), t->a[2] + dz * (at / len) };
        tail[0] = t->a[0] + dx * (tail_at / len); tail[1] = t->a[1] + dy * (tail_at / len); tail[2] = t->a[2] + dz * (tail_at / len);
        uint32_t r = (t->rgb >> 16 & 255u), g = (t->rgb >> 8 & 255u), b = (t->rgb & 255u);
        draw_streak(t->sheet, 1, head, tail, t->size, 0xff000000u | (uint32_t)(r * fade) << 16 | (uint32_t)(g * fade) << 8 | (uint32_t)(b * fade));
    }
}

static void update_tracers(float dt) {
    for (int i = 0; i < MAX_TRACERS; i++) if (tracers[i].life > 0.0f) {
        tracers[i].age += dt;
        if (tracers[i].age >= tracers[i].life) tracers[i].life = 0.0f;
    }
}

/* ---- Attachment emitters (CE fidelity plan B1; src/fx.h, tools/assets/export_attachments.py, docs/CAMPAIGN_PRESENTATION.md) ----
 * OpenCE objects.c attachments_new makes one particle system per pctl attachment and one looping effect per effe attachment of every object
 * (particle_systems.c :441-517, effects.c :951-1016); here one fx_emitter_t per bsp/<name>.att instance on its owner placement (matched by
 * model tag and .pl position, as dyn_bind), plus one per created gameplay vehicle and vehicle template. att_update runs the nearest
 * visible ones of the PARTICLES tier each frame; draw_fx draws their particles.
 * CONFIRMED: an emitter's function (attachment primary scale: objects.c object_get_function_value) gates it (pctl: the active bit,
 * particle_systems.c :1096-1106; effe: effect_stop / restart, effects.c :2209-2262); an absent (not yet created) or hidden object emits nothing.
 * DREAMCAST ADAPTATION: OpenCE runs every system in the map and every effect in a visible cluster (scenario_location_potentially_visible_local);
 * the port runs at most att_cap_by_tier emitters, the nearest in a visible cluster within att_reach_by_tier, and freezes the timers of
 * the rest (an emitter off screen keeps its state until it is picked again). PARTICLES also scales creation rates and counts. */
static fx_emitters_t att_set;
static uint8_t *att_blob;
static fx_emitter_t *att_em;            /* [0, insts): one per instance def (a vehicle template's own row stays unused); then VEHICLE_MAX per template */
static int16_t *att_owner;              /* per static emitter: its placement, -1 unbound (no such placement: a cutscene-only row, a skipped kind) */
static int16_t *att_cluster;            /* per emitter: the cluster of its first marker, -1 outside */
static uint16_t *att_template;          /* per vehicle template: its instance def */
static uint8_t *att_running;            /* per emitter: started (fx_emitter_start) and its owner exists */
static objfunc_state_t *att_fn;         /* per emitter: its owner's object functions */
static uint32_t att_insts, att_templates, att_count;
static int att_tier = 1;                /* PARTICLES index (video_apply_options) */
static const uint8_t att_cap_by_tier[4] = { 4, 8, 16, 255 };          /* emitters run at once: Performance, Balanced, Fidelity, Xtreme (all visible) */
static const float att_rate_by_tier[4] = { 0.5f, 0.75f, 1.0f, 1.0f };   /* creation rate / count scale (Xtreme and Fidelity: the tag's) */
static const float att_reach_by_tier[4] = { 15.0f, 25.0f, 40.0f, 0.0f };   /* wu; 0: the far clip */
#define ATT_PICK_MAX 32

static void att_free(void) {
    if (fx_pool.emitters == &att_set) fx_emitters_bind(&fx_pool, NULL);   /* their particles die with the tables */
    free(att_blob); free(att_em); free(att_owner); free(att_cluster); free(att_template); free(att_running); free(att_fn);
    att_blob = NULL; att_em = NULL; att_owner = NULL; att_cluster = NULL; att_template = NULL; att_running = NULL; att_fn = NULL;
    memset(&att_set, 0, sizeof(att_set));
    att_insts = att_templates = att_count = 0;
}

static void att_load(const char *name) {
    att_free();
    char path[160];
    snprintf(path, sizeof(path), "%s/bsp/%s.att", map_root(), name);
    FILE *f = fopen(path, "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size > 0 && size < (1 << 20) && (att_blob = malloc((size_t)size)) && fread(att_blob, 1, (size_t)size, f) == (size_t)size) {
        int err = fx_emitters_parse(&att_set, att_blob, (uint32_t)size);
        if (err < 0) { printf("ATT %s: bad file (%d), no emitters\n", path, err); free(att_blob); att_blob = NULL; memset(&att_set, 0, sizeof(att_set)); }
    } else { free(att_blob); att_blob = NULL; }
    fclose(f);
}

/* the placement's device inputs (devices.c device_export_function_values :273-350), as dyn_frame_update */
static float att_incoming(const placement_t *pl, const fx_inst_def_t *d, int k) {
    if (!d->in_mode[k]) return d->in_const[k];
    if (!campaign_mode || cinema_mode || pl->device < 0 || pl->device >= DEVICE_NAMES) return 0.0f;
    const device_t *dev = &devices.dev[pl->device];
    float locked = dev->power == 0.0f ? 1.0f : 0.0f;
    if (dev->position_group >= 0 && (unsigned)dev->position_group < devices.group_count) {
        const device_group_t *g = &devices.groups[dev->position_group];
        if (dev->mflags & 3u) locked = 1.0f;
        if ((g->flags & DEVICE_GROUP_ONCE) && (g->flags & DEVICE_GROUP_CHANGED)) locked = 1.0f;
        if (dev->position == 1.0f) locked = 0.0f;
    }
    objfunc_device_t din = { dev->power, dev->power_velocity, dev->position, dev->position_velocity, dev->v_pow, dev->v_pos,
                             (float)dev->delay_ticks, dev->delay_max, locked };
    return objfunc_device_input(d->in_mode[k], &din);
}

static void att_first_point(const fx_emitter_t *em, const fx_inst_def_t *d, float out[3]) {
    const fx_loc_t *loc = &att_set.locs[d->loc_first];
    const float *q = loc->point_count ? att_set.points[loc->point_first].pos : (const float[3]){ 0.0f, 0.0f, 0.0f };
    for (int k = 0; k < 3; k++)
        out[k] = em->pos[k] + em->r[3 * k] * q[0] + em->r[3 * k + 1] * q[1] + em->r[3 * k + 2] * q[2];
}

static void att_bind(void) {
    const uint32_t n = att_set.count[FX_ATT_INSTS];
    if (!n) return;
    att_templates = 0;
    for (uint32_t i = 0; i < n; i++) att_templates += att_set.insts[i].owner_kind == 1;
    att_insts = n;
    att_count = n + att_templates * VEHICLE_MAX;
    att_em = calloc(att_count, sizeof(*att_em));
    att_owner = malloc(att_count * sizeof(*att_owner));
    att_cluster = malloc(att_count * sizeof(*att_cluster));
    att_running = calloc(att_count, 1);
    att_fn = calloc(att_count, sizeof(*att_fn));
    att_template = malloc((att_templates ? att_templates : 1) * sizeof(*att_template));
    if (!att_em || !att_owner || !att_cluster || !att_running || !att_fn || !att_template) { att_free(); return; }
    att_set.emitter = att_em;
    att_set.emitter_count = att_count;
    uint32_t t = 0, bound = 0;
    for (uint32_t i = 0; i < att_count; i++) { att_owner[i] = -1; att_cluster[i] = -1; att_em[i].def = (uint16_t)(i < n ? i : 0); }
    for (uint32_t i = 0; i < n; i++) {
        const fx_inst_def_t *d = &att_set.insts[i];
        if (d->owner_kind == 1) {
            att_template[t] = (uint16_t)i;
            for (unsigned s = 0; s < VEHICLE_MAX; s++) att_em[n + t * VEHICLE_MAX + s].def = (uint16_t)i;
            t++;
            continue;
        }
        for (uint32_t j = 0; j < placement_count; j++) {
            const placement_t *pl = &placements[j];
            float dx = pl->pos[0] - d->owner_pos[0], dy = pl->pos[1] - d->owner_pos[1], dz = pl->pos[2] - d->owner_pos[2];
            if (models[pl->model].tag != d->owner_model || dx * dx + dy * dy + dz * dz > 1e-4f) continue;
            fx_emitter_t *em = &att_em[i];
            att_owner[i] = (int16_t)j;
            memcpy(em->pos, pl->pos, sizeof(em->pos));
            memcpy(em->r, pl->r, sizeof(em->r));
            float at[3];
            att_first_point(em, d, at);
            att_cluster[i] = (int16_t)cluster_at(at);
            /* particles.c :959-985 light_particle: the lightmap under the point + 0.1 (HYPOTHESIS: the object light grid's ambient and two
             * distant colours stand for the lightmap texel; grey 0.5 when no floor is within 10 wu, as OpenCE's default) */
            objlight_lighting_t L;
            if (objlight_point(&light_grid, at, 0, &L))
                for (int k = 0; k < 3; k++) em->light[k] = shz_clampf(L.ambient[k] + L.light0_color[k] + L.light1_color[k] + 0.1f, 0.0f, 1.0f);
            else
                em->light[0] = em->light[1] = em->light[2] = 0.5f;
            bound++;
            break;
        }
    }
    for (uint32_t i = n; i < att_count; i++) att_em[i].light[0] = att_em[i].light[1] = att_em[i].light[2] = 1.0f;
    printf("ATT %lu emitters, %lu bound, %lu vehicle templates\n", (unsigned long)n - att_templates, (unsigned long)bound, (unsigned long)att_templates);
}

/* (Re)attach the tables to the pool (fx_init clears the link) and start every emitter afresh: effect_new_looping / particle_system_new_attached. */
static void att_restart(void) {
    fx_emitters_bind(&fx_pool, &att_set);
    memset(att_running, 0, att_count);
}

/* One update of emitter i: started afresh when its owner (re)appeared, its function evaluated, then fx.c. */
static void att_run(uint32_t i, float dt, float rate, uint32_t ticks) {
    fx_emitter_t *em = &att_em[i];
    const fx_inst_def_t *d = &att_set.insts[em->def];
    em->rate_scale = rate;
    if (!att_running[i]) {
        fx_emitter_start(&fx_pool, em, em->def);
        memset(&att_fn[i], 0, sizeof(att_fn[i]));
        att_running[i] = 1;
    }
    int active = 1;
    if (d->func_count && (d->function >= 0 || d->function_b >= 0)) {   /* objects.c object_compute_function_values, then the attachment's */
        objfunc_def_t defs[4];
        for (unsigned f = 0; f < d->func_count && f < 4; f++)
            objfunc_def_read(att_set.funcs + (size_t)(d->func_first + f) * OBJFUNC_RECORD_BYTES, &defs[f]);
        const placement_t *pl = i < att_insts && att_owner[i] >= 0 ? &placements[att_owner[i]] : NULL;
        float in[4];
        for (int q = 0; q < 4; q++) in[q] = pl ? att_incoming(pl, d, q) : d->in_const[q];
        /* abs index: the placement (the port has no datum index; the phase of a random function is a HYPOTHESIS, as dyn_frame_update) */
        objfunc_compute(defs, d->func_count, i < att_insts ? (uint32_t)att_owner[i] : i, ticks, in, &att_fn[i]);
        float v = 1.0f;
        if (d->function >= 0) { active = objfunc_value(&att_fn[i], d->function, &v); em->scale_a = v; }
        if (d->function_b >= 0) { objfunc_value(&att_fn[i], d->function_b, &v); em->scale_b = v; }
    }
    fx_emitter_update(&fx_pool, em, i, dt, active);
}

static void att_update(float dt) {
    if (!att_count || cinema_mode || !walk_mode) return;
    if (fx_pool.emitters != &att_set) att_restart();
    const int tier = att_tier < 0 ? 0 : att_tier > 3 ? 3 : att_tier;
    const unsigned cap = att_cap_by_tier[tier];
    const float reach = att_reach_by_tier[tier] > 0.0f ? att_reach_by_tier[tier] : FAR_Z;
    const uint32_t ticks = campaign_mode ? gameplay.tick : (uint32_t)(timer_ms_gettime64() * 30 / 1000);
    uint16_t pick[ATT_PICK_MAX];
    float pick_d[ATT_PICK_MAX];
    unsigned picked = 0, limit = cap < ATT_PICK_MAX ? cap : ATT_PICK_MAX;
    for (uint32_t i = 0; i < att_count; i++) {
        fx_emitter_t *em = &att_em[i];
        const fx_inst_def_t *d = &att_set.insts[em->def];
        int alive = 0;
        if (i < att_insts) {
            const int j = att_owner[i];
            alive = d->owner_kind == 0 && j >= 0 && !placements[j].hidden && !placements[j].absent;
        } else {
            const unsigned slot = (i - att_insts) % VEHICLE_MAX;
            const vehicle_t *v = &vehicles.v[slot];
            alive = vehicle_ready && v->created && v->type == d->vehicle_type;
            if (alive) {   /* the vehicle's pose (vehicle_node_pose: its origin and rotation), the marker at rest relative to it */
                vehicle_pose_t vp;
                vehicle_node_pose(&vehicle_defs, v, &vp);
                memcpy(em->pos, vp.origin, sizeof(em->pos));
                memcpy(em->r, vp.r, sizeof(em->r));
                float at[3];
                att_first_point(em, d, at);
                att_cluster[i] = (int16_t)cluster_at(at);
            }
        }
        if (!alive) { att_running[i] = 0; continue; }   /* gone: it starts afresh when the object exists again (attachments_new) */
        const int c = att_cluster[i];
        if (c < 0 || !(vis_bits[c >> 5] >> (c & 31) & 1u)) continue;
        float at[3];
        att_first_point(em, d, at);
        const float dx = at[0] - cam[0], dy = at[1] - cam[1], dz = at[2] - cam[2], d2 = dx * dx + dy * dy + dz * dz;
        if (d2 > reach * reach) continue;
        if (cap >= 255) {   /* Xtreme: every emitter in a visible cluster, as OpenCE */
            att_run(i, dt, att_rate_by_tier[tier], ticks);
            continue;
        }
        unsigned at_k = picked;   /* keep the nearest `limit` (insertion into a short sorted list) */
        while (at_k > 0 && pick_d[at_k - 1] > d2) at_k--;
        if (at_k >= limit) continue;
        unsigned last = picked < limit ? picked : limit - 1;
        for (unsigned k = last; k > at_k; k--) { pick[k] = pick[k - 1]; pick_d[k] = pick_d[k - 1]; }
        pick[at_k] = (uint16_t)i; pick_d[at_k] = d2;
        if (picked < limit) picked++;
    }
    for (unsigned k = 0; k < picked; k++)
        att_run(pick[k], dt, att_rate_by_tier[tier], ticks);
}

static void draw_fx(void) {
    if (!walk_mode || cinema_mode)
        return;
    for (int i = 0; i < FX_MAX && verts_left > 12; i++) {
        const fx_particle_t *p = &fx_pool.p[i];
        if (!p->live || (!p->tag && !fx_sheet_ready(p->sheet)))
            continue;
        float dx = p->pos[0] - cam[0], dy = p->pos[1] - cam[1], dz = p->pos[2] - cam[2];
        float vx = dx * right_axis[0] + dy * right_axis[1] + dz * right_axis[2];
        float vy = dx * up_axis[0] + dy * up_axis[1] + dz * up_axis[2];
        float vz = dx * fwd_axis[0] + dy * fwd_axis[1] + dz * fwd_axis[2];
        float s = fx_size(p);
        if (vz - s < near_z || vz > FAR_Z || fabsf(vx) > (vz + s) * frustum_x + s || fabsf(vy) > (vz + s) * frustum_y + s)
            continue;
        float fade = fx_fade(p);
        int add = (p->flags & FX_ADDITIVE) != 0;
        float inv = shz_invf_fsrra(vz);
        const pvr_poly_hdr_t *hdr;
        float uv[4];
        uint32_t argb;
        if (p->tag) {   /* data-driven sprite (attachment emitters, material effects): its own tag, rectangle and OpenCE colour */
            float cut = fx_particle_lod_cutoff(&fx_pool, p);   /* render_particles.c :321: drawn only while wider than `fade end size` pixels */
            if (cut > 0.0f && 2.0f * s * inv * focal * rscale <= cut)
                continue;
            if (!(hdr = fx_tag_header(p->tag, p->bitmap, add)))
                continue;
            memcpy(uv, p->uv, sizeof(uv));
            float r = shz_clampf(p->rgb[0], 0.0f, 1.0f), g = shz_clampf(p->rgb[1], 0.0f, 1.0f), b = shz_clampf(p->rgb[2], 0.0f, 1.0f);
            if (add)   /* render_sprite.c build_sprite: a non alpha blend sprite's alpha is the fade alone (its colour alpha is not used) */
                argb = 0xff000000u | ((uint32_t)(r * fade * 255.0f) << 16) | ((uint32_t)(g * fade * 255.0f) << 8) | (uint32_t)(b * fade * 255.0f);
            else
                argb = ((uint32_t)(shz_clampf(p->alpha * fade, 0.0f, 1.0f) * 255.0f) << 24) | ((uint32_t)(r * 255.0f) << 16) |
                       ((uint32_t)(g * 255.0f) << 8) | (uint32_t)(b * 255.0f);
        } else {
            hdr = &fx_hdr[p->sheet][add];
            if (add)   /* additive ignores alpha: fade the colour */
                argb = 0xff000000u | ((uint32_t)(p->rgb[0] * fade * 255.0f) << 16) | ((uint32_t)(p->rgb[1] * fade * 255.0f) << 8) |
                       (uint32_t)(p->rgb[2] * fade * 255.0f);
            else
                argb = ((uint32_t)(fade * 0.7f * 255.0f) << 24) | ((uint32_t)(p->rgb[0] * 255.0f) << 16) |
                       ((uint32_t)(p->rgb[1] * 255.0f) << 8) | (uint32_t)(p->rgb[2] * 255.0f);
            fx_sprite_uv(p->sheet, p->variant, uv);
        }
        shz_sincos_t spin=shz_sincosf(p->rot);
        float co=spin.cos*s,si=spin.sin*s;
        pvr_prim(hdr, sizeof(*hdr));
        for (int k = 0; k < 4; k++) {
            float cx = (k & 1) ? 1.0f : -1.0f, cy = (k & 2) ? -1.0f : 1.0f;   /* TL, TR, BL, BR */
            pvr_vertex_t v;
            v.flags = k == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            v.oargb = 0;
            v.argb = argb;
            v.x = 320.0f * rscale_x + (vx + cx * co - cy * si) * inv * focal * xsq * rscale_x;
            v.y = 240.0f * rscale - (vy + cx * si + cy * co) * inv * focal * rscale;
            v.z = inv;
            v.u = (k & 1) ? uv[2] : uv[0];
            v.v = (k & 2) ? uv[3] : uv[1];
            pvr_prim(&v, sizeof(v));
        }
        verts_left = verts_left > 4 ? verts_left - 4 : 0;
        frame_vertices += 4;
        frame_triangles += 2;
    }
}

/* OpenCE rasterizer_xbox_decals: a scorch sits on the hit plane. Dreamcast: one alpha-blend quad, pushed along the normal so it
 * wins the depth test (Xbox used a slope bias of 8). Same plasma-burn sheet for bullets (tiny) and blasts (scaled). */
#define DECAL_NEUTRAL 0.9375f   /* 0.5 / (8/15): the decal sheets' neutral grey (130 of 255) is nibble 8 of 15 in ARGB4444 */
static void draw_decals(void) {
    if (!walk_mode || cinema_mode || !fx_sheet_ready(FX_SHEET_DECAL))
        return;
    float uv[4];
    fx_sprite_uv(FX_SHEET_DECAL, 0, uv);
    int hdr_sent = 0;
    for (unsigned i = 0; i < FX_DECAL_MAX && verts_left > 12; i++) {
        const fx_decal_t *d = &fx_pool.d[i];
        if (!d->live)
            continue;
        float fade = fx_decal_fade(d);
        if (fade <= 0.0f)
            continue;
        float nx = d->n[0], ny = d->n[1], nz = d->n[2];
        float rx, ry, rz;
        if (fabsf(nz) < 0.9f) { rx = -ny; ry = nx; rz = 0.0f; }
        else { rx = 0.0f; ry = -nz; rz = ny; }
        float rl = shz_invf_fsrra(rx * rx + ry * ry + rz * rz);
        rx *= rl; ry *= rl; rz *= rl;
        float bx = ny * rz - nz * ry, by = nz * rx - nx * rz, bz = nx * ry - ny * rx;
        shz_sincos_t spin = shz_sincosf(d->rot);
        float tx = rx * spin.cos + bx * spin.sin, ty = ry * spin.cos + by * spin.sin, tz = rz * spin.cos + bz * spin.sin;
        float ux = bx * spin.cos - rx * spin.sin, uy = by * spin.cos - ry * spin.sin, uz = bz * spin.cos - rz * spin.sin;
        float s = d->radius, lift = 0.012f;
        float cx0 = d->pos[0] + nx * lift, cy0 = d->pos[1] + ny * lift, cz0 = d->pos[2] + nz * lift;
        /* Double multiply: the framebuffer becomes 2 * texel * framebuffer, so the black spot darkens what it hits and the sheet's grey
         * (4-bit 8/15 in the pak: DECAL_NEUTRAL scales it to exactly 0.5, no lighter box) changes nothing; the texel's own alpha is not used, so
         * there is no keyed or blended rectangle. The fade is OpenCE's decay toward neutral: base colour = fade * neutral, offset colour =
         * (1 - fade) * 0.5, giving lerp(0.5, texel, fade) (decals.c decal_update intensity). */
        uint32_t base = (uint32_t)(fade * DECAL_NEUTRAL * 255.0f + 0.5f), off = (uint32_t)((1.0f - fade) * 127.5f + 0.5f);
        uint32_t argb = 0xff000000u | base << 16 | base << 8 | base;
        uint32_t oargb = off << 16 | off << 8 | off;
        float vx[4], vy[4], vz[4];
        int visible = 0;
        for (int k = 0; k < 4; k++) {
            float sx = (k & 1) ? s : -s, sy = (k & 2) ? -s : s;
            float wp[3] = { cx0 + tx * sx + ux * sy, cy0 + ty * sx + uy * sy, cz0 + tz * sx + uz * sy };
            float camv[3];
            to_camera(wp, camv);
            vx[k] = camv[0]; vy[k] = camv[1]; vz[k] = camv[2];
            if (vz[k] > near_z && vz[k] < FAR_Z)
                visible = 1;
        }
        if (!visible)
            continue;
        if (!hdr_sent) {
            pvr_prim(&fx_hdr[FX_SHEET_DECAL][0], sizeof(fx_hdr[0][0]));
            hdr_sent = 1;
        }
        for (int k = 0; k < 4; k++) {
            if (vz[k] < near_z)
                vz[k] = near_z;
            float inv = shz_invf_fsrra(vz[k]);
            pvr_vertex_t v;
            v.flags = k == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            v.oargb = oargb;
            v.argb = argb;
            v.x = 320.0f * rscale_x + vx[k] * inv * focal * xsq * rscale_x;
            v.y = 240.0f * rscale - vy[k] * inv * focal * rscale;
            v.z = inv;
            v.u = (k & 1) ? uv[2] : uv[0];
            v.v = (k & 2) ? uv[3] : uv[1];
            pvr_prim(&v, sizeof(v));
        }
        verts_left = verts_left > 4 ? verts_left - 4 : 0;
        frame_vertices += 4;
        frame_triangles += 2;
    }
}

/* ---- object shadows (shadow.h: OpenCE trace and the Dreamcast quad) ----
 * One 32 x 32 RGB565 soft disc (2 KB of VRAM), made here; one header: translucent list, src ZERO / dst "inverse other colour" so the PVR
 * computes dst x (1 - texel x vertex colour), OpenCE's SRCBLEND ZERO / DESTBLEND INVSRCCOLOR (rasterizer_xbox_shadows.c). */
static pvr_ptr_t shadow_tex;
static pvr_poly_hdr_t shadow_hdr;
static uint8_t shadow_tex_state;   /* 0 untried, 1 ready, 2 no VRAM */
/* level_pvr_start / menu_pvr_start re-initialise the PVR, which takes the texture memory with it: the disc is made again on next use. */
static void shadow_tex_forget(void) { shadow_tex = NULL; shadow_tex_state = 0; }
static pvr_ptr_t sun_tex;
static pvr_poly_hdr_t sun_hdr;
static uint8_t sun_tex_state;
static void sun_tex_forget(void) { sun_tex = NULL; sun_tex_state = 0; }
static int sun_tex_ready(void) {
    if (sun_tex_state == 0) {
        static uint16_t texels[SUN_GLOW_TEX * SUN_GLOW_TEX] __attribute__((aligned(32)));
        sun_tex_state = 2;
        sun_glow_texture(texels, SUN_GLOW_TEX);
        sun_tex = pvr_mem_malloc(sizeof(texels));
        if (sun_tex) {
            pvr_txr_load(texels, sun_tex, sizeof(texels));
            pvr_poly_cxt_t c;
            pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED,
                             SUN_GLOW_TEX, SUN_GLOW_TEX, sun_tex, PVR_FILTER_BILINEAR);
            c.gen.culling = PVR_CULLING_NONE;
            c.gen.fog_type = PVR_FOG_DISABLE;
            c.depth.write = PVR_DEPTHWRITE_DISABLE;
            c.depth.comparison = PVR_DEPTHCMP_GEQUAL;
            c.blend.src = PVR_BLEND_SRCALPHA;
            c.blend.dst = PVR_BLEND_ONE;
            c.txr.env = PVR_TXRENV_MODULATEALPHA;
            c.txr.uv_clamp = PVR_UVCLAMP_UV;
            pvr_poly_compile(&sun_hdr, &c);
            sun_tex_state = 1;
        }
    }
    return sun_tex_state == 1;
}
static int shadow_tex_ready(void) {
    if (shadow_tex_state == 0) {
        static uint16_t texels[SHADOW_TEXTURE * SHADOW_TEXTURE] __attribute__((aligned(32)));
        shadow_tex_state = 2;
        shadow_disc_texture(texels, SHADOW_TEXTURE);
        shadow_tex = pvr_mem_malloc(sizeof(texels));
        if (shadow_tex) {
            pvr_txr_load(texels, shadow_tex, sizeof(texels));
            pvr_poly_cxt_t c;
            pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, SHADOW_TEXTURE, SHADOW_TEXTURE, shadow_tex,
                             PVR_FILTER_BILINEAR);
            c.gen.culling = PVR_CULLING_NONE;
            c.depth.write = PVR_DEPTHWRITE_DISABLE;
            c.blend.src = PVR_BLEND_ZERO;
            c.blend.dst = PVR_BLEND_INVDESTCOLOR;   /* in the destination slot: 1 - the source colour */
            c.txr.env = PVR_TXRENV_MODULATE;
            c.txr.uv_clamp = PVR_UVCLAMP_UV;
            pvr_poly_compile(&shadow_hdr, &c);
            shadow_tex_state = 1;
        }
    }
    return shadow_tex_state == 1;
}

static const placement_light_t *shadow_prepare(const shadow_queue_t *q, shadow_caster_t *out, const objlight_lighting_t **Lout, float *intensity_out);
/* The queued casters' shadows (shadow_enqueue), on the translucent list with the decals. Each: its lighting, intensity and BSP ray (shadow_prepare),
 * the footprint projected on the plane hit (shadow_quad). In gameplay and cutscenes (OpenCE renders shadows in both). No light grid (a map without
 * bsp/<name>.dcl): no shadows, the grid is where the light comes from. A caster draw_shadow_volumes drew as a volume gets no disc. */
static void draw_shadows(void) {
    uint32_t count = shadow_count;
    shadow_count = 0;
    if (!count || !shadow_cap || !light_grid.layer_count || !placement_light || !shadow_tex_ready())
        return;
    int hdr_sent = 0;
    for (uint32_t i = 0; i < count && verts_left > 12; i++) {
        const shadow_queue_t *q = &shadow_queue[i];
        if (q->volume == 1) continue;   /* draw_shadow_volumes drew it as a caster prism */
        shadow_caster_t sc;
        const objlight_lighting_t *L;
        float intensity;
        const placement_light_t *P = shadow_prepare(q, &sc, &L, &intensity);
        if (!P) continue;
        if (q->volume == 2) {   /* a volume hero keeps a wider, fainter blob under the hard limbs: a soft rim on the floor (user 2026-10-21) */
            for (int a = 0; a < 3; a++) { sc.axis_x[a] *= HERO_BLOB_SCALE; sc.axis_y[a] *= HERO_BLOB_SCALE; }
            intensity *= HERO_BLOB_INTENSITY;
        }
        float quad[4][3];
        float fade = shadow_quad(&sc, P->hit, P->normal, P->fraction, quad);
        if (fade <= 0.0f) continue;
        uint32_t argb = shadow_argb(L->shadow_color, intensity * fade);
        float vx[4], vy[4], vz[4];
        int visible = 0;
        for (int k = 0; k < 4; k++) {
            float camv[3];
            to_camera(quad[k], camv);
            vx[k] = camv[0]; vy[k] = camv[1]; vz[k] = camv[2];
            if (vz[k] > near_z && vz[k] < FAR_Z) visible = 1;
        }
        if (!visible) continue;
        if (!hdr_sent) {
            pvr_prim(&shadow_hdr, sizeof(shadow_hdr));
            hdr_sent = 1;
        }
        for (int k = 0; k < 4; k++) {   /* TL, TR, BL, BR, as the decals */
            if (vz[k] < near_z) vz[k] = near_z;
            float inv = shz_invf_fsrra(vz[k]);
            pvr_vertex_t v;
            v.flags = k == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            v.oargb = 0;
            v.argb = argb;
            v.x = 320.0f * rscale_x + vx[k] * inv * focal * xsq * rscale_x;
            v.y = 240.0f * rscale - vy[k] * inv * focal * rscale;
            v.z = inv;
            v.u = (k & 1) ? 1.0f : 0.0f;
            v.v = (k & 2) ? 1.0f : 0.0f;
            ta_vertex(&v);
        }
        verts_left = verts_left > 4 ? verts_left - 4 : 0;
        frame_vertices += 4;
        frame_triangles += 2;
    }
}

/* One queued caster (shadow_enqueue): its lighting (placement_lighting: shadow vector and colour), OpenCE's intensity (shadow_intensity), the
 * caster (footprint, centre, direction) and its BSP ray along the vector (coll_trace_vision: the level's solid hull, OpenCE's only receiver; kept
 * while the object and the vector stay put). The disc (draw_shadows) and the volumes (draw_shadow_volumes) share it. NULL: no shadow (no light,
 * faded out, or the ray hit nothing). */
static const placement_light_t *shadow_prepare(const shadow_queue_t *q, shadow_caster_t *out, const objlight_lighting_t **Lout, float *intensity_out) {
    {
        if (q->placement >= placement_count) return NULL;
        const placement_t *pl = &placements[q->placement];
        const model_t *m = &models[pl->model];
        const objlight_lighting_t *L = placement_lighting(q->placement, m, pl);
        if (!L) return NULL;
        float intensity = shadow_intensity(q->diameter, L->shadow_color, 0.0f);   /* the port has no active camouflage */
        if (pl->corpse) intensity *= corpse_fade_alpha(&corpse_pool.c[pl->corpse - 1]);   /* a fading body takes its shadow with it */
        if (intensity <= 0.004f) return NULL;
        shadow_caster_t sc;
        const float *r = pl->r, s = pl->scale;
        const float lc[3] = { 0.5f * (m->lo[0] + m->hi[0]) * s, 0.5f * (m->lo[1] + m->hi[1]) * s, 0.5f * (m->lo[2] + m->hi[2]) * s };
        const float hx = 0.5f * (m->hi[0] - m->lo[0]) * s, hy = 0.5f * (m->hi[1] - m->lo[1]) * s;
        shz_vec3_t diag = shz_vec3_init(m->hi[0] - m->lo[0], m->hi[1] - m->lo[1], m->hi[2] - m->lo[2]);
        sc.radius = 0.5f * shz_sqrtf(shz_vec3_dot(diag, diag)) * s;
        /* Every caster, vehicles included (user ruling 2026-10-21, after the boot: "they should all be flat circular bloby things"), casts a ROUND
         * shadow on world axes, radius the geometric mean of its box's half extents (the bind pose box is wide across the arms, so the larger extent
         * alone gave the oval). Direction: straight down (the user's ruling 2026-10-21, a departure from OpenCE's shadow vector which leans up to 45
         * degrees from the room's light, object_lights.c:2354-2368), or that vector with OBJECT SHADOWS 16 CAST / 8 VOLUME / 16 VOLUME. */
        const int round = 1;
        const float rho = round ? shz_sqrtf(hx * hy) : 0.0f;
        for (int a = 0; a < 3; a++) {
            sc.centre[a] = pl->pos[a] + r[3 * a] * lc[0] + r[3 * a + 1] * lc[1] + r[3 * a + 2] * lc[2];
            sc.axis_x[a] = round ? (a == 0 ? rho : 0.0f) : r[3 * a] * hx;
            sc.axis_y[a] = round ? (a == 1 ? rho : 0.0f) : r[3 * a + 1] * hy;
            sc.dir[a] = shadow_cast ? L->shadow_dir[a] : (a == 2 ? -1.0f : 0.0f);
        }
        if (!(sc.radius > 0.01f)) return NULL;
        placement_light_t *P = &placement_light[q->placement];
        shz_vec3_t dc = shz_vec3_sub(shz_vec3_init(sc.centre[0], sc.centre[1], sc.centre[2]), shz_vec3_init(P->ray_centre[0], P->ray_centre[1], P->ray_centre[2]));
        shz_vec3_t dd = shz_vec3_sub(shz_vec3_init(sc.dir[0], sc.dir[1], sc.dir[2]), shz_vec3_init(P->ray_dir[0], P->ray_dir[1], P->ray_dir[2]));
        if (!P->ray_valid || shz_vec3_dot(dc, dc) > 1e-4f || shz_vec3_dot(dd, dd) > 1e-4f) {   /* moved 1 cm or the vector turned: trace again */
            float end[3];
            shadow_ray(&sc, end);
            coll_trace_t t;
            P->ray_hit = (uint8_t)(coll_trace_vision(sc.centre, end, &t) && t.fraction < 1.0f);
            if (P->ray_hit) {
                P->fraction = t.fraction;
                for (int a = 0; a < 3; a++) {
                    P->hit[a] = sc.centre[a] + (end[a] - sc.centre[a]) * t.fraction;
                    P->normal[a] = t.normal[a];
                }
            }
            memcpy(P->ray_centre, sc.centre, sizeof(sc.centre));
            memcpy(P->ray_dir, sc.dir, sizeof(sc.dir));
            P->ray_valid = 1;
        }
        if (!P->ray_hit) return NULL;
        *out = sc;
        *Lout = L;
        *intensity_out = intensity;
        return P;
    }
}

/* ---- shadow volumes (shadow_volume.h; CE fidelity plan Phase H: items 6 VOLUME, 7a hero limbs, 7b hero self-shadow) ----
 * Between the opaque and the translucent list, on the opaque modifier list (KOS PVR_LIST_OP_MOD, opened by level_pvr_start for OBJECT SHADOWS
 * 16 CAST / 16 VOLUME). Each volume: an "other polygon" header, its triangles but the last (64 B each), an "inclusion, last polygon" header, the
 * last triangle (examples/dreamcast/pvr/cheap_shadow). The opaque BSP (draw_list) and the heroes' opaque parts (draw_models) carry the cheap
 * shadow bit (prim_mod_cmd): every such pixel inside a volume is multiplied by ONE factor (pvr_set_shadow_scale, once a frame), OpenCE's shadow
 * colour and intensity of the nearest caster drawn (sv_shadow_scale), stepped so it never pops. The triangles are charged to the translucent
 * list's vertex budget (mod_vertex_charge). Caps: SV_FRAME_TRIS modifier triangles a frame (Dreamcast TA buffer: the two lists already take
 * ~1.92 of its 2 MiB). */
#define SV_FRAME_TRIS 1536u
static float sv_scale = 1.0f;
static uint32_t sv_frame_volumes, sv_frame_tris, sv_frame_heroes;   /* VERBOSE GPU row "VOL" */
static pvr_mod_hdr_t sv_hdr_other, sv_hdr_last;
static uint8_t sv_hdr_ready;

/* A world direction in view space (the rotation of to_camera). */
static void dir_to_camera(const float d[3], float out[3]) {
    out[0] = d[0] * right_axis[0] + d[1] * right_axis[1] + d[2] * right_axis[2];
    out[1] = d[0] * up_axis[0] + d[1] * up_axis[1] + d[2] * up_axis[2];
    out[2] = d[0] * fwd_axis[0] + d[1] * fwd_axis[1] + d[2] * fwd_axis[2];
}

/* One view space volume: off-screen (every corner beyond one side plane or the far plane) is skipped; the rest is near clipped with its cover
 * (sv_clip_near), projected as the vertices are (scr_*), and sent. 1: sent. */
static int sv_send(const sv_mesh_t *m, int *list_open, uint32_t *tris_left) {
    static float tris[SV_CLIP_MAX_TRIS][3][3];
    unsigned out = 63u;
    for (unsigned i = 0; i < m->nv; i++) {
        const float x = m->v[i][0], y = m->v[i][1], z = m->v[i][2];
        out &= (unsigned)((z < near_z) | ((z > frame_far_z) << 1) | ((x + frustum_x * z < 0.0f) << 2) | ((frustum_x * z - x < 0.0f) << 3) |
                          ((y + frustum_y * z < 0.0f) << 4) | ((frustum_y * z - y < 0.0f) << 5));
    }
    if (out || !m->nt) return 0;
    const int n = sv_clip_near(m, near_z, tris);
    if (n < 4 || (uint32_t)n > *tris_left) return 0;
    if (!*list_open) {
        pvr_list_begin(PVR_LIST_OP_MOD);
        *list_open = 1;
    }
    for (int t = 0; t < n; t++) {
        if (t == 0) pvr_prim(&sv_hdr_other, sizeof(sv_hdr_other));
        if (t == n - 1) pvr_prim(&sv_hdr_last, sizeof(sv_hdr_last));
        pvr_modifier_vol_t v;
        float s[3][3];
        for (int k = 0; k < 3; k++) {
            const float inv = shz_invf(tris[t][k][2]);
            s[k][0] = scr_cx + tris[t][k][0] * inv * scr_sx;
            s[k][1] = scr_cy - tris[t][k][1] * inv * scr_sy;
            s[k][2] = inv;
        }
        v.flags = PVR_CMD_VERTEX_EOL;
        v.ax = s[0][0]; v.ay = s[0][1]; v.az = s[0][2];
        v.bx = s[1][0]; v.by = s[1][1]; v.bz = s[1][2];
        v.cx = s[2][0]; v.cy = s[2][1]; v.cz = s[2][2];
        v.d1 = v.d2 = v.d3 = v.d4 = v.d5 = v.d6 = 0;
        pvr_prim(&v, sizeof(v));
    }
    *tris_left -= (uint32_t)n;
    sv_frame_tris += (uint32_t)n;
    sv_frame_volumes++;
    return 1;
}

static void draw_shadow_volumes(void) {
    mod_vertex_charge = 0;
    sv_frame_volumes = sv_frame_tris = sv_frame_heroes = 0;
    if (!shadow_mod_cmd) return;   /* no modifier list, or OBJECT SHADOWS below 16 CAST: KOS closes the list with a blank header (pvr_scene_finish) */
    if (!sv_hdr_ready) {
        pvr_mod_compile(&sv_hdr_other, PVR_LIST_OP_MOD, PVR_MODIFIER_OTHER_POLY, PVR_CULLING_NONE);
        pvr_mod_compile(&sv_hdr_last, PVR_LIST_OP_MOD, PVR_MODIFIER_INCLUDE_LAST_POLY, PVR_CULLING_NONE);
        sv_hdr_ready = 1;
    }
    uint32_t tris_left = SV_FRAME_TRIS;
    int list_open = 0, have_target = 0;
    float target = sv_scale;
    const int ready = shadow_cap && light_grid.layer_count && placement_light;
    for (uint32_t i = 0; ready && i < shadow_count; i++) {
        shadow_queue_t *q = &shadow_queue[i];
        q->volume = 0;
        const shadow_hero_t *h = NULL;
        for (uint32_t j = 0; j < shadow_hero_count && !h; j++)
            if (shadow_heroes[j].placement == q->placement) h = &shadow_heroes[j];
        if (!h && shadow_volume_mode < 2) continue;   /* 4 / 8 VOLUME: the others keep the round shadow; 16 VOLUME: a ROUND caster prism (user 2026-10-21) */
        shadow_caster_t sc;
        const objlight_lighting_t *L;
        float intensity;
        const placement_light_t *P = shadow_prepare(q, &sc, &L, &intensity);
        if (!P) { q->volume = h != NULL; continue; }   /* faded out / nothing below: a hero gets no disc either */
        sv_mesh_t mesh;
        int drew = 0;
        float fade = 0.0f;
        if (h) {   /* item 7a: a prism per limb, in view space (the spheres are), down to the plane the caster's ray hit */
            const float reach = SHADOW_REACH * sc.radius;
            float dir[3], point[3], normal[3];
            static const float straight_down[3] = { 0.0f, 0.0f, -1.0f };
            dir_to_camera(h->down ? straight_down : sc.dir, dir);   /* 4 / 8 VOLUME: straight down, onto the hero's own body (user 2026-10-21) */
            to_camera(P->hit, point);
            dir_to_camera(P->normal, normal);
            for (unsigned n = 0; n < h->count; n++)
                if (sv_limb(&mesh, h->c[n], h->r[n], dir, point, normal, reach))
                    drew |= sv_send(&mesh, &list_open, &tris_left);
            fade = shz_saturatef((reach - P->fraction * reach) / ((SHADOW_REACH - SHADOW_FULL) * sc.radius));
            sv_frame_heroes += drew != 0;
            q->volume = drew ? 2 : 0;   /* 2: draw_shadows adds the soft blob under the limbs; 0 (past the frame's triangle budget): the plain round shadow */
        } else {   /* item 6: the caster prism along the shadow vector */
            fade = sv_caster(&mesh, &sc, P->hit, P->normal, P->fraction);
            if (fade > 0.0f) {
                for (unsigned v = 0; v < mesh.nv; v++) {
                    float w[3] = { mesh.v[v][0], mesh.v[v][1], mesh.v[v][2] };
                    to_camera(w, mesh.v[v]);
                }
                drew = sv_send(&mesh, &list_open, &tris_left);
            }
            q->volume = drew != 0;   /* 16 VOLUME: a prism that did not draw (budget, a vehicle's footprint) falls back to the round shadow; a grazed wall
                                      * or a far floor gives the disc no quad either (shadow_quad) */
        }
        if (drew && !have_target) {   /* the nearest caster drawn sets the one global factor */
            target = sv_shadow_scale(L->shadow_color, intensity * fade);
            have_target = 1;
        }
    }
    sv_scale = sv_scale_step(sv_scale, target);
    pvr_set_shadow_scale(true, sv_scale);
    if (list_open) pvr_list_finish();
    mod_vertex_charge = sv_vertex_units(sv_frame_tris, sv_frame_volumes);
}

#if DETAIL_PASS
/* chunk_order index where the opaque world pass ran out of vertex budget (that chunk may be cut short, those after it were
 * not drawn): draw_detail stops there, or its GEQUAL no-z-write layer would land on what lies behind the missing surface. */
static uint32_t op_world_end;

/* Object detail (DCMD v2), ahead of the BSP's within MODEL_DETAIL_VERTEX_BUDGET: each queued placement's bind-pose draw_ctx again
 * and draw_regions in detail mode, so the region permutation, LOD, parts, cull and clip are the opaque pass's. heroes: the Chief's
 * entries only (draw_hero_detail, posed from their copied skin), else every other entry. */
static void draw_model_detail(int heroes) {
    uint32_t sub = verts_left > MODEL_DETAIL_VERTEX_BUDGET + 6 ? MODEL_DETAIL_VERTEX_BUDGET + 6 : verts_left;
    uint32_t rest = verts_left - sub;
    verts_left = sub;
    for (uint32_t k = 0; k < model_detail_count && verts_left > 6; k++) {
        const model_detail_queue_t *q = &model_detail_queue[k];
        if (q->placement >= placement_count) continue;
        const placement_t *pl = &placements[q->placement];
        const model_t *m = &models[pl->model];
        if (!m->chief != !heroes) continue;
        model_detail_near_sq = q->near_sq;
        build_ctx(m, pl, q->skin ? model_detail_skin[q->skin - 1] : NULL, NULL);   /* the detail layer has no lighting (the base pass has it) */
        draw_tier = q->tier;   /* the geometry the opaque pass drew */
        draw_regions(m, q->lod, 0, pl->variant);
        draw_tier = hero_tier;
    }
    verts_left += rest;
}

/* The Chief's detail (ARMOUR DETAIL): the first person hands again from this frame's fp_skin_arms at the rig's own near plane, then the
 * queued Chief bodies. Same draw_ctx as their opaque pass, so the same z. */
static void draw_hero_detail(void) {
    if (fp_arms_detail && armsmodel && armsmodel->detail) {
        placement_t pl;
        viewmodel_place(&pl);
        near_z = VM_NEAR;
        model_detail_near_sq = 0.0f;
        build_ctx(armsmodel, &pl, fp_skin_arms, NULL);
        draw_regions(armsmodel, 0, 0, 0);
        near_z = world_near_z;
    }
    draw_model_detail(1);
}

/* Detail layers over the opaque world (kind 0 only: alpha-tested and blended surfaces get none in this phase), nearest chunks
 * first, in the TR list. Each real detail or native PVR bump layer stops at its own VIDEO MORE range (0 = off) with the layer faded to neutral by then
 * (detail_fade.h), and per layer at the converter's far distance (past it the PVR samples the grey mips: 2 x grey x dst = dst). Spends at most DETAIL_VERTEX_BUDGET and never the last DETAIL_RESERVE vertices of the list, so
 * it can never be what drops geometry (it does not count as a list-full hit). Object detail (draw_model_detail) goes first, inside
 * that budget. */
/* Source normals remain in the SR texture. One camera-side light per UV chunk is
 * the bounded Dreamcast adaptation (not Xbox bumped-cube reflection). Cache the
 * first non-degenerate triangle's frame, including mirrored UV handedness. */
static int bump_setup(const bsp_chunk *c) {
    if (!bump_basis) bump_basis = calloc(counts[2], sizeof(*bump_basis));
    if (!bump_basis) return 0;
    bump_basis_t *f = &bump_basis[c - chunks];
    if (!f->state) {
        f->state = -1;
        const uint16_t *ix = indices + c->first_index;
        const bsp_vertex *v = vertices + c->first_vertex;
        for (uint32_t p = 0; p < c->index_count && f->state < 0;) {
            uint32_t n = bsp_strips ? ix[p++] : 3;
            if (n > c->index_count - p) break;
            for (uint32_t k = 0; k + 2 < n; k++) {
                unsigned ia = ix[p+k], ib = ix[p+k+1], ic = ix[p+k+2];
                if (k & 1) { unsigned swap = ia; ia = ib; ib = swap; }
                if (ia >= c->vertex_count || ib >= c->vertex_count || ic >= c->vertex_count) continue;
                const bsp_vertex *a = v+ia, *b = v+ib, *d = v+ic;
                shz_vec3_t e1 = shz_vec3_sub(shz_vec3_init(b->x,b->y,b->z), shz_vec3_init(a->x,a->y,a->z));
                shz_vec3_t e2 = shz_vec3_sub(shz_vec3_init(d->x,d->y,d->z), shz_vec3_init(a->x,a->y,a->z));
                float u1=b->u-a->u, v1=b->v-a->v, u2=d->u-a->u, v2=d->v-a->v;
                float det=u1*v2-u2*v1;
                shz_vec3_t normal=shz_vec3_cross(e1,e2);
                if (shz_fabsf(det)<1e-8f || shz_vec3_magnitude_sqr(normal)<1e-12f) continue;
                float inv=shz_invf(det);
                f->normal=shz_vec3_normalize(normal);
                f->tangent=shz_vec3_normalize(shz_vec3_scale(shz_vec3_sub(shz_vec3_scale(e1,v2),shz_vec3_scale(e2,v1)),inv));
                f->bitangent=shz_vec3_scale(shz_vec3_cross(f->normal,f->tangent),det<0.0f?-1.0f:1.0f);
                f->state=1;
                break;
            }
            p += n;
        }
    }
    if (f->state < 0) return 0;
    shz_vec3_t centre=shz_vec3_scale(shz_vec3_add(shz_vec3_init(c->lo[0],c->lo[1],c->lo[2]),shz_vec3_init(c->hi[0],c->hi[1],c->hi[2])),0.5f);
    shz_vec3_t light=shz_vec3_normalize_safe(shz_vec3_sub(shz_vec3_init(cam[0],cam[1],cam[2]),centre));
    float x=shz_vec3_dot(light,f->tangent), y=shz_vec3_dot(light,f->bitangent);
    float z=shz_saturatef(shz_vec3_dot(light,f->normal));
    float planar=x*x+y*y;
    float q=planar>1e-12f ? shz_atan2f(y,x) : 0.0f;
    if (q<0.0f) q+=6.28318530718f;
    /* Flat texel stays at unity: K1+K2=255. Slopes facing away darken;
     * slopes facing the light saturate at white. No baked directional shading. */
    unsigned k2=(unsigned)(0.65f*255.0f*z);
    unsigned k3=(unsigned)(0.65f*255.0f*shz_saturatef(shz_sqrtf(planar)));
    bump_parameters=((255u-k2)<<24)|(k2<<16)|(k3<<8)|(unsigned)(q*(255.0f/6.28318530718f));
    return 1;
}

static void draw_detail(void) {
    if ((!material_detail_texture && !model_detail_count && !fp_arms_detail) || verts_left <= DETAIL_RESERVE + 6)
        return;
    detail_mode = 1;
    draw_alpha = 255;
    draw_kind = 0;
    if (fp_arms_detail || model_detail_count) {   /* the Chief first, in its own HERO_DETAIL_VERTEX_BUDGET share, at any DETAIL DISTANCE */
        /* No runtime fade (OpenCE has none): the layer's mips turn grey as on Xbox (convert_bitmaps.detail_fade), far_sq cuts where they are */
        detail_fade_p = (detail_fade_t){ 0.0f, 0.0f };
        uint32_t share = verts_left - DETAIL_RESERVE;
        if (share > HERO_DETAIL_VERTEX_BUDGET + 6)
            share = HERO_DETAIL_VERTEX_BUDGET + 6;
        uint32_t kept = verts_left - share;
        verts_left = share;
        draw_hero_detail();
        prof_hero_detail += share - verts_left;
        verts_left += kept;
    }
    detail_fade_p = detail_fade_init(detail_far);
    const int world = detail_far > 0.0f || bump_far > 0.0f;   /* DETAIL DISTANCE and BUMP MAP both OFF: the Chief alone */
    uint32_t avail = verts_left > DETAIL_RESERVE ? verts_left - DETAIL_RESERVE : 0;
    if (avail > DETAIL_VERTEX_BUDGET + 6)
        avail = DETAIL_VERTEX_BUDGET + 6;
    uint32_t held = verts_left - avail;   /* draw_chunk stops at 6 left: hide the rest from it */
    verts_left = avail;
    if (detail_far > 0.0f)
        draw_model_detail(0);   /* objects first: they are the nearer, smaller set (rocks, trunks) */
    detail_xf_chunk = NULL;   /* draw_part reused xf */
    const float detail_far_sq = detail_far * detail_far;
    const float bump_far_sq = bump_far * bump_far;
    const float far_sq = detail_far_sq > bump_far_sq ? detail_far_sq : bump_far_sq;
    for (uint32_t k = 0; material_detail_texture && world && k < chunk_order_count && verts_left > 6; k++) {
        float d = chunk_order[k].d;
        if (d > far_sq)
            break;   /* sorted nearest first: everything after is farther */
        const bsp_chunk *c = &chunks[chunk_order[k].i];
        if (k >= op_world_end)
            break;   /* the opaque pass drew nothing from here on */
        const bsp_world_env *wrow = water_row(c->material);   /* water: a translucent surface, its ripple is this pass's layer 0 */
        if ((materials[c->material].kind != 0 && !wrow) || !texture_land(material_texture[c->material]))
            continue;   /* draw_list skipped it (no base texture): no surface to lay detail on */
        if (wrow) {   /* OpenCE ripple animation: `speed` repeats of the ripple map per second along `angle`; whole repeats are dropped to keep the float small */
            const float angle = (float)(wrow->cube >> 16) * (6.2831853f / 65535.0f), speed = (float)(wrow->cube & 0xFFFFu) * 0.0001f;
            const float run = shz_fmodf(fx_time * speed, 1.0f);
            detail_scroll_u = run * shz_cosf(angle);
            detail_scroll_v = run * shz_sinf(angle);
        } else
            detail_scroll_u = detail_scroll_v = 0.0f;
        for (int l = 0; l < 2 && verts_left > 6; l++) {
            const bsp_detail_layer *layer = &detail_layers[c->material * 2 + l];
            int is_bump = (layer->func & DETAIL_LAYER_BUMP) != 0;
            float layer_far = is_bump ? bump_far : detail_far;
            if (material_detail_texture[c->material][l] < 0 || layer_far <= 0.0f || d > layer->far_sq || d > layer_far * layer_far)
                continue;
            if (is_bump && entries[material_detail_texture[c->material][l]].fmt != TEX_FMT_BUMP)
                continue;   /* old asset pack: never display static relief as a native normal map */
            gpu_texture *t = texture_for(material_detail_texture[c->material][l]);
            if (!t)
                continue;
            detail_su = layer->su;
            detail_sv = layer->sv;
            unsigned func = layer->func & DETAIL_LAYER_FUNC_MASK;
            detail_fade_p = detail_fade_init(layer_far);
            const pvr_poly_hdr_t *header = is_bump || func == DETAIL_FUNC_MUL ? &t->detail_mul : &t->detail_mul2;
            detail_offset_n = is_bump ? 0.0f : func == DETAIL_FUNC_MUL ? DETAIL_NEUTRAL_MUL : DETAIL_NEUTRAL_MUL2;
            if (is_bump && !bump_setup(c)) continue;
            pvr_prim(header, sizeof(*header));
            draw_chunk(c);
            bump_parameters = 0;
        }
    }
    detail_offset_n = 0.0f;
    detail_scroll_u = detail_scroll_v = 0.0f;
    detail_mask = 0;
    detail_mode = 0;
    detail_xf_chunk = NULL;
    verts_left += held;
}

/* BSP self-illumination (CE fidelity plan B3, docs/CAMPAIGN_PRESENTATION.md "Dynamic lights" / "Screens"): OpenCE's environment lightmap pass adds
 * the senv self-illumination map into the light (RED x primary + GREEN x secondary + plasma, rasterizer_xbox_environment.c :725-900) before the
 * texture multiply. Dreamcast adaptation: one additive pass over the textured chunk, the RED mask (convert_bitmaps.py self_illum_entry) at the
 * base uv x map scale, tinted by the animated primary colour; the secondary and plasma channels are not drawn, and the glow adds over the texture
 * instead of being multiplied by it. Nearest chunks first within SI_VERTEX_BUDGET. Every quality (not an option). */
static void draw_self_illum(void) {
    if (!material_si || !material_si_tex || verts_left <= 6) return;
    uint32_t avail = verts_left > SI_VERTEX_BUDGET + 6 ? SI_VERTEX_BUDGET + 6 : verts_left;
    const uint32_t held = verts_left - avail;
    verts_left = avail;
    const float seconds = (float)(campaign_mode && !cinema_mode ? gameplay.tick : (uint32_t)(timer_ms_gettime64() * 30 / 1000)) * (1.0f / 30.0f);
    detail_mode = 1;
    si_mode = 1;
    draw_alpha = 255;
    draw_kind = 0;
    detail_scroll_u = detail_scroll_v = 0.0f;
    detail_offset_n = 0.0f;
    for (uint32_t k = 0; k < chunk_order_count && k < op_world_end && verts_left > 6; k++) {
        const bsp_chunk *c = &chunks[chunk_order[k].i];
        const int row = material_si[c->material];
        if (row < 0 || material_si_tex[c->material] < 0 || materials[c->material].kind != 0 || !texture_land(material_texture[c->material]))
            continue;   /* no glow, or draw_list skipped the chunk */
        dynlight_si_colour(&dyn_set.si[row], seconds, si_rgb);
        si_rgb[0] *= brightness; si_rgb[1] *= brightness; si_rgb[2] *= brightness;
        if (si_rgb[0] + si_rgb[1] + si_rgb[2] < 0.004f) continue;   /* off: adds nothing */
        gpu_texture *t = texture_for(material_si_tex[c->material]);
        if (!t) continue;
        detail_su = detail_sv = dyn_set.si[row].scale;
        detail_xf_chunk = NULL;   /* the colour is this pass's: no reuse of another layer's xf */
        prim_world(&t->add);
        draw_chunk(c);
    }
    si_mode = 0;
    detail_mode = 0;
    detail_xf_chunk = NULL;
    verts_left += held;
}

/* OpenCE rasterizer_xbox_environment.c _rasterizer_environment_reflection_draw: one reflection pass after the diffuse/detail
 * environment result. The PVR cannot do the source's P8 normal-map + cube lookup in one shader, so FULL adds the cube result from
 * the stored geometric normal. BASIC / MEDIUM walk the same chunks with the chrome matcap instead (matcap.h, world_env_mode 2): no
 * sphere map in VRAM, MATCAP_BUDGET_BASIC / _MEDIUM transformed vertices. When the budget stops the walk short of REFLECTION DISTANCE,
 * matcap_cap pulls the reach in to that chunk at once (the 30% fade hides the edge) and lets it out again slowly while the budget has room. */
static void draw_world_reflections(void) {
    const int matcap = env_refl == VIDEO_REFL_BASIC || env_refl == VIDEO_REFL_MEDIUM;
    if ((!matcap && env_refl != VIDEO_REFL_FULL) || !world_env || !material_env_texture || verts_left <= 6 || (matcap && !matcap_tex_ready()))
        return;
    const uint32_t budget = !matcap ? WORLD_ENV_VERTEX_BUDGET : env_refl == VIDEO_REFL_MEDIUM ? MATCAP_BUDGET_MEDIUM : MATCAP_BUDGET_BASIC;
    uint32_t avail = verts_left > budget + 6 ? budget + 6 : verts_left;
    uint32_t held = verts_left - avail;
    verts_left = avail;
    world_env_mode = matcap ? 2 : 1;
    draw_alpha = 255;
    draw_kind = 0;
    const float reach = matcap && matcap_cap < reflection_reach ? matcap_cap : reflection_reach;
    world_env_fade = detail_fade_init(reach);
    const float far_sq = reach * reach;
    uint32_t xf_left = budget, cut_k = UINT32_MAX, k;
    for (k = 0; k < chunk_order_count && verts_left > 6; k++) {
        if (chunk_order[k].d > far_sq)
            break;   /* sorted nearest first (as draw_detail): everything after is past REFLECTION DISTANCE */
        const bsp_chunk *c = &chunks[chunk_order[k].i];
        if (k >= op_world_end || materials[c->material].kind != 0 || !texture_land(material_texture[c->material]))
            continue;   /* no opaque base pass: GEQUAL reflection must not land on geometry behind it */
        int entry = material_env_texture[c->material];
        if (entry < 0)
            continue;
        draw_world_env = &world_env[c->material];
        env_shade_init(&world_env_shade, draw_world_env->perp, draw_world_env->perp_brightness,
                       draw_world_env->para, draw_world_env->para_brightness, 1.0f, 1.0f, 1.0f, 1.0f);
        if (matcap) {
            if (c->vertex_count > xf_left) { cut_k = k; break; }   /* the transform budget: this chunk and everything past it go without */
            matcap_probe = env_probe_for(entry);
            if (!matcap_probe)
                continue;
            world_env_shade.pole_start = MATCAP_POLE_START;
            world_env_shade.pole_slope = MATCAP_POLE_SLOPE;
            matcap_fog = fog_on && fog_sent_valid;   /* the pass is unfogged (an additive layer must not add the fog colour): the vertices scale by the fog instead */
            xf_left -= c->vertex_count;
            prof_mc_wall += c->vertex_count;
            pvr_prim(&matcap_hdr, sizeof(matcap_hdr));
        } else {
            gpu_texture *t = texture_for(entry);
            if (!t)
                continue;
            pvr_poly_hdr_t header;
            env_header(t, &entries[entry], &header);
            pvr_prim(&header, sizeof(header));
        }
        draw_chunk(c);
    }
    if (matcap) {
        if (cut_k == UINT32_MAX && verts_left <= 6 && k < chunk_order_count)
            cut_k = k;   /* the list (what draw_detail left, or the submits) stopped the walk: pull the reach in to this chunk too */
        if (cut_k != UINT32_MAX) {   /* a hair past the cut chunk, so it is cut again next frame (not dropped: no flicker); never under half the reach */
            const float cut = shz_sqrtf(chunk_order[cut_k].d) * 1.001f + 0.01f, floor_cap = 0.5f * reflection_reach;
            matcap_cap = cut > floor_cap ? cut : floor_cap;
        }
        else if (xf_left * 5 > budget) matcap_cap = matcap_cap >= reflection_reach ? 1e30f : matcap_cap + 0.1f * (reflection_reach - matcap_cap) + 0.05f;
    }
    world_env_mode = 0;
    draw_world_env = NULL;
    verts_left += held;
}
#endif

/* REFLECTION DISTANCE under a scope (Dreamcast departure, as the distance itself): the player's own zoomed view multiplies it by the zoom
 * magnification (focal against the unzoomed 35 degree half field), so a far wall the scope makes big gets the reflection a near one has.
 * A cutscene, the scripted, chase and dead cameras never count. OpenCE's model falloff / cutoff distances are not scaled. */
#define FOCAL_UNZOOMED (320.0f / 0.70020753821f)
static float reflection_zoom(void) {
    if (!walk_mode || cinema_mode || zoom_level < 0 || (scam.on && scam.have) || dead_view_on || chase_view_on)
        return 1.0f;
    const float z = focal * (1.0f / FOCAL_UNZOOMED);
    return z > 1.0f ? z : 1.0f;
}

/* One level glass chunk's reflection pass, after its tint and base passes (draw_list; docs/CAMPAIGN_PRESENTATION.md "Glass"): OpenCE's additive cube
 * reflection (rasterizer_xbox_transparent_geometry.c:2958-3156, gated on a brightness above 0 and a reflection map, :2958-2962). WALL REFLECTIONS FULL:
 * the baked sphere map (env_header: ONE / ONE, GEQUAL, no z write, no fog); OFF, BASIC, MEDIUM: the chrome matcap tinted by the map's mean (the user's
 * ruling: glass is never bare). Within GLASS_VERTEX_BUDGET and the list. Nothing when the pak has no sphere map for the row. */
static void draw_glass_chunk(const bsp_chunk *c, const bsp_world_env *row) {
    const int entry = material_env_texture ? material_env_texture[c->material] : -1;
    if (entry < 0 || !(row->perp_brightness > 0.0f || row->para_brightness > 0.0f) || c->vertex_count > glass_left || verts_left <= 6)
        return;
    glass_shade_set(row->perp, row->perp_brightness, row->para, row->para_brightness);
    gpu_texture *t = glass_refl_mode(env_refl, VIDEO_REFL_FULL, 1) == GLASS_REFL_SPHERE ? texture_for(entry) : NULL;
    if (t) {
        pvr_poly_hdr_t header;
        env_header(t, &entries[entry], &header);
        pvr_prim(&header, sizeof(header));
        world_env_mode = 3;
    } else {   /* below FULL, or the sphere map found no VRAM: the matcap */
        matcap_probe = env_probe_for(entry);
        if (!matcap_probe || !matcap_tex_ready())
            return;
        pvr_prim(&matcap_hdr, sizeof(matcap_hdr));
        world_env_mode = 4;
    }
    matcap_fog = fog_on && fog_sent_valid;
    glass_left -= c->vertex_count;
    draw_chunk(c);
    world_env_mode = 0;
}

/* list 0: opaque, 1: alpha (kind 1, and kind 3 alpha-tested drawn blended: no punch-through list in this PVR setup) */
static void draw_list(int translucent) {
    /* the modifier list (draw_shadow_volumes, between the two) shares the TA vertex buffer: the translucent list gives up what it took */
    verts_left = translucent && mod_vertex_charge < LIST_VERTEX_BUDGET / 4 ? LIST_VERTEX_BUDGET - mod_vertex_charge : LIST_VERTEX_BUDGET;
    update_glow_time();
    ta_model = NULL;   /* texanim.h: the object values of the last list's placements are not this list's */
    glass_left = GLASS_VERTEX_BUDGET;   /* the glass reflections of this list (draw_glass_chunk, draw_glass_part) */
    draw_glass_vehicle = 0;
    PROFILE_JOB(FP_MODELS, MOD_TIMED(0, draw_viewmodel(translucent)));   /* first: the vertex budget must not starve it */
    if (translucent)
        PROFILE_JOB(FP_DETAIL, draw_lm_layer());   /* next: every chunk lm_take drew white gets its per-pixel lightmap (src/lmlayer.h) */
    if (!translucent)
        PROFILE_JOB(FP_MODELS, MOD_TIMED(1, draw_models(0)));            /* objects and characters before the world, capped at OBJECT_VERTEX_BUDGET so the world keeps the rest */
    /* The translucent world (glass, foliage, sky layers) can use the whole list when the view is level or up, leaving no vertices for the
     * small things drawn after it: pickups (cards), projectiles, tracers, particles. They keep FX_VERTEX_RESERVE of the list. */
    uint32_t fx_held = 0;
    if (translucent) {
        fx_held = verts_left > FX_VERTEX_RESERVE ? FX_VERTEX_RESERVE : 0;
        verts_left -= fx_held;
    }
    unsigned bsp_job = frame_profile_enter(&frame_profile, FP_BSP, timer_us_gettime64());
#if DETAIL_PASS
    if (!translucent)
        op_world_end = chunk_order_count;
#endif
    prim_mod_cmd = !translucent ? shadow_mod_cmd : 0;   /* shadow volumes: only the BSP receives (render_object_shadow_end -> structure_render_shadow) */
    for (uint32_t k = 0; k < chunk_order_count; k++) {   /* nearest chunks first for the same reason */
        const bsp_chunk *c = &chunks[chunk_order[k].i];
        if ((materials[c->material].kind != 0) != translucent)
            continue;
        uint8_t kind = materials[c->material].kind;
        gpu_texture *t = texture_land(material_texture[c->material]);
        if (!t && kind != 4) continue;
        const bsp_world_env *grow = translucent ? glass_row(c->material) : NULL;   /* glass: tint, base, reflection (docs "Glass") */
        if (grow && (grow->flags & GLASS_TINT_ROW)) {   /* OpenCE's tint pass first: the frame times the background tint colour */
            glass_rgb_set(grow->flags >> 8);
            glass_tint_on = 1;
            prim_world(&glass_tint_header);
            draw_chunk(c);
            glass_tint_on = 0;
            glass_rgb_reset();
        }
        if (grow && !t) {   /* no diffuse map: the tint pass was its base (OpenCE draws no diffuse pass without one) */
            draw_glass_chunk(c, grow);
            frame_chunks++;
            continue;
        }
        draw_alpha = kind == 4 ? 72 : 255;
        pvr_poly_hdr_t mul;
        if (t && kind == KIND_MULTIPLY) mul = multiply_header(&t->tr);
        const pvr_poly_hdr_t *header = !t ? &glass_header :
            translucent && space_engine_ready && materials[c->material].shader == space_engine_shader
                ? &space_engine_header : !translucent ? &t->op : kind == 2 || water_row(c->material) ? &t->add : kind == KIND_MULTIPLY ? &mul : &t->tr;   /* water: an additive reflection */
        prim_world(header);   /* structure_render_fog: the BSP takes the atmospheric fog */
        chunk_flash_d = chunk_order[k].d;
        const bsp_world_env *srow = translucent ? surf_row(c->material) : NULL;
        if (srow) { surf_slide(srow, 0); surf_xf_chunk = NULL; }
        draw_chunk(c);
        if (srow && surf_layers > 1 && verts_left > 6) {   /* layer B over A, no second transform */
            surf_slide(srow, 1);
            surf_xf_chunk = c;
            prim_world(header);
            draw_chunk(c);
        }
        surf_xf_chunk = NULL;
        surf_u = surf_v = 0.0f;
        chunk_flash_d = 0.0f;
        draw_alpha = 255;
        if (grow)
            draw_glass_chunk(c, grow);   /* the reflection over the diffuse / frost base */
        frame_chunks++;
#if DETAIL_PASS
        if (!translucent && verts_left <= 6 && op_world_end == chunk_order_count)
            op_world_end = k;   /* this chunk may be cut short: draw_detail stops before it */
#endif
    }
    prim_mod_cmd = 0;
    frame_profile_enter(&frame_profile, bsp_job, timer_us_gettime64());
    if (translucent) {
        verts_left += fx_held;
        PROFILE_JOB(FP_MODELS, MOD_TIMED(2, draw_models(1)));            /* blended things go over the world */
        draw_cards();
        PROFILE_JOB(FP_FX, FX_TIMED(1, draw_fx()));
        PROFILE_JOB(FP_FX, FX_TIMED(1, draw_shadows()));   /* the object shadows the opaque model pass queued */
        PROFILE_JOB(FP_FX, FX_TIMED(1, draw_decals()));
        PROFILE_JOB(FP_FX, FX_TIMED(2, draw_projectiles()));
#if DETAIL_PASS
        PROFILE_JOB(FP_DETAIL, draw_detail());   /* last: the rest of the list keeps its budget */
        { uint64_t t0 = show_stats ? timer_us_gettime64() : 0;
          PROFILE_JOB(FP_DETAIL, draw_world_reflections());
          if (show_stats) prof_refl_us += (uint32_t)(timer_us_gettime64() - t0); }
        PROFILE_JOB(FP_DETAIL, draw_self_illum());   /* B3: the BSP's senv self-illumination (screens, lights) */
#endif
    }
    if (verts_left <= 6)
        prof_budget_hits++;   /* this list ran out of vertex budget: geometry was dropped */
    if (!translucent) {
        uint32_t used = LIST_VERTEX_BUDGET - verts_left;
        if (verts_left <= 6 || used > LOD_PRESSURE_ON) {
            lod_pressure = 1;
            lod_calm_frames = 0;
        } else if (lod_pressure && used < LOD_PRESSURE_OFF && ++lod_calm_frames >= LOD_PRESSURE_HOLD) {
            lod_pressure = 0;
        }
    }
}

/* ---- on-screen stats: seven-segment digits from flat quads (no font texture needed) ---- */
static pvr_poly_hdr_t flat_header;

static void rect(float x, float y, float w, float h, uint32_t argb) {
    if(!(x<=0 && w>=640)) {
        x = 320.0f + (x - 320.0f) * xsq;
        w *= xsq;
    }
    x *= hud_scale_x; y *= hud_scale; w *= hud_scale_x; h *= hud_scale;
    pvr_vertex_t v = { 0 };
    v.argb = argb;
    v.z = 1000.0f;
    pvr_prim(&flat_header, sizeof(flat_header));
    v.flags = PVR_CMD_VERTEX; v.x = x; v.y = y; pvr_prim(&v, sizeof(v));
    v.x = x + w; pvr_prim(&v, sizeof(v));
    v.x = x; v.y = y + h; pvr_prim(&v, sizeof(v));
    v.flags = PVR_CMD_VERTEX_EOL; v.x = x + w; pvr_prim(&v, sizeof(v));
}

void level_menu_rect(float x,float y,float w,float h,uint32_t color) {
    rect(x,y,w,h,color);
}

static void digit(float x, float y, int d, uint32_t argb) {
    /* bit order a..g = top, upper right, lower right, bottom, lower left, upper left, middle */
    static const uint8_t m[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };
    const float w = 10, h = 18, t = 2;
    uint8_t b = m[d];
    if (b & 1)  rect(x, y, w, t, argb);
    if (b & 2)  rect(x + w - t, y, t, h / 2, argb);
    if (b & 4)  rect(x + w - t, y + h / 2, t, h / 2, argb);
    if (b & 8)  rect(x, y + h - t, w, t, argb);
    if (b & 16) rect(x, y + h / 2, t, h / 2, argb);
    if (b & 32) rect(x, y, t, h / 2, argb);
    if (b & 64) rect(x, y + h / 2 - t / 2, w, t, argb);
}

static void number(float x, float y, unsigned value, int width, uint32_t argb) {
    for (int i = width - 1; i >= 0; i--) {
        digit(x + i * 14, y, value % 10, argb);
        value /= 10;
    }
}

/* CPU is frame wall time excluding explicit PVR waits, an estimate of main-loop
 * occupancy. GPU is completed PVR render time, including both RTT passes. */
static unsigned stats_percent(uint64_t used,uint64_t total) {
    if(!total) return 0;
    return used>=total?100:(unsigned)((used*100+total/2)/total);
}

static void sys_usage_now(unsigned *ram_pct,unsigned *vram_pct) {
    size_t total=HW_MEMSIZE;
    size_t free_ram=sys_free_ram();
    size_t used_ram=total-(free_ram>total?total:free_ram);
    *ram_pct=stats_percent(used_ram,total);
    /* Of the texture pool, not the 8 MiB: both TA banks (vertex buffers, OPBs, frame buffers) sit below it, ~78% at 640x480 */
    size_t free_vram=pvr_mem_available(),vram_total=vram_pool?vram_pool:8u*1024*1024;
    size_t used_vram=vram_total-(free_vram>vram_total?vram_total:free_vram);
    *vram_pct=stats_percent(used_vram,vram_total);
    if(used_ram>resource_peak_ram) resource_peak_ram=used_ram;
    if(used_vram>resource_peak_vram) resource_peak_vram=used_vram;
    uint32_t audio=sfx_resident_bytes()+dialogue_aica_reserved_bytes();
    if(audio>resource_peak_audio) resource_peak_audio=audio;
}

/* mallinfo walks the newlib free list and pvr_mem_available walks the KOS bin list: neither belongs in every frame. The overlay and
 * the VMU read this copy, refreshed twice a second (the VMU cadence); the BSP-load sample forces a fresh one. */
static void sys_usage(unsigned *ram_pct,unsigned *vram_pct) {
    static uint64_t next_ms;
    static unsigned ram_c,vram_c;
    uint64_t now=timer_ms_gettime64();
    if(now>=next_ms) {
        next_ms=now+500;
        sys_usage_now(&ram_c,&vram_c);
    }
    *ram_pct=ram_c;
    *vram_pct=vram_c;
}

static void sample_resource_peaks(void) {
    unsigned ram,vram;
    sys_usage_now(&ram,&vram);
}

/* Late-frame counter for the VERBOSE cutscene row. */
static uint64_t diag_cut_start_ms;  /* wall clock when the cutscene timeline started */
static uint32_t diag_cut_late_total;
static void diag_track(uint64_t frame_us) {
    if(cinema_mode && frame_us>50000) diag_cut_late_total++;
}

/* VERBOSE rows: only what is needed to place a fault. Cutscene: timeline vs
 * wall clock (missed cues), camera and the actor nearest to it (camera inside
 * a head), actor ground height (sunk models). Gameplay: position/ground,
 * tutorial and script gate, voice/music, actors, frame spikes. */
static void verbose_row(float y,const char *line) {
    hud_small_text(19,y+1,line,0xe0000000);
    hud_small_text(18,y,line,0xffffe8a0);
}

static void vb_row(float y,const char *line);
static void verbose_build(float y) {
    char line[160];
    if(frame_profile.valid) {
        const double *m=frame_profile.mean;
        double busy=100.0*(frame_profile.frame_ms-m[FP_WAIT])/frame_profile.frame_ms;
        snprintf(line,sizeof(line),"FRAME %.1fms busy %.1f%% worst %.1fms hitches %u (0.5s avg)",frame_profile.frame_ms,busy,frame_profile.worst_ms,frame_profile.hitches);
        vb_row(y,line);
        snprintf(line,sizeof(line),"ms update %.1f vis %.1f BSP %.1f models %.1f anim %.1f",m[FP_UPDATE],m[FP_VISIBILITY],m[FP_BSP],m[FP_MODELS],m[FP_ANIMATION]);
        vb_row(y+14,line);
        snprintf(line,sizeof(line),"ms audio %.1f upload %.1f wait %.1f present %.1f HUD %.1f other %.1f",m[FP_AUDIO],m[FP_UPLOAD],m[FP_WAIT],m[FP_PRESENT],m[FP_HUD],m[FP_OTHER]);
        vb_row(y+28,line);
        snprintf(line,sizeof(line),"ms AI %.1f physics %.1f script %.1f actors %.1f FX %.1f detail %.1f refl %.1f (mc %u wall %u obj)",m[FP_AI],m[FP_PHYSICS],m[FP_SCRIPT],m[FP_ACTORS],m[FP_FX],m[FP_DETAIL],refl_us_f*0.001f,(unsigned)mc_wall_f,(unsigned)mc_obj_f);
        vb_row(y+42,line);
    } else vb_row(y,"FRAME timing warming up");
    snprintf(line,sizeof(line),"DRAW chunks %lu detail %lu chief %lu transformed %lu submitted %lu list-full %lu",(unsigned long)frame_chunks,
             (unsigned long)frame_detail_chunks,(unsigned long)hero_detail_f,(unsigned long)frame_transforms,(unsigned long)frame_vertices,(unsigned long)(prof_budget_hits-frame_budget_start));
    vb_row(y+56,line);
    /* VTX: the largest frame's TA vertex buffer use since pvr_init (KOS pvr_misc.c reads PVR_TA_VERTBUF_POS at every render
     * start), against the 2 MiB level_pvr.vertex_buf_size: the measured headroom before that size is cut (both banks shrink). */
    pvr_stats_t vstat;
    unsigned long vtx_max_kb=pvr_get_stats(&vstat)==0?(unsigned long)(vstat.vtx_buffer_used_max/1024):0;
    snprintf(line,sizeof(line),"PEAK RAM %lu KB  VRAM %lu KB  VTX %lu/%lu KB  AICA %lu KB",
             (unsigned long)(resource_peak_ram/1024),(unsigned long)(resource_peak_vram/1024),
             vtx_max_kb,(unsigned long)(level_pvr.vertex_buf_size/1024),(unsigned long)(resource_peak_audio/1024));
    vb_row(y+70,line);
    {   /* VOL: the shadow volumes (draw_shadow_volumes): the modifier bins' VRAM, volumes / modifier triangles / heroes sent, the cheap-shadow factor.
         * Demul check: volumes counted here but no darkening on screen = the emulator ignores the modifier list. "reload": the option needs a level load. */
        char vol[80]="";
        if(shadow_mod_on) snprintf(vol,sizeof(vol),"  VOL %luKB %lu vol %lu tri %lu hero sc %.2f",(unsigned long)shadow_mod_kb,(unsigned long)sv_frame_volumes,
                                   (unsigned long)sv_frame_tris,(unsigned long)sv_frame_heroes,sv_scale);
        else if(shadow_volume_mode) snprintf(vol,sizeof(vol),"  VOL reload");
        snprintf(line,sizeof(line),"GPU screen %.1fms (%s%s direct)%s",stats_present_ns*1e-6,screen_low?"320x240":"640x480",screen_fsaa?" AA 2X":"",vol);
    }
    vb_row(y+84,line);
    snprintf(line,sizeof(line),"TRACE sight %lu fire %lu steer %lu pick %lu move %lu proj %lu plyr %lu",(unsigned long)perf_frame.trace_sight,
             (unsigned long)perf_frame.trace_fire,(unsigned long)perf_frame.trace_steer,(unsigned long)perf_frame.trace_pick,
             (unsigned long)perf_frame.trace_move,(unsigned long)perf_frame.trace_proj,(unsigned long)perf_frame.trace_player);
    vb_row(y+98,line);
    snprintf(line,sizeof(line),"COLL pt %lu boxT %lu faceT %lu  PRED %lu",(unsigned long)coll_frame.point_traces,
             (unsigned long)coll_frame.sheet_boxtests,(unsigned long)coll_frame.sheet_facetests,(unsigned long)perf_frame.script_preds);
    vb_row(y+112,line);
    snprintf(line,sizeof(line),"CULL walks %lu ovf %lu rej %lu byp %lu clip %lu face %lu wall %lu",(unsigned long)cull_walks_f,(unsigned long)cull_ovf_f,
             (unsigned long)cull_rej_f,(unsigned long)cull_byp_f,(unsigned long)cull_clip_f,(unsigned long)cone_skipped_f,(unsigned long)occluded_f);
    vb_row(y+126,line);
    unsigned dormant_actors=0;   /* PERF_PLAN phase 7: living resident actors asleep outside the player's PVS */
    for(int i=0;i<GP_MAX_ACTORS;i++) dormant_actors+=gameplay.actors[i].occupied && gameplay.actors[i].state!=GP_DEAD && gameplay.actors[i].dormant;
    snprintf(line,sizeof(line),"SIM ai %lu gp %lu drop %lu dorm %u  MOVE %s %lu+%u mv %lu pr %luus rst %lu/%lu",(unsigned long)sim_ai_f,(unsigned long)sim_gp_f,(unsigned long)gameplay.dropped_ticks,dormant_actors,
             amove_mode(),(unsigned long)(amove_f.moves+amove_f.settles-amove_f.player_steps),amove_f.player_steps>99u ? 99u : (unsigned)amove_f.player_steps,(unsigned long)amove_f.probes,(unsigned long)amove_f.us,(unsigned long)amove_f.resets,(unsigned long)amove_f.fallback_rows);   /* OpenCE mover (src/actor_mover.c) for the actors AND the player: mode (bip = OpenCE mover, old = the trace mover: no .dcm, a stale one or a short heap), actor steps this frame (+ gravity settles) + the player's steps (1 per frame while it walks on the mover), stateless probes, microseconds in it, state resets / rows that fell back to the GP kind */
    vb_row(y+140,line);
    snprintf(line,sizeof(line),"FXSPLIT update %.1f fx %.1f proj %.1f hud %.1f emit %.1f ms (last render)",fx_us_f[0]*.001f,fx_us_f[1]*.001f,fx_us_f[2]*.001f,fx_us_f[3]*.001f,fx_us_f[4]*.001f);
    vb_row(y+154,line);
    snprintf(line,sizeof(line),"MODSPLIT ms rig %.1f op %.1f tr %.1f  verts rig %lu op %lu tr %lu",mod_us_f[0]*.001f,mod_us_f[1]*.001f,mod_us_f[2]*.001f,
             (unsigned long)mod_vtx_f[0],(unsigned long)mod_vtx_f[1],(unsigned long)mod_vtx_f[2]);
    vb_row(y+168,line);
    snprintf(line,sizeof(line),"PARTS vtx loop %.1f tri loop %.1f ms  parts %lu tris %lu  frame tris %lu",part_f[0]*.001f,part_f[1]*.001f,
             (unsigned long)part_f[2],(unsigned long)part_f[3],(unsigned long)frame_triangles);
    vb_row(y+182,line);
    snprintf(line,sizeof(line),"HUDSPLIT upd %.1f wpn %.1f unit %.1f sens %.1f nav %.1f msg %.1f scr %.1f  pips %.1f ms %lu",
             hud_prof_f[0]*.001f,hud_prof_f[1]*.001f,hud_prof_f[2]*.001f,hud_prof_f[3]*.001f,hud_prof_f[4]*.001f,hud_prof_f[5]*.001f,
             hud_prof_f[6]*.001f,hud_prof_f[7]*.001f,(unsigned long)hud_pips_f);
    vb_row(y+196,line);
    y+=210;
    unsigned long worst=prof_worst_ms;
    /* POSE: the posed node-sphere cull (pose_cull_setup) of the render before. cull = placements skipped whole / tested, parts skipped and the vertices in them
     * (not in DRAW transformed), inside = tested placements wholly inside the view (vertex loop without outcodes would apply; counted at VERBOSE only), cine = cutscene clip placements
     * that reached the draw (with or without the skip). Both passes of the render add. */
    char pose_line[160];
    snprintf(pose_line,sizeof(pose_line),"POSE cull %lu/%lu  parts %lu verts %lu  inside %lu  cine %lu",(unsigned long)pcull_f[PCULL_SKIPPED],
             (unsigned long)pcull_f[PCULL_TESTED],(unsigned long)pcull_f[PCULL_PARTS],(unsigned long)pcull_f[PCULL_VERTS],
             (unsigned long)pcull_f[PCULL_INSIDE],(unsigned long)pcull_f[PCULL_CINEMA]);
    if(cinema_mode) {
        const cinematic_frame_t *f=cinematic_frame();
        if(!f) return;
        float wall=(timer_ms_gettime64()-diag_cut_start_ms)*.001f;
        snprintf(line,sizeof(line),"SYNC wall %.1fs  timeline %.1fs  drift %+.1fs  late %lu  worst %lums  dlg %s",
                 wall,f->elapsed,wall-f->elapsed,(unsigned long)diag_cut_late_total,worst,dialogue_busy()?"playing":"idle");
        vb_row(y,line);
        snprintf(line,sizeof(line),"CAM %.2f %.2f %.2f  yaw %.2f pit %.2f  fov %.2f  bsp %u",
                 cam[0],cam[1],cam[2],yaw,pitch,f->fov,(unsigned)f->bsp);
        vb_row(y+14,line);
        int best=-1;float best_d=1e30f;
        for(uint32_t i=0;i<f->actor_count;i++) {
            const float *p=f->actors[i].position;
            float dx=p[0]-cam[0],dy=p[1]-cam[1],dz=p[2]-cam[2],d=dx*dx+dy*dy+dz*dz;
            if(d<best_d) { best_d=d;best=(int)i; }
        }
        if(best>=0) {
            const cinematic_actor_t *a=&f->actors[best];
        snprintf(line,sizeof(line),"NEAR obj %lu tag %lu  dist %.2f  at %.2f %.2f %.2f  anim %ld  actors %lu",
                     (unsigned long)a->object_index,(unsigned long)a->model_tag,shz_sqrtf(best_d),a->position[0],a->position[1],a->position[2],
                     (long)a->animation_index,(unsigned long)f->actor_count);
        } else snprintf(line,sizeof(line),"NEAR none  actors 0");
        vb_row(y+28,line);
        snprintf(line,sizeof(line),"CARDS %lu drawn  %lu missing extras  %lu KB atlas",
                 (unsigned long)frame_cards,(unsigned long)frame_card_missing,(unsigned long)(card_vram/1024));
        vb_row(y+42,line);
        vb_row(y+56,pose_line);
    } else {
        int live=0;
        float near_d=1e30f;
        for(int i=0;i<GP_MAX_ACTORS;i++) if(gameplay.actors[i].occupied) {
            live++;
            const float *p=gameplay.actors[i].pos;
            float dx=p[0]-cam[0],dy=p[1]-cam[1],dz=p[2]-cam[2],d=dx*dx+dy*dy+dz*dz;
            if(d<near_d) near_d=d;
        }
        snprintf(line,sizeof(line),"POS %.2f %.2f %.2f  yaw %.2f pit %.2f  ground %d  hp %.0f sh %.0f",
                 cam[0],cam[1],cam[2],yaw,pitch,player_grounded,gameplay.player.health,gameplay.player.shield);
        vb_row(y,line);
        snprintf(line,sizeof(line),"SCRIPT stage %u  armed %d  event %s  voiceq %u  dlg %s  music %ld",
                 (unsigned)campaign.state.stage,campaign_armed,campaign.pending_valid?"WAITING":"none",voice_write-voice_read,
                 dialogue_busy()?"playing":"idle",(long)campaign_music);
        vb_row(y+14,line);
        if(live) snprintf(line,sizeof(line),"ACTORS %d live  nearest %.1f  fps %.0f  worst %lums",live,shz_sqrtf(near_d),fps_shown,worst);
        else snprintf(line,sizeof(line),"ACTORS none live  fps %.0f  worst %lums",fps_shown,worst);
        vb_row(y+28,line);
        unsigned carded=0;
        for(uint32_t i=0;i<model_count;i++) carded+=models[i].card_mem!=NULL || models[i].motion_cards!=NULL;
        snprintf(line,sizeof(line),"CARDS %lu drawn  %u models  %lu KB  pressure %d",
                 (unsigned long)frame_cards,carded,(unsigned long)(card_vram/1024),lod_pressure);
        vb_row(y+42,line);
        if(vehicle_ready) {
            int live_vehicles=0,seated=0;
            for(int i=0;i<VEHICLE_MAX;i++) if(vehicles.v[i].created) { live_vehicles++;seated+=vehicle_occupied(&vehicles.v[i]); }
            snprintf(line,sizeof(line),"VEHICLES %d live  %d seated  %lu tris drawn  %lu traces  evict %lu refused %lu  verts left %lu",live_vehicles,seated,
                     (unsigned long)vehicle_tris_frame,(unsigned long)vehicle_traces_frame,(unsigned long)vehicles.evictions,(unsigned long)vehicles.create_refused,(unsigned long)verts_left);
            vb_row(y+56,line);
        }
        char vrows[6][96];
        int nv=vram_rows(vrows);
        for(int i=0;i<nv;i++) vb_row(y+70+14*i,vrows[i]);
        snprintf(line,sizeof(line),"VIS home %d  PVS %lu  clu %lu of %lu  chunks %lu  walks %lu  doors %lu of %lu  leak %lu",vis_home_f,(unsigned long)vis_pvs_f,
                 (unsigned long)vis_portal_f,(unsigned long)counts[1],(unsigned long)chunk_order_count,(unsigned long)portal_walks,
                 (unsigned long)portal_door_skips,(unsigned long)portal_door_covered,(unsigned long)door_leak_chunks);   /* clu: clusters left after the portal rectangles; doors: gated this frame of the BSP's covered portals; leak: chunks kept only by the leak rule */
        vb_row(y+98,line);
        for(int i=0;i<2;i++) if(hot_model[i].tris) {
            const char *hn=asset_tag_name(hot_model[i].tag);
            snprintf(line,sizeof(line),"HOT %lu tris %.1f wu cluster %d %.46s",(unsigned long)hot_model[i].tris,hot_model[i].dist,hot_model[i].cluster,hn?hn:"?");
            vb_row(y+112+14*i,line);
        }
        vb_row(y+140,pose_line);
    }
}

/* VERBOSE text is rebuilt twice a second (about 45 doubles through newlib dtoa cost ~3.9 ms a frame when rebuilt every frame) and
 * only drawn on the other frames. The timing numbers are 0.5 s averages already. */
#define VB_ROWS 32
static char vb_text[VB_ROWS][160];
static float vb_y[VB_ROWS];
static int vb_n;
static void vb_row(float y,const char *line) {
    if(vb_n>=VB_ROWS) return;
    vb_y[vb_n]=y;
    snprintf(vb_text[vb_n],sizeof(vb_text[0]),"%s",line);
    vb_n++;
}

static int vb_owner;   /* which tier built vb_text: VERBOSE (2) and ASSETS (3) share the rows */

static void draw_verbose(float y) {
    static unsigned age=999;
    static float built_y=-1.0f;
    static int built_cinema=-1;
    if(age>=15 || built_y!=y || built_cinema!=cinema_mode || vb_owner!=2) {
        age=0;built_y=y;built_cinema=cinema_mode;vb_owner=2;
        vb_n=0;
        verbose_build(y);
    }
    age++;
    for(int i=0;i<vb_n;i++) verbose_row(vb_y[i],vb_text[i]);
}

/* The ASSETS tier (asset_stats.h, docs/PROFILING.md "ASSETS"): a header, then the models drawn this frame by triangles, two to a row, and a tail for the ones the
 * table or the rows left out. Rebuilt twice a second like VERBOSE. Diagnostics only: it reads the counters and changes nothing the game does. */
#define ASSET_LIST_ROWS 22
static void assets_build(float y) {
    char line[160],name[2][ASSET_CODENAME+4],cell[2][ASSET_CELL_WIDTH+8];
    asset_stat_t sorted[ASSET_STATS_ROWS];
    const unsigned n=asset_stats_sorted(&asset_stats,sorted);
    snprintf(line,sizeof(line),"ASSETS %u models  %lu verts  %lu tris  (Nx placements, f far, ~ both)",n+(unsigned)asset_stats.over_models,
             (unsigned long)asset_stats.total_verts,(unsigned long)asset_stats.total_tris);
    vb_row(y,line);
    unsigned shown=0;
    for(unsigned row=0;row<ASSET_LIST_ROWS && shown<n;row++) {
        const int pair=shown+1<n;   /* the last row may hold one asset */
        for(int col=0;col<1+pair;col++) {
            const asset_stat_t *r=&sorted[shown+(unsigned)col];
            asset_cell(cell[col],sizeof(cell[col]),r,asset_codename(asset_tag_name(r->tag),r->tag,name[col],sizeof(name[col])));
        }
        snprintf(line,sizeof(line),pair?"%s | %s":"%s",cell[0],cell[1]);
        shown+=1+(unsigned)pair;
        vb_row(y+14.0f*(float)(row+1),line);
    }
    if(shown<n || asset_stats.over_models) {
        uint32_t left_v=asset_stats.over_verts,left_t=asset_stats.over_tris;
        for(unsigned i=shown;i<n;i++) { left_v+=sorted[i].verts;left_t+=sorted[i].tris; }
        snprintf(line,sizeof(line),"+ %u more models  %lu verts %lu tris",n-shown+(unsigned)asset_stats.over_models,(unsigned long)left_v,(unsigned long)left_t);
        vb_row(y+14.0f*(float)(ASSET_LIST_ROWS+1),line);
    }
}

static void draw_assets(float y) {
    static unsigned age=999;
    static float built_y=-1.0f;
    static int built_cinema=-1;
    if(age>=15 || built_y!=y || built_cinema!=cinema_mode || vb_owner!=STATS_ASSETS) {
        age=0;built_y=y;built_cinema=cinema_mode;vb_owner=STATS_ASSETS;
        vb_n=0;
        assets_build(y);
    }
    age++;
    for(int i=0;i<vb_n;i++) verbose_row(vb_y[i],vb_text[i]);
}

static void draw_stats(void) {
    char line[160],load[64];
    unsigned ram,vram;sys_usage(&ram,&vram);
    if(stats_valid) snprintf(load,sizeof(load),"CPU~ %u%%  GPU %u%%",stats_cpu,stats_gpu);
    else snprintf(load,sizeof(load),"CPU~ --%%  GPU --%%");
    snprintf(line,sizeof(line),"%s  RAM %u%%  VRAM %u%%  UPFAIL %lu  Tris %lu",load,ram,vram,(unsigned long)prof_upload_fails,
             (unsigned long)frame_triangles);
    /* Under the objective in gameplay; inside the top letterbox in cutscenes. */
    float y=cinema_mode?2:94;
    hud_small_text(19,y+1,line,0xe0000000);
    hud_small_text(18,y,line,0xffd0e8ff);
    if(cinema_mode) {
        const cinematic_frame_t *f=cinematic_frame();
        if(f) {
            snprintf(line,sizeof(line),"Scene %u/3: %.65s  Frame %lu",stats_scene+1,f->title?f->title:"",
                     (unsigned long)(f->motion_elapsed*30.0f));
            hud_small_text(19,y+21,line,0xe0000000);
            hud_small_text(18,y+20,line,0xffd0e8ff);
        }
    }
    if(show_stats==2) draw_verbose(y+(cinema_mode?44:20));
    else if(show_stats==STATS_ASSETS) draw_assets(y+(cinema_mode?44:20));
}

/* Highest surface below zmax under (x, y) among the visible chunks, or -1e30. Fallback floor when no collision BSP loaded. */
static float floor_below(float x, float y, float zmax) {
    float best = -1e30f;
    for (uint32_t i = 0; i < counts[2]; i++) {
        const bsp_chunk *c = &chunks[i];
        if (!visible[c->cluster] || x < c->lo[0] || x > c->hi[0] || y < c->lo[1] || y > c->hi[1] || c->lo[2] > zmax)
            continue;
        const bsp_vertex *v = &vertices[c->first_vertex];
        const uint16_t *idx = &indices[c->first_index];
        uint32_t cursor = 0, end = 0;
        while (cursor < c->index_count) {
            if (bsp_strips && cursor >= end) {
                uint32_t length = idx[cursor++];
                if (length > c->index_count - cursor)
                    break; /* truncated strip */
                end = cursor + length;
            } else if (!bsp_strips) {
                end = c->index_count;
            }
            if (end - cursor < 3) {
                cursor = end;
                continue;
            }
            uint32_t a_index = idx[cursor], b_index = idx[cursor + 1], d_index = idx[cursor + 2];
            cursor += bsp_strips ? 1 : 3;
            if (a_index >= c->vertex_count || b_index >= c->vertex_count || d_index >= c->vertex_count)
                continue;
            /* Barycentric floor height is independent of strip winding. */
            const bsp_vertex *a = &v[a_index], *b = &v[b_index], *d = &v[d_index];
            float den = (b->y - d->y) * (a->x - d->x) + (d->x - b->x) * (a->y - d->y);
            if (fabsf(den) < 1e-8f)
                continue;
            float inv_den = shz_invf(den);
            float l0 = ((b->y - d->y) * (x - d->x) + (d->x - b->x) * (y - d->y)) * inv_den;
            float l1 = ((d->y - a->y) * (x - d->x) + (a->x - d->x) * (y - d->y)) * inv_den;
            if (l0 < 0 || l1 < 0 || l0 + l1 > 1)
                continue;
            float z = l0 * a->z + l1 * b->z + (1 - l0 - l1) * d->z;
            if (z <= zmax && z > best)
                best = z;
        }
    }
    return best;
}

static int vehicle_slot_of_name(uint32_t name);

/* Where an object nav point is (hud_nav_points.c hud_render_nav_points :934-945 and hud_update_nav_point_local_player :1020-1040: the object's
 * object_get_bounding_sphere centre; the script's z offset is added by the caller). A scenario vehicle is read from the vehicle table
 * (vehicle_bounding_centre, the same centre the volume tests use). Anything else the objects.bin table lists answers with its placement origin while
 * campaign_object_alive says it exists (departure: no per-object bounding sphere is kept for scenery; a30's four object nav points are all vehicles).
 * A placed-dead body (flag 2) never counts: OpenCE drops a nav point of a dead object (:1026). Returns 0 when nothing of that name exists now. */
static int nav_object_position(uint32_t name, float pos[3]) {
    int vi = vehicle_slot_of_name(name);
    if (vi >= 0) { vehicle_bounding_centre(&vehicle_defs, &vehicles.v[vi], pos); return 1; }
    for (uint32_t i = 0; i < scripted_object_count; i++) {
        const scripted_object_t *o = &scripted_objects[i];
        if (o->name != name || (o->flags & 2)) continue;
        if (!campaign_object_alive(&campaign, name, !(o->flags & 1))) return 0;
        memcpy(pos, o->pos, 12);
        return 1;
    }
    return 0;
}

static void draw_weapon_effects(void) {
    uint64_t flash_now = timer_ms_gettime64();
    float flash_dt = flash_last_ms ? (flash_now - flash_last_ms) * 0.001f : 0.0f;
    flash_last_ms = flash_now;
    flashlight_update(&flash, flash_dt > 0.1f ? 0.1f : flash_dt, flash_active() && !gameplay.player.dead);
    if (!walk_mode || cinema_mode)
        return;
    /* muzzle flash and impacts are particles now (fx.c, draw_fx). The HUD is the OpenCE tag HUD (hud_game.c, docs/HUD.md). */
    hud_frame_t f;
    memset(&f, 0, sizeof(f));
    f.visible = (!campaign_mode || !gameplay.player.dead) && !cinematic_on;
    f.hide = hud_hide; f.blink = hud_blink; f.controls = hud_controls;
    f.ticks = (int)(timer_ms_gettime64() * 30 / 1000);
    f.weapon_kind = campaign_mode && (!campaign_armed || player_vehicle >= 0) ? -1 : (int)weapon.kind;   /* no weapon until the cryo tube tutorial ends: OpenCE's "empty" weapon HUD */
    f.mag = weapon.mag;
    f.mag_capacity = weapon_mag_capacity(&weapon);
    f.reserve = weapon.reserve;
    f.reloading = weapon.reload_t > 0;
    f.can_fire = !f.reloading && weapon.cooldown <= 0 && weapon.mag > 0;
    f.trigger_held = hud_trigger;
    f.throw_held = hud_throw;
    f.shield = campaign_mode ? gameplay.player.shield / 100.0f : 1.0f;
    f.health = campaign_mode ? gameplay.player.health / 100.0f : 1.0f;
    f.dead = campaign_mode && gameplay.player.dead;
    f.light_on = flashlight_meter(&flash);   /* hud_unit.c:879: the aux meter shows once integrated_light_power == 1 */
    f.shield_charging =campaign_mode && !gameplay.player.dead && gameplay.player.hurt_delay <= 0.0f && gameplay.player.shield < 100.0f;
    f.grenades = campaign_mode ? (gameplay.player.grenade_type ? gameplay.player.plasma_grenades : gameplay.player.grenades) : 0;   /* the selected type's count */
    f.grenade_type = campaign_mode ? gameplay.player.grenade_type : 0;
    f.zoom_level = zoom_level;
    f.motion_sensor = campaign_mode;
    memcpy(f.eye, cam, sizeof(f.eye)); memcpy(f.right, right_axis, sizeof(f.right));
    memcpy(f.forward, fwd_axis, sizeof(f.forward)); memcpy(f.up, up_axis, sizeof(f.up));
    f.yaw = yaw;
    f.focal = focal;
    if (campaign_mode) {   /* motion sensor units: the actors' body centres, enemies and friends */
        static float unit_pos[GP_MAX_ACTORS][3];
        static uint8_t unit_flag[GP_MAX_ACTORS];
        for (int i = 0; i < GP_MAX_ACTORS; i++) {
            const gameplay_actor_t *a = &gameplay.actors[i];
            unit_flag[i] = 0;
            if (!a->occupied || a->state == GP_DEAD) continue;
            unit_pos[i][0] = a->pos[0]; unit_pos[i][1] = a->pos[1]; unit_pos[i][2] = a->pos[2] + a->height * 0.5f;
            /* interface/motion_sensor.c:901 (the unit blip type): game_team_is_enemy(unit->object.owner_team_index, the local player's team) picks the enemy blip */
            unit_flag[i] = HUD_UNIT_VALID | (faction_hostile_to_player(a->faction) ? HUD_UNIT_ENEMY : 0) |
                           (a->state == GP_ATTACK ? HUD_UNIT_FIRING : 0);
        }
        f.unit_count = GP_MAX_ACTORS; f.unit_pos = unit_pos; f.unit_flags = unit_flag;
        if (gameplay.player.hit_serial != last_hit_serial) {   /* player_effects.c:1282: the damage arrows */
            last_hit_serial = gameplay.player.hit_serial;
            hud_game_hit(f.ticks, gameplay.player.hit_source, cam, right_axis, fwd_axis, up_axis);
        }
        /* hud_update_nav_point_local_player (hud_nav_points.c:975): flag nav points to the cutscene flag position plus the script's z
         * offset; hud_get_nav_point_render_type (:639) is occluded when a line-of-sight test from the head hits anything. The hit test
         * has no target object for a flag, and stops 0.5% short so a flag lying on the floor does not occlude itself (hypothesis).
         * An object nav point (CAMP_NAV_OBJECT) sits at the object's bounding sphere centre (nav_object_position); OpenCE does not count a hit on
         * the referenced object itself as occlusion (:661-663), and coll_trace here sees the level and its scenery, not the vehicles, so the
         * same trace answers it. Departure: OpenCE deletes the nav point once its object is gone or dead (:1026-1031); a point whose object
         * is not in the vehicle table now is skipped for the frame and kept (a vehicle can be evicted or still absent after a checkpoint
         * restore), a30's scripts all deactivate their object points themselves. */
        for (int i = 0; i < CAMPAIGN_MAX_NAV && f.nav_count < HUD_MAX_NAV && f.visible; i++) {   /* dead: no nav points (hud.c:1438-1445), so no line-of-sight traces either */
            const campaign_nav_t *nav = &campaign.state.nav[i];
            float where[3];
            if (!nav->used) continue;
            if (nav->flag & CAMP_NAV_OBJECT) {
                if (!nav_object_position(nav->flag & ~CAMP_NAV_OBJECT, where)) continue;
            } else {
                if (nav->flag >= campaign.point_count) continue;
                memcpy(where, campaign.points[nav->flag].pos, sizeof(where));
            }
            hud_nav_point_t *np = &f.nav[f.nav_count++];
            coll_trace_t los;
            memcpy(np->pos, where, sizeof(np->pos));
            np->pos[2] += nav->z;
            np->arrow = (int)nav->arrow;
            np->occluded = coll_trace(cam, np->pos, 0.0f, &los) && los.fraction < 0.995f;
        }
        if (campaign.state.help_show && campaign.state.help_message >= 0) hud_game_help_message(campaign.state.help_message);
        else if (objective_banner_index >= 0 && f.ticks < objective_banner_until) hud_game_help_message(objective_banner_index);
        else hud_game_help(NULL);
        hud_game_help_flash(campaign.state.help_flash && campaign.state.help_show, f.ticks);
    }
    f.autoaim_level = aim_has ? aim_cur.autoaim : 0.0f;
    f.target_distance = aim_has ? aim_cur.distance * 3.048f : 0.0f;   /* world units to metres */
    f.target_height = aim_has ? (aim_cur.position[2] - cam[2]) * 3.048f : 0.0f;
    hud_game_frame(&f);
}

static int video_option(int value, int count, int fallback) { return value >= 0 && value < count ? value : fallback; }

/* The VIDEO options that cost no VRAM: widescreen, HUD margin and the Dreamcast performance options (draw distance, object
 * detail, particles, flashlight on objects, detail distance, bump distance). Level start and every resume; NULL = the defaults. */
static void video_apply_options(const video_t *video) {
    xsq = video && video->widescreen ? 0.75f : 1.0f;
    hud_game_set_margin(video ? video->hud_margin : HUD_MARGIN_DEFAULT);
    hud_set_aspect(xsq);
    scenery_option = video_option(video ? video->draw_distance : -1, VIDEO_DRAW_COUNT, VIDEO_DRAW_DEFAULT);
    draw_scale = video_draw_scale[scenery_option];
    far_gameplay = map_far * draw_scale;
    model_far = MODEL_FAR_BASE * draw_scale;
    card_far = CARD_FAR_BASE * draw_scale;
    object_detail = &impostor_detail_levels[video_option(video ? video->object_detail : -1, IMPOSTOR_DETAIL_LEVELS,
                                                         IMPOSTOR_DETAIL_LEVELS - 1)];
    hero_tier = (unsigned)(object_detail - impostor_detail_levels);   /* Performance lod0, Balanced / Fidelity / Xtreme the Chief's and the hands' tiers */
    draw_tier = hero_tier;
    env_refl = video_option(video ? video->reflection_environment : -1, VIDEO_REFL_LEVELS, VIDEO_REFL_MEDIUM);
    vehicle_refl = video_option(video ? video->reflection_vehicles : -1, VIDEO_REFL_LEVELS, VIDEO_REFL_MEDIUM);
    armour_refl = video_option(video ? video->reflection_armour : -1, VIDEO_REFL_LEVELS, VIDEO_REFL_MEDIUM);
    /* ARMOUR REFLECTIONS is the Chief's reflection mesh level (env_levels.h): BASIC = ENV_LEVEL_VISOR (base visor), MEDIUM = ENV_LEVEL_TESS (4x),
     * FULL = ENV_LEVEL_FULL (16x and the armour); the presets keep the old OBJECT DETAIL mapping (Performance base, Balanced 4x, Fidelity full). */
    env_level = armour_refl == VIDEO_REFL_OFF ? ENV_LEVEL_VISOR : (unsigned)armour_refl;
    particle_cap = (unsigned)video_particle_cap[video_option(video ? video->particles : -1, VIDEO_PARTICLE_COUNT,
                                                             VIDEO_PARTICLE_DEFAULT)];
    fx_set_cap(&fx_pool, particle_cap);
    matfx_set_tier(video_option(video ? video->particles : -1, VIDEO_PARTICLE_COUNT, VIDEO_PARTICLE_DEFAULT));   /* who makes splashes / tyre slip (matfx.h) */
    att_tier = video_option(video ? video->particles : -1, VIDEO_PARTICLE_COUNT, VIDEO_PARTICLE_DEFAULT);   /* attachment emitters (att_update) */
    /* scorches: Xtreme (index 3) keeps Fidelity's 128 (FX_DECAL_QUALITY_COUNT 3) */
    decal_quality = video_option(video ? video->particles : -1, VIDEO_PARTICLE_COUNT, 1);
    if (decal_quality >= FX_DECAL_QUALITY_COUNT) decal_quality = FX_DECAL_QUALITY_COUNT - 1;
    fx_set_decal_quality(&fx_pool, decal_quality);
    flash_objects = video ? video->flash_objects != 0 : 1;
    flash_models = flash_objects;
    armour_detail = video ? video->armour_detail != 0 : 1;
    surf_layers = video && video_preset_of(video) == VIDEO_PRESET_PERFORMANCE ? 1 : 2;   /* beach surf: one layer on Performance */
    tex_cap_on = video && video_preset_of(video) == VIDEO_PRESET_PERFORMANCE;   /* 128 px actors + landscape, performance only (texcap.h) */
    detail_far = video_detail_distance[video_option(video ? video->detail_distance : -1, VIDEO_DETAIL_DISTANCE_COUNT,
                                                    VIDEO_DETAIL_DISTANCE_DEFAULT)];
    bump_far = video_bump_distance[video_option(video ? video->bump_distance : -1, VIDEO_BUMP_DISTANCE_COUNT,
                                                VIDEO_BUMP_DISTANCE_DEFAULT)];
    object_far = video_object_distance[video_option(video ? video->object_distance : -1, VIDEO_OBJECT_DISTANCE_COUNT,
                                                    VIDEO_OBJECT_DISTANCE_DEFAULT)];   /* 0 = the far clip (object_reach) */
    object_lighting_mode = video_option(video ? video->object_lighting : -1, VIDEO_LIGHTING_COUNT, VIDEO_LIGHTING_DEFAULT);
    {
        int s = video_option(video ? video->object_shadows : -1, VIDEO_SHADOW_COUNT, VIDEO_SHADOW_DEFAULT);
        shadow_cap = (unsigned)video_shadow_cap[s];
        shadow_cast = video_shadow_cast[s];
        shadow_volume_mode = video_shadow_volume[s];
        shadow_hero_cap = video_shadow_heroes[s];
        shadow_hero_seated = video_shadow_seated[s];
        shadow_mod_cmd = shadow_mod_on && shadow_volume_mode ? PVR_TA_CMD_MODIFIER : 0;   /* no modifier list since the level started: the discs */
    }
    reflection_far = video_reflection_distance[video_option(video ? video->reflection_distance : -1, VIDEO_REFLECTION_DISTANCE_COUNT,
                                                            VIDEO_REFLECTION_DISTANCE_DEFAULT)];
    matcap_cap = 1e30f;   /* the matcap budget's reach starts again from the new mode / distance */
}

/* The 3D resolution is the video mode: index 0 is 320x240 (the video hardware doubles the pixels), 1 is 640x480. Everything, HUD
 * included, draws in the mode's pixels; the world through rscale, the 640x480 HUD code through hud_scale. A change applies when
 * the next level or cutscene starts (the PVR is re-initialised), not from the pause menu. */
static int video_low(const video_t *video) {
    return video && video->res_index == 0;
}

static void video_setup_target(const video_t *video) {
    rscale = screen_low ? 0.5f : 1.0f;
    hud_scale = rscale;
    fsaa_x = screen_fsaa ? 2.0f : 1.0f;   /* the PVR set-up level_pvr_start made, not the menu's current choice (it applies on reload) */
    rscale_x = rscale * fsaa_x;
    hud_scale_x = hud_scale * fsaa_x;
    (void)video;
}

/* Level PVR set-up and tear-down: the video mode first (pvr_shutdown before vid_set_mode), then the PVR. */
static void level_pvr_start(const video_t *video) {
    pvr_shutdown();
    screen_low = video_low(video);
    screen_fsaa = video && video->anti_aliasing == VIDEO_AA_2X;
    vid_set_mode(screen_low ? DM_320x240 : DM_640x480, PM_RGB565);
    /* Shadow volumes (draw_shadow_volumes): OBJECT SHADOWS 16 CAST / 16 VOLUME open the opaque modifier list with 8 word bins (the smallest; KOS
     * examples/dreamcast/pvr/cheap_shadow). VRAM: bin bytes x tiles x (1 + opb_overflow_count), x2 in the texture pool's 64-bit view (pvr_buffers.c):
     * 640x480 AA 2X 600 tiles = 262 KB, 640x480 300 tiles = 131 KB, 320x240 AA 2X 160 tiles = 70 KB. Logged below, VERBOSE VOL row. */
    {
        const int sv = video ? video_shadow_volume[video_option(video->object_shadows, VIDEO_SHADOW_COUNT, VIDEO_SHADOW_DEFAULT)] : 0;
        pvr_init_params_t p = screen_fsaa ? level_pvr_fsaa : level_pvr;
        if (sv) p.opb_sizes[PVR_LIST_OP_MOD] = PVR_BINSIZE_8;
        pvr_init(&p);
        shadow_mod_on = (uint8_t)(sv != 0);
        const uint32_t tw = (screen_low ? 320u : 640u) / 32u * (screen_fsaa ? 2u : 1u), th = screen_low ? 8u : 15u;   /* 240 rounds up to 256 */
        shadow_mod_kb = sv ? tw * th * 32u * (1u + (uint32_t)p.opb_overflow_count) * 2u / 1024u : 0;
        if (sv) printf("PVR: OP_MOD list on (shadow volumes), 8 word bins: %lu KB of texture RAM\n", (unsigned long)shadow_mod_kb);
    }
    shadow_tex_forget();
    sun_tex_forget();
    matcap_tex_forget();
    vram_pool = pvr_mem_available();
    fog_sent_valid = 0;   /* the fog registers are set again on the first frame */
    fog_state.valid = 0;
    /* The texture pool KOS leaves after both TA banks (vertex + OPBs x (1 + overflow) + tile matrix + frame buffer, x2 for the
     * 64-bit texture view): the number the VRAM budget work measures against, per video mode. */
    printf("PVR: %s%s, %lu KB vertex buffer x2, %lu KB texture RAM free after init\n", screen_low ? "320x240" : "640x480",
           screen_fsaa ? " AA 2X" : "",
           (unsigned long)(level_pvr.vertex_buf_size / 1024), (unsigned long)(pvr_mem_available() / 1024));
}

static void menu_pvr_start(void) {
    pvr_shutdown();
    screen_low = screen_fsaa = 0;
    rscale = hud_scale = rscale_x = hud_scale_x = fsaa_x = 1.0f;
    vid_set_mode(DM_640x480, PM_RGB565);
    pvr_init_defaults();
    shadow_mod_on = 0;   /* KOS defaults: no modifier list */
    shadow_mod_cmd = prim_mod_cmd = mod_vertex_charge = 0;
    shadow_tex_forget();
    sun_tex_forget();
    matcap_tex_forget();
    fog_sent_valid = 0;
}

static void video_setup(const video_t *video) {
    video_setup_target(video);
    video_apply_options(video);
}

/* Opens the first list of a scene and books the time as PVR wait. KOS pvr_scene.c pvr_start_ta_rendering: the first
 * pvr_list_begin after a pvr_scene_begin* waits in pvr_wait_ready until the previous scene's render has STARTED (the TA bank
 * it fed is then free to refill). With vbuf_doublebuf_disabled it also waited in pvr_wait_render_done for that render to
 * FINISH (7.5-10 ms per frame, Boot B); level_pvr now double buffers, so only the first wait remains. */
static void scene_first_list(pvr_list_t list) {
    uint64_t t = timer_us_gettime64();
    PROFILE_JOB(FP_WAIT, pvr_list_begin(list));
    prof_wait_us += (uint32_t)(timer_us_gettime64() - t);
}

/* GPU time of the render that finished last (KOS pvr_misc.c: rnd_last_time is stamped at RENDERDONE), 0 if unknown. */
static uint64_t last_render_ns(void) {
    pvr_stats_t s;
    return pvr_get_stats(&s) == 0 && s.rnd_last_time < 1000000000ULL ? s.rnd_last_time : 0;
}

/* Before VRAM is freed or the PVR shut down. KOS pvr_wait_ready waits until the last submitted scene has started rendering
 * (pvr_irq.c clears ta_busy at render start, PROFILING.md); pvr_wait_render_done then waits for that render to finish. With the
 * vertex buffer double buffered the CPU runs a frame ahead of the GPU, so without both waits a freed texture could still be read
 * by the in-flight render (and be reused by the next upload). Both return at once when nothing is pending. */
static void render_drain(void) {
    pvr_wait_ready();
    pvr_wait_render_done();
}

static void frame_counters_reset(void) {
    if (show_stats == STATS_ASSETS) asset_stats_clear(&asset_stats);
    frame_triangles = 0;
    frame_vertices = 0;
    frame_chunks = 0;
    frame_transforms = 0;frame_detail_chunks = 0;frame_budget_start = prof_budget_hits;
    frame_upload_us = 0;
    /* the sim ran before this render: snapshot and clear its counters, and the culling counters of the render before */
    perf_counters_read_reset(&perf_frame);
    coll_stats_read_reset(&coll_frame);
    amove_frame_read_reset(&amove_f);
    cull_walks_f = portal_walks;cull_ovf_f = prof_portal_overruns;cull_rej_f = prof_rect_rejected;
    cull_byp_f = prof_rect_bypassed;cull_clip_f = prof_clip_emit;cone_skipped_f = prof_cone_skipped;prof_cone_skipped = 0;occluded_f = prof_occluded;prof_occluded = 0;
    prof_portal_overruns = prof_rect_rejected = prof_rect_bypassed = prof_clip_emit = 0;
    sim_ai_f = prof_ai_ticks;prof_ai_ticks = 0;
    sim_gp_f = gameplay.tick - prof_gp_tick_last;prof_gp_tick_last = gameplay.tick;
    for(int i=0;i<5;i++) { fx_us_f[i] = prof_fx_us[i];prof_fx_us[i] = 0; }
    refl_us_f = prof_refl_us; prof_refl_us = 0;
    mc_wall_f = prof_mc_wall; mc_obj_f = prof_mc_obj; prof_mc_wall = prof_mc_obj = 0;
    hero_detail_f = prof_hero_detail; prof_hero_detail = 0;
    for(int i=0;i<3;i++) { mod_us_f[i] = prof_mod_us[i];mod_vtx_f[i] = prof_mod_vtx[i];prof_mod_us[i] = prof_mod_vtx[i] = 0; }
    part_f[0] = prof_part_vtx_us;part_f[1] = prof_part_tri_us;part_f[2] = prof_parts;part_f[3] = prof_part_tris;
    prof_part_vtx_us = prof_part_tri_us = prof_parts = prof_part_tris = 0;
    memcpy(pcull_f, prof_pcull, sizeof(pcull_f));memset(prof_pcull, 0, sizeof(prof_pcull));
    hud_game_profile(hud_prof_f, &hud_pips_f);
}

static int chunk_key_cmp(const void *a, const void *b) {
    float d = ((const chunk_key_t *)a)->d - ((const chunk_key_t *)b)->d;
    return d < 0 ? -1 : d > 0;
}

/* The chunks that can be seen this frame (cluster visible, inside the view), nearest first. */
static void build_chunk_order(void) {
    chunk_order_count = 0;
    door_leak_chunks = 0;
    uint32_t group_tested = 0xFFFFFFFFu;
    int group_visible = 0;
    for (uint32_t i = 0; i < counts[2]; i++) {
        const bsp_chunk *c = &chunks[i];
        int wanted, leak = 0;
        const uint64_t gate = chunk_gate && door_gate_seen ? chunk_gate[i] & door_gate_seen : 0;
        if (chunk_owner) {   /* any visible owner cluster */
            const uint32_t *own = chunk_owner[i];
            wanted = ((own[0] & vis_bits[0]) | (own[1] & vis_bits[1]) | (own[2] & vis_bits[2]) | (own[3] & vis_bits[3]) |
                      (own[4] & vis_bits[4]) | (own[5] & vis_bits[5]) | (own[6] & vis_bits[6]) | (own[7] & vis_bits[7])) != 0;
            if (!wanted && gate)   /* the flood dropped it, a gated portal's leak rule keeps it while the home PVS still lists one of its clusters */
                leak = ((own[0] & vis_pvs_bits[0]) | (own[1] & vis_pvs_bits[1]) | (own[2] & vis_pvs_bits[2]) | (own[3] & vis_pvs_bits[3]) |
                        (own[4] & vis_pvs_bits[4]) | (own[5] & vis_pvs_bits[5]) | (own[6] & vis_pvs_bits[6]) | (own[7] & vis_pvs_bits[7])) != 0;
        } else {
            wanted = visible[c->cluster];
            if (!wanted && gate) leak = vis_pvs_bits[c->cluster >> 5] >> (c->cluster & 31) & 1;
        }
        if (!wanted && !leak)
            continue;
        if (chunk_cone && bsp_wound && chunk_cone[i][3] >= 0.0f) {   /* every triangle faces away from the eye: (e - p) . n <= 0 for all */
            const float *k = chunk_cone[i];
            shz_vec3_t ax = shz_vec3_init(k[0], k[1], k[2]), e = shz_vec3_init(cam[0], cam[1], cam[2]);
            float dist = shz_vec3_magnitude(shz_vec3_sub(e, shz_vec3_init(k[5], k[6], k[7])));
            if (shz_vec3_dot(e, ax) - k[4] < -(dist + k[8]) * k[3] - 1e-3f) { prof_cone_skipped++; continue; }
        }
        if (chunk_group_first) {   /* one box test per cell group, the box the cell had before the facing split */
            uint32_t g = chunk_group_first[i];
            if (g != group_tested) {
                bsp_chunk box = chunks[g];
                memcpy(box.lo, group_box[g], 12); memcpy(box.hi, group_box[g] + 3, 12);
                group_tested = g;
                group_visible = chunk_in_view(&box, g, group_gate && door_gate_seen && (group_gate[g] & door_gate_seen) != 0);
            }
            if (!group_visible)
                continue;
        } else if (!chunk_in_view(c, i, gate != 0))
            continue;
        door_leak_chunks += leak;
        /* distance to the nearest point of the box, not its centre: a big floor under the eye has a far centre, sorted last it was
         * the first thing dropped when the budget ran out */
        float d[3];
        for (int k = 0; k < 3; k++)
            d[k] = cam[k] < c->lo[k] ? c->lo[k] - cam[k] : cam[k] > c->hi[k] ? cam[k] - c->hi[k] : 0.0f;
        chunk_order[chunk_order_count].d = shz_vec3_magnitude_sqr(shz_vec3_init(d[0],d[1],d[2]));
        chunk_order[chunk_order_count++].i = (uint16_t)i;
    }
    qsort(chunk_order, chunk_order_count, sizeof(chunk_key_t), chunk_key_cmp);
}

static void space_quad(const pvr_poly_hdr_t *header, float y0, float y1, float z,
                       float u0, float v0, float u1, float v1, uint32_t color) {
    float w = 640.0f * rscale_x;
    pvr_vertex_t v = { 0 };
    v.argb = color;
    v.z = z;
    pvr_prim(header, sizeof(*header));
    v.flags = PVR_CMD_VERTEX; v.x = 0; v.y = y0 * rscale; v.u = u0; v.v = v0; pvr_prim(&v, sizeof(v));
    v.x = w; v.u = u1; pvr_prim(&v, sizeof(v));
    v.x = 0; v.y = y1 * rscale; v.u = u0; v.v = v1; pvr_prim(&v, sizeof(v));
    v.flags = PVR_CMD_VERTEX_EOL; v.x = w; v.u = u1; pvr_prim(&v, sizeof(v));
}

static void gsky_draw(int blended);

static void draw_space_backdrop(void) {
    if (map_current() != MAP_A10) { gsky_draw(0); return; }   /* any other map: its own sky model */
    if (sky_index < 0 || (space_nebula < 0 && space_stars < 0) || sky_mesh_backdrop()) return;
    /* fallback without the sky model: a screen-space strip scrolled by the view */
    float u = yaw * (1.0f / 6.2831853f);
    float v = pitch * 0.12f;
    int entry = space_nebula >= 0 ? space_nebula : space_stars;
    space_quad(&textures[entry].op, 0, 480, 1e-12f, u, v, u + 1, v + 1, 0xffffffff);
}

static void draw_space_detail(void) {
    if (map_current() != MAP_A10) { gsky_draw(1); return; }
    if (sky_index < 0 || sky_mesh_detail()) return;
    /* Additive black pixels disappear; far depth keeps sky behind Halo and PoA. */
    float u = yaw * (1.0f / 6.2831853f);
    float v = pitch * 0.12f;
    if (space_nebula >= 0 && space_stars >= 0)
        space_quad(&space_stars_header, 0, 480, 2e-12f, u, v, u + 1, v + 1, 0xffd0e4ff);
    if (space_galaxy >= 0)
        space_quad(&space_galaxy_header, 160 - pitch * 45, 320 - pitch * 45,
                   3e-12f, u, 0, u + 1, 1, 0xffc0dfff);
}

/* The two planet cards are geometry in Halo's sky_x10 model, rather than BSP
 * surfaces.  Rotate with the camera but do not translate: sky stays distant.
 * Their source bitmaps carry the planet edge in alpha. */
static const float sky_planet_vertices[2][4][5] = {
    {
        { .566243231f,-.173471645f, .749172211f,.005038527f,.002288888f },
        {-.122562259f,-.874873936f, .459380299f,.994738072f,.002288888f },
        { .801846862f, .000910516f,-.232905105f,.003554310f,.993285928f },
        { .113041751f,-.700491965f,-.522697151f,.994777130f,.994750816f }
    },
    {
        {-.251921177f,.185136497f,.124711171f,.005038527f,.002288888f },
        {-.209734797f,.212489754f,.157597288f,.994738072f,.002288888f },
        {-.240818039f,.222739995f,.079191096f,.003554310f,.993285928f },
        {-.198631659f,.250093281f,.112077229f,.994777130f,.994750816f }
    }
};

/* OpenCE render_sky.c render_sky: the sky is its model (sky 0 sky\space\space, sky 1 sky\sky_x10\sky_x10), its nodes at the
 * camera position and drawn before the objects, so it turns with the view. The port keeps the model's star sphere and galaxy
 * band (regions 01.space, 02.galaxy) from models.pak at unit radius, rotated by the camera axes and never translated. */
#define SKY_MAX_VERTICES 288
#define SKY_MAX_INDICES 1536   /* a10 skies: 199 vertices, 1008 indices */
typedef struct {
    uint16_t sphere, galaxy;                 /* index counts: sphere first, then the band */
    float v[SKY_MAX_VERTICES][5];            /* unit-radius position, u v (with the model's base map scale) */
    uint16_t idx[SKY_MAX_INDICES];
} sky_mesh_t;
static sky_mesh_t sky_mesh[2];

static void load_sky_mesh(int sky, const char *name) {
    sky_mesh_ready[sky] = 0;
    if (!model_pak || !model_index) return;
    uint32_t k = find_tag(model_index, model_index_count, name);
    if (k == model_index_count) return;
    uint32_t size = model_index[k * 3 + 2];
    uint8_t *d = malloc(size);
    if (!d || !loading_read(model_pak, model_index[k * 3 + 1], d, size) || size < 72 || memcmp(d, "DCMD", 4)) { free(d); return; }
    uint16_t h[8];
    uint32_t off[9], vcount;
    float us, vs;
    memcpy(h, d + 4, 16); memcpy(&vcount, d + 20, 4); memcpy(&us, d + 28, 4); memcpy(&vs, d + 32, 4); memcpy(off, d + 36, 36);
    sky_mesh_t *s = &sky_mesh[sky];
    unsigned nv = 0, ni = 0;
    float radius = 0;
    s->sphere = s->galaxy = 0;
    for (int want = 0; want < 2; want++)
        for (unsigned r = 0; r < h[2]; r++) {
            const uint8_t *region = d + off[1] + r * 40;
            if (!strstr((const char *)region, want ? "galaxy" : "space")) continue;
            uint16_t first_perm;
            int16_t g;
            memcpy(&first_perm, region + 32, 2);
            if (first_perm >= h[3]) continue;
            memcpy(&g, d + off[2] + first_perm * 48 + 32, 2);
            if (g < 0 || g >= h[5]) continue;
            uint16_t first_part, part_count;
            memcpy(&first_part, d + off[5] + g * 8, 2);
            memcpy(&part_count, d + off[5] + g * 8 + 2, 2);
            for (unsigned q = 0; q < part_count && first_part + q < h[6]; q++) {
                uint32_t p[4];
                memcpy(p, d + off[6] + (first_part + q) * 40 + 4, 16);   /* first vertex, count, first index, count */
                if (p[0] + p[1] > vcount || nv + p[1] > SKY_MAX_VERTICES || ni + p[3] > SKY_MAX_INDICES) continue;
                for (uint32_t i = 0; i < p[1]; i++) {
                    const uint8_t *src = d + off[7] + (p[0] + i) * 24;
                    int16_t uv[2];
                    memcpy(s->v[nv + i], src, 12);
                    memcpy(uv, src + 16, 4);
                    s->v[nv + i][3] = uv[0] * (us / 32767.0f);
                    s->v[nv + i][4] = uv[1] * (vs / 32767.0f);
                    float l = shz_sqrtf(shz_vec3_dot(shz_vec3_init(s->v[nv + i][0], s->v[nv + i][1], s->v[nv + i][2]),
                                                     shz_vec3_init(s->v[nv + i][0], s->v[nv + i][1], s->v[nv + i][2])));
                    if (!want && l > radius) radius = l;
                }
                const uint16_t *src = (const uint16_t *)(d + off[8]) + p[2];
                for (uint32_t i = 0; i + 2 < p[3]; i += 3)
                    if (src[i] < p[1] && src[i + 1] < p[1] && src[i + 2] < p[1])
                        for (int c = 0; c < 3; c++) s->idx[ni++] = (uint16_t)(nv + src[i + c]);
                nv += p[1];
            }
            if (want) s->galaxy = (uint16_t)(ni - s->sphere); else s->sphere = (uint16_t)ni;
        }
    free(d);
    if (!s->sphere || radius <= 0) return;
    for (unsigned i = 0; i < nv; i++)
        for (int c = 0; c < 3; c++) s->v[i][c] /= radius;
    sky_mesh_ready[sky] = 1;
}

/* One already clipped sky triangle to the TA. */
static void space_emit(const float *a, const float *b, const float *c, uint32_t argb, float depth) {
    const float *corners[3] = { a, b, c };
    for (int k = 0; k < 3; k++) {
        const float *v = corners[k];
        float inv = shz_invf_fsrra(v[2]);
        pvr_vertex_t *out = pvr_dr_target();
        out->flags = k == 2 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        out->argb = argb ? argb : pack_rgb(0xff000000u, v[5], v[6], v[7]);   /* 0: the vertex's own colour (a sky ring sheen, gsky) */
        out->oargb = 0;
        out->x = (320.0f + v[0] * inv * focal * xsq) * rscale_x;
        out->y = (240.0f - v[1] * inv * focal) * rscale;
        /* PVR uses reciprocal depth for BOTH visibility and UV perspective.
         * A constant makes the card affine (warps at its diagonal). Scale
         * all reciprocals equally: preserve UVs, keep sky behind space
         * models. With z >= .001, sky reciprocal depth stays <= 1e-6. */
        out->z = inv * depth;
        out->u = v[3]; out->v = v[4];
        pvr_dr_commit(out);
    }
}

static void space_planet_triangle(const float *a, const float *b, const float *c, uint32_t argb, float depth) {
    /* Outcodes against the near plane and the four sides: all three corners outside one half space is out (the chain below would clip
     * it to nothing), none outside any is in whole (the chain would return it unchanged, in order). Half spaces are linear, so this holds
     * for corners behind the eye too. */
    {
        const float *tri[3] = { a, b, c };
        unsigned oc[3];
        for (int k = 0; k < 3; k++) {
            float x = tri[k][0], y = tri[k][1], z = tri[k][2];
            oc[k] = (z < .001f) | ((x < -frustum_x * z) << 1) | ((x > frustum_x * z) << 2) | ((y < -frustum_y * z) << 3) | ((y > frustum_y * z) << 4);
        }
        if (oc[0] & oc[1] & oc[2]) return;
        if (!(oc[0] | oc[1] | oc[2])) { space_emit(a, b, c, argb, depth); return; }
    }
    const float *in[3] = { a, b, c };
    float poly[8][XF_STRIDE], tmp[8][XF_STRIDE];
    int count = 0;
    const float *last = in[2];
    /* A Threshold corner starts behind the opening camera.  Clip it before
     * dividing by depth, or the planet stretches across the screen. */
    for (int j = 0; j < 3; j++) {
        const float *cur = in[j];
        int old_in = last[2] >= .001f, new_in = cur[2] >= .001f;
        if (old_in != new_in) {
            float t = (.001f - last[2]) * shz_invf(cur[2] - last[2]);
            for (int k = 0; k < XF_STRIDE; k++)
                poly[count][k] = last[k] + (cur[k] - last[k]) * t;
            poly[count++][2] = .001f;
        }
        if (new_in) memcpy(poly[count++], cur, XF_STRIDE * sizeof(float));
        last = cur;
    }
    if (count < 3) return;
    count = clip_side(poly, count, tmp, 0,  1.0f, frustum_x);
    if (count < 3) return;
    count = clip_side(tmp, count, poly, 0, -1.0f, frustum_x);
    if (count < 3) return;
    count = clip_side(poly, count, tmp, 1,  1.0f, frustum_y);
    if (count < 3) return;
    count = clip_side(tmp, count, poly, 1, -1.0f, frustum_y);
    if (count < 3) return;
    for (int i = 1; i + 1 < count; i++)
        space_emit(poly[0], poly[i], poly[i + 1], argb, depth);
}

static void draw_space_planets(void) {
    if (sky_index < 0) return;
    const int planet[2] = { space_threshold, space_basis };
    for (int p = 0; p < 2; p++) {
        if (planet[p] < 0) continue;
        float v[4][XF_STRIDE] = { 0 };
        for (int i = 0; i < 4; i++) {
            const float *s = sky_planet_vertices[p][i];
            for (int k = 0; k < 3; k++) {
                const float *axis = k == 0 ? right_axis : k == 1 ? up_axis : fwd_axis;
                /* Source sky\space planet cards are sky_x10 rotated +90 degrees. */
                float x = sky_index == 0 ? -s[1] : s[0];
                float y = sky_index == 0 ? s[0] : s[1];
                v[i][k] = x * axis[0] + y * axis[1] + s[2] * axis[2];
            }
            v[i][3] = s[3]; v[i][4] = s[4];
        }
        pvr_prim(&textures[planet[p]].tr, sizeof(textures[planet[p]].tr));
        space_planet_triangle(v[0], v[1], v[2], 0xffffffff, 1e-9f);
        space_planet_triangle(v[2], v[1], v[3], 0xffffffff, 1e-9f);
    }
}

/* One shader layer over the sky mesh: camera rotation only, map scale (us, vs) on the model UVs. Depth is depth / view z;
 * unit radius keeps it under 1e-9 / z, so the layers stay behind the planet cards and every object. */
static void sky_layer(const sky_mesh_t *s, unsigned first, unsigned count, const pvr_poly_hdr_t *header,
                      float us, float vs, uint32_t argb, float depth) {
    static float xv[SKY_MAX_VERTICES][XF_STRIDE];
    static uint8_t done[SKY_MAX_VERTICES];
    memset(done, 0, sizeof(done));
    pvr_prim(header, sizeof(*header));
    for (unsigned t = first; t + 2 < first + count; t += 3) {
        for (int c = 0; c < 3; c++) {
            unsigned i = s->idx[t + c];
            if (done[i]) continue;
            done[i] = 1;
            for (int k = 0; k < 3; k++) {
                const float *axis = k == 0 ? right_axis : k == 1 ? up_axis : fwd_axis;
                xv[i][k] = s->v[i][0] * axis[0] + s->v[i][1] * axis[1] + s->v[i][2] * axis[2];
            }
            xv[i][3] = s->v[i][3] * us;
            xv[i][4] = s->v[i][4] * vs;
        }
        const float *a = xv[s->idx[t]], *b = xv[s->idx[t + 1]], *c = xv[s->idx[t + 2]];
        if (a[2] < .001f && b[2] < .001f && c[2] < .001f) continue;   /* behind the eye */
        space_planet_triangle(a, b, c, argb, depth);
    }
}

/* sky\sky_x10\shaders\space (chicago): star mask x3 multiply, stars x16 x10 add, nebula x1 add. sky\space\shaders\space: star
 * mask x3, stars x16 x10. The port draws the nebula opaque (else the stars), the stars added over it, and leaves out the mask. */
static int sky_mesh_backdrop(void) {
    if (sky_index < 0 || sky_index > 1 || !sky_mesh_ready[sky_index]) return 0;
    const sky_mesh_t *s = &sky_mesh[sky_index];
    if (space_nebula < 0 && space_stars < 0) return 1;
    if (space_nebula >= 0)
        sky_layer(s, 0, s->sphere, &textures[space_nebula].op, 1, 1, 0xffffffff, 1e-12f);
    else
        sky_layer(s, 0, s->sphere, &textures[space_stars].op, 16, 10, 0xffffffff, 1e-12f);
    return 1;
}

/* Any map but a10 (docs/MAPS.md): OpenCE render_sky.c draws the sky's model at the camera, before the world, so it turns with the
 * view and never moves. The port loads the current cluster's sky model (map.bin skies) from models.pak: every region's best
 * geometry, each part with its shader's base map (convert_models.py), scaled to unit radius; opaque parts go on the opaque list
 * first, alpha / additive parts on the translucent list, each later region in front of the earlier ones (00.sky, then land,
 * clouds, rings...). One sky resident; it reloads when the cluster's sky changes. */
#define GSKY_MAX_PARTS 48
#define SKY_COMPOSITE_BASE 0x80   /* convert_bsp.py: the bitmaps.pak data index of a sky cloud composite is this + the picture's map scale */
typedef struct { pvr_poly_hdr_t hdr; int entry; uint16_t first, count, v0, vn; uint8_t blended, sheen; float slide; } gsky_part_t;   /* slide: u repeats of the part's map per second (cloud drift), 0 none; v0 / vn its vertices in gsky.v */
static struct {
    int sky;
    uint16_t nv, ni, np;
    float (*v)[8];   /* unit position, uv, the sheen colour (a sky ring's vertices) */
    float (*xv)[XF_STRIDE];
    uint16_t *idx;
    gsky_part_t part[GSKY_MAX_PARTS];
} gsky = { .sky = -1 };
/* A sky stage's texture animation (texanim.h; the sky model's DCMD v3 records): per part, its record. OpenCE render_sky.c:270 draws the sky with no
 * function values (sources read 1, no fade). The stage's map scale is already in the stored uv (convert_bsp.sky_uv_scale), so the record's map
 * scale is 1. A sheen part shares its ring's vertices and has none (the ring's transform moves both). */
static texanim_rec_t gsky_ta[GSKY_MAX_PARTS];
static uint8_t gsky_ta_on[GSKY_MAX_PARTS];
static int gsky_texanim_for(const uint8_t *d, uint32_t size, uint16_t version, int shader, texanim_rec_t *out) {
    uint32_t off, count;
    if (version < 3 || size < 104) return 0;
    memcpy(&off, d + 96, 4);
    memcpy(&count, d + 100, 4);
    if (!count || off < 128 || (off & 3) || off > size || size - off < TEXANIM_MODEL_HEADER_BYTES) return 0;
    texanim_model_hdr_t hdr;
    memcpy(&hdr, d + off, sizeof(hdr));
    const uint32_t at = off + TEXANIM_MODEL_HEADER_BYTES + hdr.fn_count * OBJFUNC_RECORD_BYTES;
    if (at > size || (size - at) / TEXANIM_RECORD_BYTES < count) return 0;
    for (uint32_t i = 0; i < count; i++) {
        texanim_read(d + at + i * TEXANIM_RECORD_BYTES, out);
        if (out->index == shader && (out->flags & TEXANIM_UV)) return 1;
    }
    return 0;
}

static void gsky_free(void) {
    free(gsky.v); free(gsky.xv); free(gsky.idx);
    memset(&gsky, 0, sizeof(gsky));
    gsky.sky = -1;
}

static int gsky_uses(int entry) {
    for (unsigned i = 0; i < gsky.np; i++) if (gsky.part[i].entry == entry) return 1;
    return 0;
}

/* A sky ring's water sheen (ENV_LEVEL_SKY_RING, tools/assets/ring_sheen.py). NOT OpenCE: the sky ring is a sotr with one painted map; the user asked
 * for it (2026-10-20), fixed at the BASIC kind whatever the reflection settings. One more additive part over the ring's triangles: its mask texture
 * (bitmaps.pak data index ENV_MASK_DATA_INDEX of the record's mask tag), and per vertex the record's tints (the sky's fog colour times the x10 ring's
 * tints, converter side) through env_vertex_colour's Fresnel. The sky sits at the camera and never translates (gsky_draw), so the eye vector of a
 * vertex is fixed: the colour is baked here once, no per frame CPU. src: the part's DCMD vertices; v: its first index in gsky.v. */
static void gsky_sheen(const uint8_t *d, uint32_t rec, const uint8_t *src, unsigned v, uint32_t count, const gsky_part_t *ring) {
    uint32_t ext, mask_tag;
    memcpy(&ext, d + rec + 52, 4);
    if ((ext & 255u) != ENV_LEVEL_SKY_RING || !(mask_tag = env_record_mask_tag(ext)))
        return;
    int entry = find_entry(mask_tag, ENV_MASK_DATA_INDEX);
    gpu_texture *t = texture_for(entry);
    if (!t)
        return;
    float perp[3], para[3], pb, qb;
    memcpy(perp, d + rec + 8, 12); memcpy(&pb, d + rec + 20, 4);
    memcpy(para, d + rec + 24, 12); memcpy(&qb, d + rec + 36, 4);
    env_shade_t sh;
    env_shade_init(&sh, perp, pb, para, qb, 1.0f, 1.0f, 1.0f, 1.0f);
    for (uint32_t i = 0; i < count; i++) {
        const int8_t *n = (const int8_t *)(src + i * 24 + 12);
        const float *pos = (const float *)(src + i * 24);
        shz_vec3_t normal = shz_vec3_normalize(shz_vec3_init((float)n[0], (float)n[1], (float)n[2]));
        env_vertex_colour(normal, shz_vec3_init(-pos[0], -pos[1], -pos[2]), &sh, &gsky.v[v + i][5]);
    }
    gsky_part_t *gp = &gsky.part[gsky.np++];
    *gp = *ring;   /* the same triangles */
    gp->entry = entry;
    gp->blended = 1;
    gp->sheen = 1;
    gp->hdr = t->add_full;   /* ONE / ONE: mask x vertex colour added */
}

static void gsky_load(int sky) {
    gsky_free();
    memset(gsky_ta_on, 0, sizeof(gsky_ta_on));
    gsky.sky = sky;   /* tried: a sky that cannot load is not retried every frame */
    const map_data_t *md = map_data();
    if (sky < 0 || (unsigned)sky >= md->sky_count || md->skies[sky].model == WPN_NONE || !model_pak || !model_index) return;
    uint32_t k = 0;
    while (k < model_index_count && model_index[k * 3] != md->skies[sky].model) k++;
    if (k == model_index_count) return;
    uint32_t size = model_index[k * 3 + 2];
    uint8_t *d = malloc(size);
    /* read_at, not loading_read: this runs in play (a new cluster's sky), never with a loading screen */
    if (!d || !read_at(model_pak, model_index[k * 3 + 1], d, size) || size < 96 || memcmp(d, "DCMD", 4)) { free(d); return; }
    uint16_t h[8];
    uint32_t off[9], vcount, icount;
    float us, vs;
    memcpy(h, d + 4, 16); memcpy(&vcount, d + 20, 4); memcpy(&icount, d + 24, 4);
    memcpy(&us, d + 28, 4); memcpy(&vs, d + 32, 4); memcpy(off, d + 36, 36);
    uint32_t env_off = 0, env_count = 0;   /* the env table (load_model_env): a sky ring's invented sheen, ENV_LEVEL_SKY_RING */
    if (h[7] >= 2) { memcpy(&env_off, d + 80, 4); memcpy(&env_count, d + 84, 4); }
    if (env_count != h[4] || env_off < 96 || (env_off & 3) || env_off > size || (size - env_off) / ENV_ENTRY_BYTES < env_count) env_count = 0;
    gsky.v = malloc(vcount * sizeof(*gsky.v));
    gsky.idx = malloc((icount ? icount : 1) * sizeof(*gsky.idx));
    gsky.xv = malloc(vcount * sizeof(*gsky.xv));
    if (!gsky.v || !gsky.idx || !gsky.xv || vcount > 65535) { free(d); gsky_free(); gsky.sky = sky; return; }
    float radius = 0.0f;
    unsigned nv = 0, ni = 0;
    for (unsigned r = 0; r < h[2] && gsky.np < GSKY_MAX_PARTS; r++) {
        const uint8_t *region = d + off[1] + r * 40;
        uint16_t first_perm;
        int16_t g;
        memcpy(&first_perm, region + 32, 2);
        if (first_perm >= h[3]) continue;
        memcpy(&g, d + off[2] + first_perm * 48 + 32, 2);   /* the best geometry */
        if (g < 0 || g >= h[5]) continue;
        uint16_t first_part, part_count;
        memcpy(&first_part, d + off[5] + g * 8, 2);
        memcpy(&part_count, d + off[5] + g * 8 + 2, 2);
        for (unsigned q = 0; q < part_count && first_part + q < h[6] && gsky.np < GSKY_MAX_PARTS; q++) {
            const uint8_t *part = d + off[6] + (first_part + q) * 40;
            int16_t shader;
            uint32_t p[4];
            memcpy(&shader, part, 2);
            memcpy(p, part + 4, 16);   /* first vertex, count, first index, count */
            if (shader < 0 || shader >= h[4] || p[0] + p[1] > vcount || nv + p[1] > vcount || ni + p[3] > icount) continue;
            const uint8_t *sh = d + off[4] + shader * 16;
            uint16_t kind;
            uint32_t base;
            memcpy(&kind, sh + 6, 2); memcpy(&base, sh + 8, 4);
            /* bits 16..23 of a sky shader's base tag: the bitmaps.pak data index of its cloud composite (convert_bsp.py sky_composite,
             * tools/assets/sky_clouds.py: the cover mask times the tiled picture, baked); 0 is the tag's own map */
            int entry = base == WPN_NONE ? -1 : find_entry(base & 0xFFFFu, (int)((base >> 16) & 255u));
            gpu_texture *t = texture_for(entry);
            if (!t) continue;
            gsky_part_t *gp = &gsky.part[gsky.np];
            gp->entry = entry;
            /* bits 24..31: the seconds one repeat of the cloud picture's slide takes (convert_bsp.py sky_composite_period); the composite holds the
             * picture `scale` times (data index SKY_COMPOSITE_BASE + scale) over its uv, so it drifts 1 / (period x scale) of its width per second */
            gp->slide = 0.0f;
            if (base != WPN_NONE && (base >> 24) && ((base >> 16) & 255u) > SKY_COMPOSITE_BASE)
                gp->slide = 1.0f / ((float)(base >> 24) * (float)(((base >> 16) & 255u) - SKY_COMPOSITE_BASE));
            gp->v0 = (uint16_t)nv;
            gp->vn = (uint16_t)p[1];
            gp->blended = kind != 0 && kind != 3;   /* opaque and alpha tested on the opaque list */
            gp->hdr = kind == 2 ? t->add : kind == KIND_MULTIPLY ? multiply_header(&t->tr) : gp->blended ? t->tr : t->op;
            gp->first = (uint16_t)ni;
            for (uint32_t i = 0; i < p[1]; i++) {
                const uint8_t *src = d + off[7] + (p[0] + i) * 24;
                int16_t uv[2];
                memcpy(gsky.v[nv + i], src, 12);
                memcpy(uv, src + 16, 4);
                gsky.v[nv + i][3] = uv[0] * (us / 32767.0f);
                gsky.v[nv + i][4] = uv[1] * (vs / 32767.0f);
                gsky.v[nv + i][5] = gsky.v[nv + i][6] = gsky.v[nv + i][7] = 1.0f;
                shz_vec3_t pos = shz_vec3_init(gsky.v[nv + i][0], gsky.v[nv + i][1], gsky.v[nv + i][2]);
                float l = shz_sqrtf(shz_vec3_dot(pos, pos));
                if (l > radius) radius = l;
            }
            const uint16_t *src = (const uint16_t *)(d + off[8]) + p[2];
            for (uint32_t i = 0; i + 2 < p[3]; i += 3)
                if (src[i] < p[1] && src[i + 1] < p[1] && src[i + 2] < p[1])
                    for (int c = 0; c < 3; c++) gsky.idx[ni++] = (uint16_t)(nv + src[i + c]);
            gp->count = (uint16_t)(ni - gp->first);
            gp->sheen = 0;
            gsky_ta_on[gsky.np] = (uint8_t)gsky_texanim_for(d, size, h[7], shader, &gsky_ta[gsky.np]);   /* texanim.h */
            gsky.np++;
            if (env_count && gsky.np < GSKY_MAX_PARTS)
                gsky_sheen(d, env_off + (uint32_t)shader * ENV_ENTRY_BYTES, d + off[7] + p[0] * 24, nv, p[1], gp);
            nv += p[1];
        }
    }
    free(d);
    if (radius <= 0.0f || !ni) { gsky_free(); gsky.sky = sky; return; }
    float inv = shz_invf(radius);
    for (unsigned i = 0; i < nv; i++)
        for (int c = 0; c < 3; c++) gsky.v[i][c] *= inv;
    gsky.nv = (uint16_t)nv;
    gsky.ni = (uint16_t)ni;
}

static int gsky_xf_frame;   /* gsky.xv holds this frame's view-space vertices (render_world clears it): the opaque and the translucent pass share one transform */
static void gsky_draw(int blended) {
    if (!gsky.nv || sky_index != gsky.sky) return;
    if (!gsky_xf_frame) {
        for (unsigned i = 0; i < gsky.nv; i++) {   /* camera rotation only: the sky never moves */
            for (int k = 0; k < 3; k++) {
                const float *axis = k == 0 ? right_axis : k == 1 ? up_axis : fwd_axis;
                gsky.xv[i][k] = gsky.v[i][0] * axis[0] + gsky.v[i][1] * axis[1] + gsky.v[i][2] * axis[2];
            }
            for (int k = 3; k < 8; k++) gsky.xv[i][k] = gsky.v[i][k];
        }
        for (unsigned p = 0; p < gsky.np; p++) {   /* cloud drift: the composite slides along u (whole repeats dropped to keep the float small) */
            const gsky_part_t *gp = &gsky.part[p];
            if (gp->slide == 0.0f) continue;
            const float du = shz_fmodf(fx_time * gp->slide, 1.0f);
            for (unsigned i = gp->v0; i < (unsigned)gp->v0 + gp->vn; i++) gsky.xv[i][3] += du;
        }
        for (unsigned p = 0; p < gsky.np; p++) {   /* a stage's texture animation (texanim.h), no function values (render_sky.c:270) */
            if (!gsky_ta_on[p]) continue;
            const gsky_part_t *gp = &gsky.part[p];
            texanim_xf_t t;
            texanim_eval(&gsky_ta[p], NULL, texanim_t, &t);
            for (unsigned i = gp->v0; i < (unsigned)gp->v0 + gp->vn; i++) texanim_apply(&t, &gsky.xv[i][3], &gsky.xv[i][4]);
        }
        gsky_xf_frame = 1;
    }
    for (unsigned p = 0; p < gsky.np; p++) {
        const gsky_part_t *gp = &gsky.part[p];
        if (gp->blended != blended || !gp->count) continue;
        float depth = (gp->sheen ? (float)p + 0.5f : (float)(p + 1)) * 1e-12f;   /* later regions in front, all behind the world; a sheen just over its ring */
        pvr_prim((void *)&gp->hdr, sizeof(gp->hdr));
        for (unsigned t = gp->first; t + 2 < (unsigned)gp->first + gp->count; t += 3) {
            const float *a = gsky.xv[gsky.idx[t]], *b = gsky.xv[gsky.idx[t + 1]], *c = gsky.xv[gsky.idx[t + 2]];
            if (a[2] < .001f && b[2] < .001f && c[2] < .001f) continue;   /* behind the eye */
            space_planet_triangle(a, b, c, gp->sheen ? 0 : 0xffffffff, depth);
        }
    }
}

static int sky_mesh_detail(void) {
    if (sky_index < 0 || sky_index > 1 || !sky_mesh_ready[sky_index]) return 0;
    const sky_mesh_t *s = &sky_mesh[sky_index];
    if (space_nebula >= 0 && space_stars >= 0)
        sky_layer(s, 0, s->sphere, &space_stars_header, 16, 10, 0xffd0e4ff, 2e-12f);
    if (space_galaxy >= 0 && s->galaxy)   /* sky\sky_x10\shaders\galaxy: one map, x1 */
        sky_layer(s, s->sphere, s->galaxy, &space_galaxy_header, 1, 1, 0xffc0dfff, 3e-12f);
    return 1;
}

/* This frame's atmospheric fog (atmofog.h): OpenCE's selection for the camera cluster's sky, smoothed as scenario.c smooths it, onto the PVR
 * fog table. The registers are written only when the fog changes (KOS pvr_fog.c asks for changes outside a render: a change lands while the
 * previous frame may still render, a one frame blend at most). fog_on then makes prim_fogged mark the world and model headers. */
static void update_fog(void) {
    const map_data_t *md = map_data();
    atmofog_params_t outdoor[MAP_MAX_SKIES], indoor[MAP_MAX_SKIES], target;
    unsigned n = md->loaded ? md->sky_count : 0;
    for (unsigned i = 0; i < n; i++) {
        outdoor[i] = (atmofog_params_t){ { md->skies[i].fog[0], md->skies[i].fog[1], md->skies[i].fog[2] },
                                         md->skies[i].fog_density, md->skies[i].fog_start, md->skies[i].fog_far };
        indoor[i] = (atmofog_params_t){ { md->skies[i].indoor_fog[0], md->skies[i].indoor_fog[1], md->skies[i].indoor_fog[2] },
                                        md->skies[i].indoor_density, md->skies[i].indoor_start, md->skies[i].indoor_far };
    }
    atmofog_select(sky_index, n, outdoor, indoor, &target);
    atmofog_update(&fog_state, &target, cam);
    float density, start, maximum;
    fog_on = atmofog_resolve(&fog_state.cur, &density, &start, &maximum);
    /* VIDEO draw distance under 100%: the fog turns opaque at the nearer far clip (atmofog_table_clipped, a Dreamcast departure) */
    float clip = !cinema_mode && draw_scale < 1.0f ? far_gameplay : 0.0f;
    if (fog_on && (!fog_sent_valid || clip != fog_sent_clip || memcmp(&fog_sent, &fog_state.cur, sizeof(fog_sent)))) {
        static float table[ATMOFOG_TABLE];
        float far_depth;
        atmofog_table_clipped(&fog_state.cur, clip, table, &far_depth);
        pvr_fog_table_color(1.0f, fog_state.cur.color[0], fog_state.cur.color[1], fog_state.cur.color[2]);
        pvr_fog_far_depth(far_depth);
        pvr_fog_table_custom(table);
        fog_sent = fog_state.cur;
        fog_sent_clip = clip;
        fog_sent_valid = 1;
    }
}

/* One additive disc on the sky light (sun_glow.h). Submitted with the sky, on the translucent list, so opaque
 * world depth hides it. Four vertices. No fog: the sky glow is not a world surface. */
static void draw_sun(void) {
    float corner[4][5], rgb[3], alpha;
    if (!sun_glow_eval(map_current(), sky_index, right_axis, up_axis, fwd_axis, corner, rgb, &alpha))
        return;
    if (!sun_tex_ready())
        return;
    float v[4][XF_STRIDE] = { 0 };
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < 5; k++)
            v[i][k] = corner[i][k];
    uint32_t argb = pack_rgb((uint32_t)(alpha * 255.0f + 0.5f) << 24, rgb[0], rgb[1], rgb[2]);
    pvr_prim(&sun_hdr, sizeof(sun_hdr));
    space_planet_triangle(v[0], v[1], v[2], argb, SUN_GLOW_DEPTH);
    space_planet_triangle(v[2], v[1], v[3], argb, SUN_GLOW_DEPTH);
}

static void render_world(void) {
    frame_profile_enter(&frame_profile, FP_VISIBILITY, timer_us_gettime64());
    frame_far_z = cinema_mode ? (stats_scene == 0 && space_exterior ? 8192.0f : 2048.0f) : far_gameplay;
    set_camera();
    reflection_reach = reflection_far * reflection_zoom();
    flashlight_aim_update();
    screen_consts();
    gsky_xf_frame = 0;
    fp_skin_ready = 0;
    compute_visibility();
    int sky_cluster = cluster_at(cam);
    sky_index = sky_cluster >= 0 ? clusters[sky_cluster].sky : space_exterior ? 1 : -1;
    if (map_current() != MAP_A10) {   /* behind the sky model: its outdoor fog colour (the sky tag), black indoors */
        if (sky_index != gsky.sky) gsky_load(sky_index);   /* before the scene: it uploads textures */
        const map_data_t *md = map_data();
        if (sky_index >= 0 && (unsigned)sky_index < md->sky_count)
            pvr_set_bg_color(md->skies[sky_index].fog[0], md->skies[sky_index].fog[1], md->skies[sky_index].fog[2]);
        else
            pvr_set_bg_color(0.0f, 0.0f, 0.0f);
    }
    update_fog();
    light_frame++;      /* placement_lighting: one update per placement this frame */
    dyn_frame_update();   /* this frame's dynamic lights (OBJECT LIGHTING value 2), after compute_visibility (the cluster gate) */
    detail_pool_used = 0;   /* detail_store: this frame's kept transforms */
    shadow_count = 0;   /* the opaque model pass queues this frame's casters */
    shadow_hero_count = 0;   /* ... and captures this frame's shadow volume heroes */
    build_chunk_order();
    visible_clusters = 0;
    for (uint32_t c = 0; c < counts[1]; c++)
        visible_clusters += visible[c];
    frame_counters_reset();
    frame_profile_enter(&frame_profile, FP_OTHER, timer_us_gettime64());
    uint64_t t_wait = timer_us_gettime64();
    PROFILE_JOB(FP_WAIT, pvr_wait_ready());
    uint64_t t_submit = timer_us_gettime64();
    prof_wait_us = (uint32_t)(t_submit - t_wait);
    pvr_stats_t gpu_stats;
    uint64_t gpu_ns=0;
    int gpu_valid=pvr_get_stats(&gpu_stats)==0 && gpu_stats.rnd_last_time<1000000000ULL;
    if(gpu_valid) gpu_ns+=gpu_stats.rnd_last_time;
    motion_cards_prepare();
    PROFILE_JOB(FP_PRESENT, pvr_scene_begin());
    scene_first_list(PVR_LIST_OP_POLY);   /* waits for last frame's render, which ran during update() */
    stats_present_ns=last_render_ns();
    draw_space_backdrop();
    draw_list(0);
    pvr_list_finish();
    PROFILE_JOB(FP_FX, draw_shadow_volumes());   /* the opaque modifier list: the shadow volumes the opaque model pass queued (shadow_volume.h) */
    pvr_list_begin(PVR_LIST_TR_POLY);
    draw_space_detail();
    draw_sun();
    draw_space_planets();
    draw_list(1);
    frame_profile_enter(&frame_profile, FP_HUD, timer_us_gettime64());
    if(pause_active) flash_last_ms=0;   /* the light power does not advance while paused (OpenCE ticks only in play): the first frame back has dt 0 */
    if(!pause_active) {
    PROFILE_JOB(FP_FX, FX_TIMED(3, draw_weapon_effects()));
    if(campaign_mode && !cinema_mode) {
        /* M4: no red flash and no "YOU DIED - RETRYING" while dead (neither is in OpenCE; player_effect_update wipes the flash of the killing blow) */
        if(gameplay.player.damage_flash>0 && !gameplay.player.dead) rect(0,0,640,480,0x30ff1000);
        if(controller_missing) hud_text(140,180,"CONNECT CONTROLLER",1,32,0xffffffff);
    }
    if(cinema_mode) {
        const cinematic_frame_t *frame=cinematic_frame();
        /* the cutscene's fade_in / fade_out (cinematic.c update_fade): render.c:425-426 draws the screen flash after the player's view,
         * and the letterbox bars come later in the overlay window (render.c:217 interface_draw_fullscreen_overlays), so over the fade */
        if(frame && frame->fade_argb>>24) rect(0,0,640,480,frame->fade_argb);
        rect(0,0,640,44,0xff000000);rect(0,436,640,44,0xff000000);
        hud_text(30,450,frame?frame->title:"",.7f,55,0xffc0d8f0);
        hud_text(500,15,"START SKIP",.6f,12,0xffd0d0d0);
    }
    if (show_stats)
        draw_stats();
    else if(!campaign_mode) {
        unsigned fps = (unsigned)(fps_shown + 0.5f);
        int digits = 1;
        for (unsigned remaining = fps / 10; remaining; remaining /= 10) digits++;
        number(6, 6, fps, digits, 0xc0ffffff);
    }
    } else {
        rect(0,0,640,480,0xb0000810);
        if(pause_draw) pause_draw(pause_menu,!controller_missing,timer_ms_gettime64());
    }
    frame_profile_enter(&frame_profile, FP_OTHER, timer_us_gettime64());
    pvr_list_finish();
    prof_submit_us = (uint32_t)(timer_us_gettime64() - t_submit);
    if (frame_triangles > prof_peak_tris) prof_peak_tris = frame_triangles;
    last_frame_tris = frame_triangles;
    if (last_frame_tris > ACTOR_TRIS_ON) { actor_tris_low = 1; actor_tris_calm = 0; }
    else if (actor_tris_low && last_frame_tris < ACTOR_TRIS_OFF && ++actor_tris_calm >= ACTOR_LOW_HOLD) actor_tris_low = 0;
    PROFILE_JOB(FP_PRESENT, pvr_scene_finish());
    if(campaign_mode && show_stats) sample_resource_peaks();   /* mallinfo walks the free list: only when an overlay shows it (BSP loads sample too) */
    {   /* VMU screens (SETTINGS / VMU SCREENS): twice a second is plenty, maple writes are slow */
        static uint64_t vmu_next_ms;
        uint64_t now_ms = timer_ms_gettime64();
        if (now_ms >= vmu_next_ms) {
            vmu_next_ms = now_ms + 500;
            vmu_stats_t st = { .fps = fps_shown, .tris = frame_triangles, .verts = frame_vertices, .peak_tris = prof_peak_tris,
                               .frame_ms = frame_profile.valid ? (float)frame_profile.frame_ms : 0.0f, .worst_ms = prof_worst_ms,
                               .cpu = stats_valid ? stats_cpu : 0, .gpu = stats_valid ? stats_gpu : 0,
                               .x = cam[0], .y = cam[1], .z = cam[2], .yaw = yaw };
            sys_usage(&st.ram, &st.vram);
            vmu_screens_show(pause_menu ? pause_menu->vmu_screen : NULL, &st);
        }
    }
    uint64_t end=timer_us_gettime64();
    uint64_t elapsed=end-stats_previous_end;
    stats_valid=stats_previous_end && elapsed<1000000 && gpu_valid;
    if(stats_valid) {
        stats_cpu=stats_percent(elapsed>prof_wait_us?elapsed-prof_wait_us:0,elapsed);
        stats_gpu=stats_percent(gpu_ns,elapsed*1000);
    }
    diag_track(stats_previous_end?elapsed:0);
    stats_previous_end=end;
    frame_profile_finish(&frame_profile,end);
    if(frame_profile.hitch_new) {   /* Vita beta.3 style hitch log: which buckets ate a >100 ms frame. Capped so the console cannot become the hitch. */
        static const char *const names[FP_JOBS]={"update","vis","bsp","models","anim","audio","upload","wait","present","hud","other","ai","physics","script","actors","fx","detail"};
        char buf[200];int n=snprintf(buf,sizeof(buf),"Hitch #%u %lums:",frame_profile.hitches,(unsigned long)(frame_profile.hitch_total/1000));
        for(unsigned i=0;i<FP_JOBS&&n>0&&n<(int)sizeof(buf);i++)
            if(frame_profile.hitch_us[i]>=1000) n+=snprintf(buf+n,sizeof(buf)-(size_t)n," %s %lu",names[i],(unsigned long)(frame_profile.hitch_us[i]/1000));
        if(frame_profile.hitches<=40) printf("%s\n",buf);
        frame_profile.hitch_new=0;
    }
    if(frame_profile.valid) {
        prof_worst_ms=(uint32_t)(frame_profile.worst_ms+.5);
        fps_shown=(float)(1000.0/frame_profile.frame_ms);
    }
}

/* Ambient sound (ambient.c): the camera's cluster names the background sound, sound scenery loops by cluster PAS distance.
 * OpenCE game_sound.c game_sound_update :820-927, scenario.c scenario_get_sound_environment :1273-1337. */
/* camera_control (camera_scripting.c): while a scripted pose exists the world is drawn from it. Everything that looks (visibility, the sky, the
 * view matrix) reads the camera variables, so they are swapped for the frame; gameplay never sees them. */
static int vehicle_slot_of_name(uint32_t name);

/* OpenCE camera/observer.c observer_collision_test_with_t :652 (collision_test_vector, front facing, structure + media + objects + scenery): the fraction of a->b
 * where the ray meets something. Port: coll_trace (the collision BSP, then the placed scenery hook objcoll_trace). DEPARTURE: no units, vehicles or water
 * (the port has no object or media ray here); a ray that starts inside solid is a miss in coll_trace, as a back face is in OpenCE. */
static int observer_ray(const float a[3], const float b[3], float *t) {
    coll_trace_t tr;
    if(coll_trace(a,b,0.0f,&tr) && tr.fraction<1.0f) { *t=tr.fraction;return 1; }
    return 0;
}
/* observer_collision_test_differential :695: the same ray to destination + differential * basis */
static int observer_ray_differential(const float origin[3], const float dest[3], const float basis[3], float k, float *t) {
    const float d[3]={dest[0]+k*basis[0],dest[1]+k*basis[1],dest[2]+k*basis[2]};
    return observer_ray(origin,d,t);
}
/* OpenCE camera/observer.c observer_check_penetration :1038-1146 (CONFIRMED as read): a ray from the focus back along -forward over distance + safe_distance; four
 * more rays to that end pushed by +-up and +-(up x forward) times distance * sine_region_angle (0.174, :302); when one of them hits nearer than the centre ray,
 * ten bisection steps find where the pushed ray stops hitting and the distance blends the two fractions, else it is scaled by the centre ray's fraction. */
#define OBSERVER_SINE_REGION_ANGLE 0.174f
static void observer_check_penetration(const float focus[3], const float fwd[3], const float up[3], float *distance, float safe_distance) {
    float first_t=1.0f,desired[3];
    for(int i=0;i<3;i++) desired[i]=focus[i]-fwd[i]*(*distance+safe_distance);
    observer_ray(focus,desired,&first_t);
    float best_t=first_t,best_sign=0.0f,pert[2][3];
    int best=-1;
    const float step=*distance*OBSERVER_SINE_REGION_ANGLE;
    const shz_vec3_t left=shz_vec3_scale(shz_vec3_cross(shz_vec3_init(up[0],up[1],up[2]),shz_vec3_init(fwd[0],fwd[1],fwd[2])),step);   /* cross_product3d(up, forward) */
    for(int i=0;i<3;i++) pert[0][i]=up[i]*step;
    pert[1][0]=left.x;pert[1][1]=left.y;pert[1][2]=left.z;
    for(int probe=0;probe<4;probe++) {
        const float sign=probe&1 ? 1.0f : -1.0f;
        float t;
        if(observer_ray_differential(focus,desired,pert[probe&1],sign,&t) && t<best_t) { best_t=t;best=probe&1;best_sign=sign; }
    }
    if(best>=0) {
        float lower=0.0f,upper=best_sign,last_miss_t=first_t,last_hit_t=best_t;
        for(int iteration=0;iteration<10;iteration++) {
            const float middle=(upper+lower)*0.5f;
            float t=1.0f;
            const int hit=observer_ray_differential(focus,desired,pert[best],middle,&t);
            if(hit && fabsf(t-last_hit_t)<0.1f) { upper=middle;last_hit_t=t; }
            else { lower=middle;last_miss_t=hit ? t : 1.0f; }
        }
        const float scale=fabsf(last_miss_t<last_hit_t ? lower : upper);
        *distance*=(1.0f-scale)*best_t+scale*first_t;
    } else *distance*=first_t;
}

/* A30 first person path: the forward of path row `row` at tick t (the DCVP contract of src/vehicle.c path_eval, quaternion only: row 0 of its matrix). The aim rows
 * (recorded_paths.py bake_aim_tracks) carry the recorded unit's aiming vector as the frame's forward. */
static void script_camera_aim(int row,int t,float fwd[3]) {
    const dcvp_header_t *h=(const dcvp_header_t *)(vehicle_defs.path_blob+vehicle_defs.path_rows[row].offset);
    const dcvp_key_t *k=(const dcvp_key_t *)(h+1);
    const int last=(int)h->keys-1,stride=(int)h->stride;
    if(t>(int)h->ticks-1) t=(int)h->ticks-1;   /* the recording is over: unit_control is no longer called, the desired aiming vector stays the last one */
    if(t<0) t=0;
    int n=t/stride;
    if(n>last-1) n=last-1;
    const int t0=n*stride,t1=(n+1==last) ? (int)h->ticks-1 : (n+1)*stride;
    const float u=(float)(t-t0)*shz_invf((float)(t1-t0)),s=1.0f/32767.0f;
    const dcvp_key_t *a=&k[n],*c=&k[n+1];
    shz_quat_t q=shz_quat_nlerp(shz_quat_init((float)a->q[0]*s,(float)a->q[1]*s,(float)a->q[2]*s,(float)a->q[3]*s),
                                shz_quat_init((float)c->q[0]*s,(float)c->q[1]*s,(float)c->q[2]*s,(float)c->q[3]*s),u);
    fwd[0]=1.0f-2.0f*(q.y*q.y+q.z*q.z);fwd[1]=2.0f*(q.x*q.y-q.w*q.z);fwd[2]=2.0f*(q.x*q.z+q.w*q.y);
}

/* camera_set_first_person of the a30 Chief (CAMP_VEH_FIRST_PERSON / CAMP_VEH_AIM). OpenCE camera_scripting.c scripted_camera_update _camera_script_mode_first_person ->
 * first_person_camera.c first_person_camera_fake :122 -> first_person_camera_for_unit_and_vector :160 (CONFIRMED as read): field of view 70 degrees, position
 * unit_get_camera_position (units.c :7377: a unit seated in a vehicle = the seat's camera marker, here `cyborg stand camera`), forward = the unit's aiming vector
 * (units.c :5839: the cyborg's aiming velocity and acceleration maxima are 0 in the tag, so it IS the desired aiming vector of unit_control, the recording's),
 * up = observer_up_from_forward in the vehicle's frame (the seat has no first person camera flag), so the view rolls with the pod. The clip to the aiming screen
 * (units.c :7543) is not modelled: the cyborg graph's stand / unarmed screen is 90 degrees per frame of yaw and pitch (tag), the recorded aim stays within 27 degrees
 * of the pod's baked frame (measured on vehpaths.bin), so it never bites. */
static void script_camera_first_person(void) {
    const int vi=vehicle_slot_of_name(scam.fp_name-1u);
    if(vi<0) return;   /* the vehicle is gone: the camera stays (the unit lookup fails, scripted_camera_update leaves the result alone) */
    const vehicle_t *v=&vehicles.v[vi];
    const vehicle_marker_t *mk=v->type<VEHICLE_TYPES_MAX && scam.fp_seat>=0 && scam.fp_seat<VEHICLE_MAX_SEATS ? &vehicle_cam_marker[v->type][scam.fp_seat] : NULL;
    float eye[3],f[3];
    vehicle_model_to_world(&vehicle_defs,v,mk && mk->ok ? mk->pos : (const float[3]){ 0, 0, 0 },eye);   /* units.c :7408: no camera marker -> the object's position */
    const shz_vec3_t vf=shz_vec3_init(v->forward[0],v->forward[1],v->forward[2]),vu=shz_vec3_init(v->up[0],v->up[1],v->up[2]),vl=shz_vec3_cross(vu,vf);
    if(scam.fp_row>=0) script_camera_aim(scam.fp_row,(int)(gameplay.tick-scam.fp_start),f);
    else memcpy(f,v->forward,sizeof(f));   /* no recording yet (it starts in the same tick in a30): the vehicle's facing */
    /* observer_up_from_forward (observer.c :469) in the vehicle frame: right = normalize(f.j, -f.i, 0), up = right x forward, back to world */
    const shz_vec3_t wf=shz_vec3_normalize(shz_vec3_init(f[0],f[1],f[2]));
    const shz_vec3_t lf=shz_vec3_init(shz_vec3_dot(wf,vf),shz_vec3_dot(wf,vl),shz_vec3_dot(wf,vu));
    shz_vec3_t right=shz_vec3_init(lf.y,-lf.x,0.0f);
    right=shz_vec3_dot(right,right)>1.0e-12f ? shz_vec3_normalize(right) : shz_vec3_init(1.0f,0.0f,0.0f);
    const shz_vec3_t lu=shz_vec3_cross(right,lf);
    const shz_vec3_t wu=shz_vec3_add(shz_vec3_add(shz_vec3_scale(vf,lu.x),shz_vec3_scale(vl,lu.y)),shz_vec3_scale(vu,lu.z));
    /* set_camera's angles (the dead camera's conversion above) */
    const float y=shz_atan2f(wf.y,wf.x),p=shz_asinf(fmaxf(-1.0f,fminf(1.0f,wf.z)));
    shz_sincos_t ys=shz_sincosf(y),ps=shz_sincosf(p);
    const shz_vec3_t level_right=shz_vec3_init(ys.sin,-ys.cos,0.0f),level_up=shz_vec3_init(-ps.sin*ys.cos,-ps.sin*ys.sin,ps.cos);
    const float pose[7]={eye[0],eye[1],eye[2],y,p,shz_atan2f(-shz_vec3_dot(wu,level_right),shz_vec3_dot(wu,level_up)),1.2217305f};   /* DEGREES_TO_RADIANS(70) */
    memcpy(scam.cur,pose,sizeof(pose));memcpy(scam.to,pose,sizeof(pose));
}

/* camera_set_relative (camera_scripting.c scripted_camera_set with a relative object; scripted_camera_update _camera_script_mode_point :392-:448, observer.c
 * observer_postcheck :1150-:1203; CONFIRMED as read). scripted_camera_update: focus = the object's bounding_sphere_center, dot = point . forward (clamped to <= 0),
 * depth = -dot, offset = point - dot * forward written in the heading frame; observer_postcheck turns the offset back with the same heading, so the focus moves by
 * the point's perpendicular part in WORLD axes (no rotation by the object), then (no _observer_command_ignore_obstructions_bit: scripted_camera_update sets only
 * the valid and force-time flags, + freeze while paused) observer_check_penetration pulls the depth in, safe distance 0.02, and eye = focus - forward * depth,
 * which is focus + point when nothing is hit. Orientation and field of view are the point's. When the object is gone the lookup fails and the camera stays.
 * DEPARTURE: the water skin nudge of observer_postcheck (:1189, eye within 0.05 wu of the water surface) is not ported. */
static void script_camera_follow(void) {
    if(!vehicle_ready) return;
    if(scam.fp_name) { script_camera_first_person();return; }
    if(!scam.rel_name) return;
    const int vi=vehicle_slot_of_name(scam.rel_name-1u);
    if(vi<0) return;
    const vehicle_t *v=&vehicles.v[vi];
    float focus[3];
    vehicle_bounding_centre(&vehicle_defs,v,focus);   /* camera_scripting.c :407: the object's bounding_sphere_center */
    shz_sincos_t ys=shz_sincosf(scam.cur[3]),ps=shz_sincosf(scam.cur[4]),rs=shz_sincosf(scam.cur[5]);
    const float fwd[3]={ps.cos*ys.cos,ps.cos*ys.sin,ps.sin};   /* set_camera's forward; up = cos roll * up0 - sin roll * right0 */
    const float up[3]={-rs.cos*ps.sin*ys.cos-rs.sin*ys.sin,-rs.cos*ps.sin*ys.sin+rs.sin*ys.cos,rs.cos*ps.cos};
    float dot=scam.rel_off[0]*fwd[0]+scam.rel_off[1]*fwd[1]+scam.rel_off[2]*fwd[2];
    if(dot>0.0f) dot=0.0f;
    float distance=-dot,origin[3];
    for(int i=0;i<3;i++) origin[i]=focus[i]+scam.rel_off[i]-dot*fwd[i];
    if(coll_loaded()) {
        /* DREAMCAST GUARD (only the leg OpenCE does not test): the focus -> origin step, the point's part across the view (0.44 wu for a30's intro_pod_follow).
         * The pod's pose is a PC bake, not OpenCE's simulation, and skims the canyon floor; a ray along this leg that meets the floor stops 0.15 wu in front of it. */
        coll_trace_t t;
        if(coll_trace(focus,origin,0.0f,&t) && t.fraction<1.0f)
            for(int i=0;i<3;i++) origin[i]=focus[i]+(origin[i]-focus[i])*t.fraction+t.normal[i]*0.15f;
        if(distance!=0.0f) observer_check_penetration(origin,fwd,up,&distance,0.02f);
    }
    for(int i=0;i<3;i++) scam.cur[i]=scam.to[i]=origin[i]-fwd[i]*distance;
}

/* camera_set_first_person (CAMP_VEH_FIRST_PERSON): the unit in seat `seat` of vehicle `name` becomes the camera (scripted_camera_set_first_person :225). */
static void script_camera_set_first_person(uint32_t name, uint32_t seat) {
    if(name>=CAMPAIGN_MAX_OBJECTS || seat>=VEHICLE_MAX_SEATS) return;
    scam.rel_name=0;scam.fp_name=name+1u;scam.fp_seat=(int)seat;scam.fp_row=-1;scam.fp_start=gameplay.tick;
    scam.timer=scam.total=0.0f;scam.have=1;
    script_camera_follow();
}

/* recording_play of that unit (CAMP_VEH_AIM): its aim is the path of (vehicle `name`, recording) from this tick (recorded_animations.c: unit_control every tick) */
static void script_camera_aim_recording(uint32_t name, uint32_t recording) {
    if(!scam.fp_name || scam.fp_name-1u!=name) return;
    scam.fp_row=vehicle_path_find(&vehicle_defs,(int)name,(int)recording);
    scam.fp_start=gameplay.tick;
}

/* camera_set_relative: the pose of camera point `index` as an offset from the vehicle of scenario object `name`, followed every frame (CAMP_VEH_CAMERA). */
static void script_camera_set_relative(uint32_t index, uint32_t name) {
    if(index>=camera_point_count || name>=CAMPAIGN_MAX_OBJECTS) return;
    script_camera_set(index,0.0f);
    scam.rel_name=name+1u;
    memcpy(scam.rel_off,camera_points[index].pos,sizeof(scam.rel_off));
    script_camera_follow();
}

static void render(void) {
    script_camera_follow();
    pvr_free_valid = 0;   /* texture retries read a per-frame copy of the free VRAM */
    if(campaign_mode && !(scam.on && scam.have) && chase_view_on) {
        /* The seated player's third person camera (vehicles spec D10) and the ease between it and the first person view (chasecam.h): like the scripted
         * and the dead camera it is swapped in for the frame, gameplay keeps the body's eye. following_camera_update fixes the field of view at 70
         * degrees (the on-foot field, unzoomed); the ease back to the first person view keeps the on-foot field. */
        const float saved_cam[3]={cam[0],cam[1],cam[2]},saved_focal=focal;
        memcpy(cam,chase_view_pos,sizeof(cam));
        if(chase_view_seated) {
            shz_sincos_t half=shz_sincosf(BASE_HALF_FOV);
            focal=320.0f*half.cos*shz_invf(half.sin);
        }
        render_world();
        memcpy(cam,saved_cam,sizeof(cam));focal=saved_focal;
        set_camera();
        return;
    }
    if(dead_view_on && campaign_mode && !(scam.on && scam.have)) {
        /* The dead camera (src/deadcam.c) replaces the first person view: swapped in for this frame like the scripted camera, gameplay
         * never sees it. Its up vector is observer_up_from_forward eased from the first person pose, so the roll is how far it is turned
         * from the level up of this forward (set_camera: right = (sin yaw, -cos yaw, 0), roll turns right and up about forward). */
        const float saved_cam[3]={cam[0],cam[1],cam[2]},saved_yaw=yaw,saved_pitch=pitch,saved_roll=camera_roll,saved_focal=focal;
        const float *f=dead_view.forward,*u=dead_view.up;
        memcpy(cam,dead_view.eye,sizeof(cam));
        yaw=shz_atan2f(f[1],f[0]);pitch=shz_asinf(fmaxf(-1.0f,fminf(1.0f,f[2])));
        shz_sincos_t y=shz_sincosf(yaw),p=shz_sincosf(pitch);
        shz_vec3_t level_right=shz_vec3_init(y.sin,-y.cos,0.0f),level_up=shz_vec3_init(-p.sin*y.cos,-p.sin*y.sin,p.cos);
        shz_vec3_t up=shz_vec3_init(u[0],u[1],u[2]);
        camera_roll=shz_atan2f(-shz_vec3_dot(up,level_right),shz_vec3_dot(up,level_up));
        shz_sincos_t half=shz_sincosf(dead_view.fov*0.5f);
        focal=320.0f*half.cos*shz_invf(half.sin);
        render_world();
        memcpy(cam,saved_cam,sizeof(cam));yaw=saved_yaw;pitch=saved_pitch;camera_roll=saved_roll;focal=saved_focal;
        set_camera();
        return;
    }
    if(!(scam.on && scam.have)) { render_world();return; }
    const float saved_cam[3]={cam[0],cam[1],cam[2]},saved_yaw=yaw,saved_pitch=pitch,saved_roll=camera_roll,saved_focal=focal;
    memcpy(cam,scam.cur,sizeof(cam));yaw=scam.cur[3];pitch=scam.cur[4];camera_roll=scam.cur[5];
    focal=cutscene_focal(scam.cur[6]);   /* the scripted camera's point fov goes through the same rasterizer path (set_window_camera_values) */
    render_world();
    memcpy(cam,saved_cam,sizeof(cam));yaw=saved_yaw;pitch=saved_pitch;camera_roll=saved_roll;focal=saved_focal;
    set_camera();
}

static void ambient_frame(float dt) {
    ambient_view_t v;
    memcpy(v.cam, cam, sizeof(v.cam));
    memcpy(v.right, right_axis, sizeof(v.right));
    v.cluster = cluster_at(cam);
    if (v.cluster < 0 || (uint32_t)v.cluster >= counts[1]) v.cluster = -1;
    v.bg_palette = v.cluster >= 0 ? clusters[v.cluster].bg_sound : -1;
    v.sound_env = v.cluster >= 0 ? clusters[v.cluster].sound_env : -1;
    v.dialogue = dialogue_busy();
    ambient_update(dt, &v);
}

/* Vehicle sound (docs/AUDIO.md "Vehicle sound", vehicles spec F7). vehsound_load asks for the model-frame position of a DCMD marker a sound attachment
 * names (objects.c attachments_new: attachment->marker_name; an empty name is the model origin and never asks): bind[node] * marker, as the seat markers are. */
static int vehicle_sound_marker(void *user, unsigned type, int marker_index, float out[3]) {
    (void)user;
    unsigned node;
    anim_mat_t marker, bind, world;
    if (type >= VEHICLE_TYPES_MAX || vehicle_model[type] < 0) return 0;
    const model_t *m = &models[vehicle_model[type]];
    if (!vehicle_marker(m, marker_index, &node, &marker)) return 0;
    model_node_bind(m, node, &bind);
    anim_mat_mul(&bind, &marker, &world);
    memcpy(out, world.elem + 9, 12);
    return 1;
}

/* Once per frame: every created vehicle at its pose, with what its sound functions read, and the listener. The listener is the scripted camera while
 * a cutscene holds it (OpenCE hears from the observer), else the player's view. */
static void vehicle_sound_frame(float dt) {
    if (!vehicle_ready) { vehicle_sound_events_clear(); return; }
    vehsnd_source_t src[VEHICLE_MAX];
    int count = 0;
    for (int slot = 0; slot < VEHICLE_MAX; slot++) {
        const vehicle_t *v = &vehicles.v[slot];
        if (!v->created || v->type >= VEHICLE_TYPES_MAX || v->type >= vehicle_defs.type_count) continue;
        vehsnd_source_t *s = &src[count++];
        vehicle_pose_t vp;
        vehicle_node_pose(&vehicle_defs, v, &vp);
        s->serial = v->serial;
        s->type = v->type;
        memcpy(s->origin, vp.origin, sizeof(s->origin));
        memcpy(s->r, vp.r, sizeof(s->r));
        vehsound_sample(&vehicle_defs.types[v->type], v, &s->in);
    }
    ambient_view_t view;
    memset(&view, 0, sizeof(view));
    if (scam.on && scam.have) {
        shz_sincos_t y = shz_sincosf(scam.cur[3]);
        memcpy(view.cam, scam.cur, sizeof(view.cam));
        view.right[0] = y.sin; view.right[1] = -y.cos; view.right[2] = 0.0f;   /* set_camera: right = (sin yaw, -cos yaw, 0) */
    } else {
        memcpy(view.cam, cam, sizeof(view.cam));
        memcpy(view.right, right_axis, sizeof(view.right));
    }
    view.cluster = view.bg_palette = view.sound_env = -1;
    view.dialogue = dialogue_busy();
    vehsound_update(dt, &view, src, count);
    /* the solver's one-shots of this frame's ticks: suspension slam and crash (vehicles.c update_suspension :1729, create_crashing_effects :1795),
     * object_impulse_sound_new on the vehicle: its bounding centre */
    vehicle_sound_event_t ev;
    while (vehicle_pop_sound_event(&ev)) {
        if (ev.vehicle < 0 || ev.vehicle >= VEHICLE_MAX || !vehicles.v[ev.vehicle].created) continue;
        float at[3];
        vehicle_bounding_centre(&vehicle_defs, &vehicles.v[ev.vehicle], at);
        vehsound_play_shot(vehicles.v[ev.vehicle].type, ev.kind, ev.scale, at, &view);
    }
}

/* Material effects (src/matfx.h, docs/CAMPAIGN_PRESENTATION.md "Material effects"). effects.c effect_update :2297-2324 keeps an effect only while
 * its cluster is in the camera's potentially visible set (scenario_location_potentially_visible_local): the camera cluster's PVS row, before
 * the portal rectangles narrow it. No PVS on the disc: everything is visible. A point in no cluster (outside the world) is not. */
static int matfx_pvs(const float p[3]) {
    if (!pvs || vis_home_f < 0 || (uint32_t)vis_home_f >= pvs_count) return 1;
    int c = cluster_at(p);
    if (c < 0) return leaf_clusters ? 0 : 1;
    if (c == vis_home_f) return 1;
    return (uint32_t)c < pvs_count && (pvs[(uint32_t)vis_home_f * pvs_words + ((uint32_t)c >> 5)] >> (c & 31) & 1u);
}

/* Once per frame after the feet and the vehicles: the camera, the tyre slip events of this frame's vehicle ticks (vehicles.c create_slipping_effects,
 * a vehi with a `material effects` foot tag only), then the live effects spawn into the fx pool. */
static void matfx_frame_update(float dt) {
    int scripted = scam.on && scam.have;
    matfx_frame(scripted ? scam.cur : cam, walk_mode && !cinema_mode && !scripted && player_vehicle < 0);
    if (!vehicle_ready) vehicle_slip_events_clear();
    vehicle_slip_event_t ev;
    while (vehicle_pop_slip_event(&ev)) {
        if (ev.vehicle < 0 || ev.vehicle >= VEHICLE_MAX || !vehicles.v[ev.vehicle].created || vehicles.v[ev.vehicle].type >= vehicle_defs.type_count) continue;
        int foot = matfx_vehicle_foot(vehicle_defs.types[vehicles.v[ev.vehicle].type].vehi_tag);
        if (foot >= 0) matfx_vehicle(foot, ev.event, ev.material, ev.pos, ev.forward, ev.scale, ev.vehicle == player_vehicle);
    }
    matfx_update(&fx_pool, dt);
}

/* OpenCE ui_widget.c: opening/closing a pause widget changes game-time state,
 * not map residency. Only explicit restart/quit returns to the campaign driver. */
static int resident_pause(void) {
    pause_menu->page=PAGE_PAUSE;pause_menu->pause_row=0;
    pause_menu->campaign_active=1;pause_menu->launch_level=0;
    /* solo_game_objective_text (ui_widget_game_data_input_functions.c:2061): the pause screen shows the objective set by the script */
    if(!campaign_mode || !hud_game_message_text(campaign.state.objective,pause_menu->objective,sizeof(pause_menu->objective))) pause_menu->objective[0]=0;
    pause_menu->debug_info=show_stats;
    pause_menu->previous=~0u;pause_menu->direction=0;
    pause_active=1;
    hud_game_silence();   /* the HUD loops (low shield, heartbeat) re-trigger from the frame loop; paused, nothing re-triggers them */
    aivox_silence(&aivox);   /* a unit's line is short; paused, it does not play on over the menu */
    ambient_set_paused(1);   /* the ambient loops keep their phase, silent, and ramp back on resume */
    vehsound_set_paused(1);  /* so do the vehicles' */
    while(!pause_menu->launch_level) {
        int have_input=0;
        unsigned input=controls_dc_menu_input(&have_input);
        controls_dc_service_capture(pause_menu,&input);
        controller_missing=!have_input;
        menu_update(pause_menu,input,timer_ms_gettime64());
        /* The resident regular menu's campaign entry returns to the pause page. */
        if(pause_menu->page==PAGE_CAMPAIGN) pause_menu->page=PAGE_PAUSE;
        level_set_god_mode(pause_menu->god_mode);
        show_stats=pause_menu->debug_info;
        if(campaign_mode) PROFILE_JOB(FP_AUDIO, dialogue_poll());
        render();
    }
    int action=pause_menu->launch_level;pause_menu->launch_level=0;
    pvr_wait_ready();
    /* The video mode (resolution) changes the PVR set-up, so it applies when the next level or cutscene starts; the other video
     * options apply on every resume without a stall. */
    video_apply_options(&pause_menu->video);
    if (bump_far <= 0.0f && textures) {
        /* Both TA banks can still reference VRAM after pvr_wait_ready. Drain
         * before freeing, reset tried so OFF -> ON can upload again. */
        int resident = 0;
        for (uint32_t i=0; i<entry_count; i++)
            if (entries[i].fmt == TEX_FMT_BUMP && textures[i].mem) resident=1;
        if (resident) {
            render_drain();
        }
        for (uint32_t i=0; i<entry_count; i++) if (entries[i].fmt == TEX_FMT_BUMP) {
            if (textures[i].mem) pvr_mem_free(textures[i].mem);
            memset(&textures[i],0,sizeof(textures[i]));
        }
        free(bump_basis); bump_basis=NULL;
        free(detail_pool); free(detail_pool_slot); free(detail_pool_stamp); detail_pool=NULL; detail_pool_slot=NULL; detail_pool_stamp=NULL; detail_pool_used=0;
    }
    if(pause_menu->dirty) {
        settings_save(pause_menu);pause_menu->dirty=0;
    }
    dialogue_set_volumes(255,pause_menu->music_enabled?pause_menu->music_volume*255/10:0);
    ambient_set_paused(0);
    vehsound_set_paused(0);
    pause_active=0;stats_previous_end=0;stats_valid=0;
    return action;
}

/* display_scenario_help (ui_widget.c:4703 opens ui\shell\solo_game\player_help\player_help_screen_<map> over the paused game): the
 * same modal loop as the pause screen, one page, A or B to continue. */
static void resident_help_screen(int index) {
    if(!hud_game_help_screen_text(index,pause_menu->help,sizeof(pause_menu->help))) return;
    pause_menu->page=PAGE_HELP;pause_menu->launch_level=0;
    pause_menu->help_scroll=0;
    pause_menu->previous=~0u;pause_menu->direction=0;
    pause_active=1;
    hud_game_silence();
    ambient_set_paused(1);
    vehsound_set_paused(1);
    while(!pause_menu->launch_level) {
        int have_input=0;
        unsigned input=controls_dc_menu_input(&have_input);
        controller_missing=!have_input;
        menu_update(pause_menu,input,timer_ms_gettime64());
        PROFILE_JOB(FP_AUDIO, dialogue_poll());
        render();
    }
    pause_menu->launch_level=0;
    pvr_wait_ready();
    ambient_set_paused(0);
    vehsound_set_paused(0);
    pause_active=0;stats_previous_end=0;stats_valid=0;
}

/* One game tick of the checkpoint request: safe when no enemy sees the player, nothing dangerous is flying or dying, and the player is on
 * the ground and alive (game.c:533 game_safe_to_save; no vehicles in a10). "Checkpoint..." when the request is met, the state is written
 * and "Checkpoint... done" shown on the next tick (main.c:3443). */
static void save_checkpoint(void);
static void autosave_frame(float dt) {
    for(autosave_acc+=dt;autosave_acc>=GP_STEP;autosave_acc-=GP_STEP) {
        int ticks=(int)(timer_ms_gettime64()*30/1000);
        int safe=!campaign.busy && player_grounded && !gameplay.player.dead && !vehicle_moving_near_player();   /* game_safe_to_save, vehicle_moving_near_any_player included */
        int step=autosave_tick(&autosave,safe);
        if(step==AUTOSAVE_BEGIN) hud_game_autosave(1,ticks);
        else if(step==AUTOSAVE_WRITE) {
            if(campaign.pending_valid) { autosave.completed=1;continue; }   /* an event is waiting: write on the next tick */
            save_checkpoint();
            hud_game_autosave(0,ticks);
        }
    }
    campaign.saving=autosave.saving || autosave.completed;   /* main.c:3443 / :3620: saving_map is cleared when the save is decided, but no game tick runs before the write at the top of the next frame; the port's write is the next tick's, after its scripts, so game_saving stays true until it is done (a script that waits for the save, cinematic_skip_start, then waits at the saved point) */
}

static void save_checkpoint(void) {
    if(gameplay.player.dead || campaign.pending_valid) return;
    campaign_save(&campaign,&checkpoint.script);
    checkpoint.combat=gameplay;checkpoint.doors=devices;checkpoint.weapon=weapon;checkpoint.ai=ai_state;
    vehicle_checkpoint_eye(checkpoint.eye);   /* seated: the spot outside the seat (vehicles spec D11) */
    vehicle_checkpoint_save();
    checkpoint.yaw=yaw;checkpoint.pitch=pitch;checkpoint.armed=campaign_armed;
    checkpoint_valid=1;
    checkpoint.music=campaign_music;checkpoint.music_volume=campaign_music_volume;checkpoint.music_alt=campaign_music_alt;
    checkpoint.head=player_head;checkpoint.fall=player_fall;checkpoint.grounded=player_grounded;
    checkpoint.hud_hide=hud_hide;checkpoint.hud_blink=hud_blink;
    checkpoint.player_input_off=player_input_off;checkpoint.cinematic_on=cinematic_on;checkpoint.look_invert_script=look_invert_script;
    checkpoint.player_max_body=player_max_body;checkpoint.player_max_shield=player_max_shield;checkpoint.scam=scam;
    if(skip_window) skip_saved=1;   /* the save cinematic_skip_start asked for is written: accept may revert to it now */
}

static void carrier_burst_reset(void);
static int restore_checkpoint(void) {
    if(!checkpoint_valid || campaign_restore(&campaign,&checkpoint.script)<0) return -1;
    carrier_burst_reset();   /* forms queued by a burst of the lost timeline */
    /* main.c:967 main_revert_map / :957 main_reset_map / :976 main_skip_cinematic clear saving_map, and a request from the lost timeline means nothing in the restored one: its script is saved at the
     * point AFTER the game_save call (campaign_ack advances the pc first), so a stale request would fire a second "Checkpoint..." at the revert's first safe moment with nobody asking for it. */
    autosave_init(&autosave);campaign.saving=0;
    gameplay=checkpoint.combat;devices=checkpoint.doors;weapon=checkpoint.weapon;ai_state=checkpoint.ai;
    amove_reset_all();   /* the mover's per actor state is not in the snapshot: every actor starts again as biped_new does (the positions come back with it) */
    memcpy(cam,checkpoint.eye,12);yaw=checkpoint.yaw;pitch=checkpoint.pitch;campaign_armed=checkpoint.armed;
    weapon.melee_ticks=0;air_time=0;   /* no swing survives a revert */
    actor_death_reset(0);   /* M4: the bodies and the pending weapon drops belong to deaths the revert undid; the animators came back with the snapshot */
    player_death_reset();   /* M4: the revert clock and the dead camera end with the death (the checkpoint was saved by a living player) */
    dialogue_stop();dialogue_music_stop();
    voice_read=voice_write=0;voice_started=0;
    campaign_music=checkpoint.music;campaign_music_volume=checkpoint.music_volume;campaign_music_alt=checkpoint.music_alt;
    player_head=checkpoint.head;player_fall=checkpoint.fall;player_grounded=checkpoint.grounded;
    hud_hide=checkpoint.hud_hide;hud_blink=checkpoint.hud_blink;
    player_input_off=checkpoint.player_input_off;cinematic_on=checkpoint.cinematic_on;look_invert_script=checkpoint.look_invert_script;
    player_max_body=checkpoint.player_max_body;player_max_shield=checkpoint.player_max_shield;scam=checkpoint.scam;
    apply_scripted_objects();   /* the created / destroyed objects come back with the campaign state */
    vehicle_checkpoint_restore();   /* P-B6: the saved vehicle table and seat come back with the BSP load that follows (a saved game: placements, on foot) */
    return 0;
}

/* ---- the campaign save on the VMU (ROADMAP M6, docs/SAVEGAME.md) ----
 * The last checkpoint is written when the player quits to the title or abandons, and the finished map when it is won (OpenCE
 * game_state_save_to_persistent_storage, game_state.c:375, writes the checkpoint). Continue builds a fresh campaign of the saved
 * map, puts the saved state where a checkpoint would be and restores it (game_state_try_and_load_from_persistent_storage :989). What is
 * not kept: projectiles, dropped weapons, bodies, the AI's squad state (units restart their command lists and fights from where they stood)
 * and anything in flight (sounds, effects). */
_Static_assert(SAVE_MAX_DEVICES == CAMPAIGN_MAX_OBJECTS, "the save keeps one device record per object name");
_Static_assert(SAVE_MAX_GROUPS == DEVICE_GROUPS, "the save keeps every device group");
static char save_message[80];

typedef struct { float d2; uint16_t index; } save_key_t;
static int save_key_cmp(const void *a,const void *b) {
    float x=((const save_key_t *)a)->d2,y=((const save_key_t *)b)->d2;
    return x<y ? -1 : x>y ? 1 : 0;
}

static devices_t *save_reference_devices(void) {
    devices_t *ref=malloc(sizeof(*ref));
    if(!ref) return NULL;
    devices_init(ref);
    devices_load_scenario(ref,campaign.doors,campaign.door_count,campaign.groups,campaign.group_count);
    return ref;
}

/* ---- ai_allegiance / ai_allegiance_remove (OpenCE paths relative to OpenCE/source; CONFIRMED unless marked) ----
 *  - ai/ai_script.c:3297 ai_scripting_allegiance(team 0, team 1): nothing for a NONE team; else game_allegiance_create (game/game_allegiance.c:477), which finds the pair's
 *    record or adds one (at most 8: "too many allegiances" is an error() and the pair is dropped) and calls game_allegiance_broken(record, FALSE, FALSE) (:363): the ally and
 *    the friendly bit of both orders are set, so game_team_is_enemy (:192) is false both ways. When one team is the player's and the other the human or the sentinel team the
 *    record is `suspicious` (incident threshold 5, decay time 300 / 450 / 1200 / 2700 ticks by difficulty): game_allegiance_incident counts a betrayal (3) or accident (1)
 *    against the suspicious team and breaks the pair at the threshold (:593; game_allegiance_broken(.., TRUE, FALSE) clears the friendly bit, the ally bit stays).
 *  - ai/ai_script.c:2758 ai_scripting_allegiance_remove: nothing for a NONE team; else game_allegiance_remove (:555) breaks the pair for good (both bits cleared) and drops the record.
 *  - game_allegiance_initialize_for_new_map (:142) starts every map with only each team's own diagonal friendly: gameplay_init does the same, so a new map or a retry from the
 *    map's start has no allegiance. The state lives in gameplay_t.friend_mask: the in-memory checkpoint copies the whole gameplay_t (restore_checkpoint puts it back, so a
 *    revert to a checkpoint made before the script ran un-allies the pair, and the script, restored to the same instant, makes it again), and a saved game keeps it in
 *    save_t.allegiance (savegame.h; allegiance_pack / allegiance_apply).
 * DC adaptations: the player and the marines are one faction (GP_HUMAN), so ai_allegiance player human is the start state and ai_allegiance player flood also allies the Flood
 * with the marines (OpenCE would not); the compiler refuses a pair of one faction (convert_campaign.py allegiance), so the runtime never sees it. NOT MODELLED: the incident
 * counter and betrayal rule (a50's traitor_bitch waits on ai_allegiance_broken), the 8 record limit, and two records that map to one faction pair (c10 allies player+sentinel and
 * human+sentinel: one pair here, so a remove of either would undo both; c10 removes only player+flood). HYPOTHESIS (not traced): the actors re-evaluate their props the next
 * tick, as gameplay.c does for every hostile() test; the max health an actor was given at its variant link (the enemy or friend difficulty row) is not rescaled by a later allegiance. */
static void script_allegiance(uint32_t team_a,uint32_t team_b,int friendly) {
    if(team_a>=CAMPAIGN_GAME_TEAMS || team_b>=CAMPAIGN_GAME_TEAMS) return;   /* campaign.c refuses these rows at load; ai_script.c does nothing for NONE */
    gameplay_set_allegiance(&gameplay,(unsigned)gameplay_faction_of_team((int)team_a),(unsigned)gameplay_faction_of_team((int)team_b),friendly);   /* a pair of one faction or GP_NEUTRAL is refused: nothing changes */
}

/* save_t.allegiance: one bit for each pair of the fighting factions in a fixed order (human+covenant, human+flood, human+sentinel, human+unused6, covenant+flood, covenant+sentinel,
 * covenant+unused6, flood+sentinel, flood+unused6, sentinel+unused6), set when the pair is NOT hostile. gameplay_init's start state is 0. */
_Static_assert(CAMPAIGN_FACTION_LAST==GP_FACTIONS-1,"campaign.h CAMPAIGN_FACTION_LAST is the last port faction");
_Static_assert(SAVE_ALLEGIANCE_PAIRS==(GP_FACTIONS-1)*(GP_FACTIONS-2)/2,"one save bit per pair of the fighting factions");
static uint16_t allegiance_pack(const gameplay_t *g) {
    unsigned bits=0,pair=0;
    for(unsigned a=GP_HUMAN;a<GP_FACTIONS;a++)
        for(unsigned b=a+1;b<GP_FACTIONS;b++,pair++)
            if(!gameplay_factions_hostile(g,a,b)) bits|=1u<<pair;
    return (uint16_t)bits;
}
static void allegiance_apply(gameplay_t *g,unsigned bits) {
    unsigned pair=0;
    for(unsigned a=GP_HUMAN;a<GP_FACTIONS;a++)
        for(unsigned b=a+1;b<GP_FACTIONS;b++,pair++)
            gameplay_set_allegiance(g,a,b,(int)((bits>>pair)&1u));
}

/* The checkpoint (or, for a won map, nothing but the header and the script) as a save; NULL when there is nothing to write. */
static save_t *save_build(int won) {
    if(!campaign_valid || map_info(map_current())->alpha || (!won && !checkpoint_valid)) return NULL;
    save_t *s=calloc(1,sizeof(*s));
    if(!s) return NULL;
    const campaign_snapshot_t *script=won || !checkpoint_valid ? &campaign.state : &checkpoint.script;
    s->map=(uint8_t)map_current();s->difficulty=(uint8_t)script->difficulty;s->won=(uint8_t)(won!=0);s->bsp=(uint16_t)script->bsp;
    s->package_id=campaign.package_id;s->script=*script;
    s->track_count=(uint16_t)campaign.track_count;s->spawn_count=(uint16_t)campaign_package_spawns(&campaign);   /* the runtime rows (campaign.h) are not in the header: a save of a map with none is unchanged */
    memset(s->script.sound_remaining,0,sizeof(s->script.sound_remaining));
    for(int i=0;i<32;i++) s->script.sound_tags[i]=CAMPAIGN_NONE;
    if(won || !checkpoint_valid) return s;
    memcpy(s->eye,checkpoint.eye,sizeof(s->eye));s->yaw=checkpoint.yaw;s->pitch=checkpoint.pitch;s->head=checkpoint.head;
    s->armed=(uint8_t)checkpoint.armed;s->hud_hide=checkpoint.hud_hide;s->hud_blink=checkpoint.hud_blink;
    s->input_off=(uint8_t)checkpoint.player_input_off;s->cinematic_on=(uint8_t)checkpoint.cinematic_on;s->look_invert=(int8_t)checkpoint.look_invert_script;
    s->max_body=checkpoint.player_max_body;s->max_shield=checkpoint.player_max_shield;
    s->allegiance=allegiance_pack(&checkpoint.combat);   /* the pairs ai_allegiance allied before the checkpoint */
    ai_senses_get(&checkpoint.ai,s->blind,s->deaf);     /* the encounters ai_set_blind / ai_set_deaf switched off before the checkpoint */
    s->music=checkpoint.music;s->music_alt=(uint32_t)checkpoint.music_alt;s->music_volume=(uint8_t)checkpoint.music_volume;
    const gameplay_player_t *p=&checkpoint.combat.player;
    s->health=p->health;s->shield=p->shield;s->grenades=p->grenades;s->plasma_grenades=p->plasma_grenades;s->grenade_type=p->grenade_type;s->shield_off=p->shield_off;
    const weapon_t *w=&checkpoint.weapon;
    s->weapon_kind=(uint8_t)(w->kind<WPN_TYPES ? w->kind : 0);
    for(unsigned k=0;k<WPN_TYPES;k++) {
        const weapon_slot_t *slot=&w->slots[k];
        int active=k==w->kind;   /* the active weapon's own fields are the truth (weapon.h) */
        s->slots[k]=(save_slot_t){(uint8_t)(slot->owned!=0),(uint8_t)((active ? w->overheated : slot->overheated)!=0),
                                  (uint16_t)(active ? w->mag : slot->mag),(uint16_t)(active ? w->reserve : slot->reserve),
                                  active ? w->heat : slot->heat,active ? w->age : slot->age};
    }
    /* the units: every one the checkpoint knows, as the persistent record it would leave on a suspend, nearest the eye first */
    gameplay_t *g=malloc(sizeof(*g));
    if(g) {
        *g=checkpoint.combat;
        for(int k=0;k<GP_MAX_ACTORS;k++) gameplay_suspend_actor(g,k);
        save_key_t *keys=malloc(sizeof(*keys)*GP_MAX_PERSISTENT);
        unsigned count=0;
        for(unsigned k=0;keys && k<g->persistent_count;k++) {
            const gameplay_persistent_t *r=&g->persistent[k];
            if(r->id==GP_INVALID_ID || r->dead) continue;
            float dx=r->pos[0]-s->eye[0],dy=r->pos[1]-s->eye[1],dz=r->pos[2]-s->eye[2];
            keys[count++]=(save_key_t){dx*dx+dy*dy+dz*dz,(uint16_t)k};
        }
        if(keys) {
            qsort(keys,count,sizeof(*keys),save_key_cmp);
            if(count>SAVE_MAX_ACTORS) count=SAVE_MAX_ACTORS;
            for(unsigned k=0;k<count;k++) {
                const gameplay_persistent_t *r=&g->persistent[keys[k].index];
                s->actors[k]=(save_actor_t){r->id,{r->pos[0],r->pos[1],r->pos[2]},r->yaw,r->health,r->shield,r->dead,r->waypoint};
            }
            s->actor_count=(uint16_t)count;
            free(keys);
        }
        for(unsigned k=0;k<g->pickup_save_count && s->collected_count<SAVE_MAX_COLLECTED;k++)
            if(!g->pickup_save[k].remaining) s->collected[s->collected_count++]=g->pickup_save[k].id;
        free(g);
    }
    /* the devices and their groups: only what differs from the scenario's start (save_world.c) */
    devices_t *ref=save_reference_devices();
    if(ref) {
        save_world_capture_devices(s,&checkpoint.doors,ref);
        free(ref);
    }
    /* the vehicle table of the checkpoint (F11, work item H): ships mid path, riders by spawn id, cargo links; not the player's own seat. A rider that only knows its actor slot is
     * written by the spawn id of that slot's unit in the SAME checkpoint (checkpoint.combat), because slots are not the same after a load. */
    if(checkpoint.vehicles_valid && checkpoint.vehicles_bsp==(int)script->bsp) {
        int32_t spawn_of_slot[GP_MAX_ACTORS];
        for(int k=0;k<GP_MAX_ACTORS;k++) {
            const gameplay_actor_t *a=&checkpoint.combat.actors[k];
            spawn_of_slot[k]=a->occupied && a->id<campaign.spawn_count ? (int32_t)a->id : -1;
        }
        save_world_capture_vehicles(s,&checkpoint.vehicles,spawn_of_slot,GP_MAX_ACTORS);
    }
    return s;
}

/* Writes the save and keeps the words the menu shows. A VMU write stalls the machine for a moment: only called between screens. */
static void save_write(int won) {
    save_message[0]=0;
    save_t *s=save_build(won);
    if(!s) return;
    static uint8_t blob[SAVE_MAX_BYTES];
    size_t size=save_pack(s,blob,sizeof(blob));
    free(s);
    if(!size) { snprintf(save_message,sizeof(save_message),"Game not saved: too much to keep.");return; }
    loading_show("Saving game","VMU");
    switch(save_vmu_write(blob,size)) {
    case SAVE_VMU_OK: snprintf(save_message,sizeof(save_message),won ? "Level complete: saved to VMU." : "Game saved to VMU (%u blocks).",(unsigned)((size+SAVE_FILE_OVERHEAD+SAVE_BLOCK-1)/SAVE_BLOCK));break;
    case SAVE_VMU_NONE: snprintf(save_message,sizeof(save_message),"No VMU: game not saved.");break;
    case SAVE_VMU_FULL: snprintf(save_message,sizeof(save_message),"VMU full: game not saved.");break;
    default: snprintf(save_message,sizeof(save_message),"VMU write failed: game not saved.");break;
    }
}

const char *level_save_message(void) { return save_message; }

int level_save_peek(unsigned *map,unsigned *difficulty,int *won) {
    size_t size=0;
    uint8_t *blob=save_vmu_read(&size);
    if(!blob) return 0;
    save_info_t info;
    int ok=save_peek(&info,blob,size)==SAVE_OK && info.map<MAP_COUNT;
    free(blob);
    if(!ok) return 0;
    if(map) *map=info.map;
    if(difficulty) *difficulty=info.difficulty;
    if(won) *won=info.won;
    return 1;
}

/* The saved state in place of the checkpoint (restore_checkpoint then does the rest, as for a retry). The campaign is the freshly loaded one of the
 * saved map; -1 when the save does not belong to this package. */
static int level_ping_clip(void *user, int actor, unsigned kind, unsigned side, unsigned part);   /* gameplay.c ping clip query, below */
static int save_apply(const save_t *s) {
    if(s->package_id!=campaign.package_id || s->track_count!=campaign.track_count || s->spawn_count!=campaign_package_spawns(&campaign) || s->script.generation!=campaign.package_id) return -1;
    checkpoint.script=s->script;
    campaign_dynamic_rebuild(&campaign,&checkpoint.script);   /* the carrier's forms the save kept: their rows, before ai_reset reads them */
    gameplay_init(&checkpoint.combat,s->difficulty,7);gameplay_set_ping_clip_query(level_ping_clip,NULL);
    allegiance_apply(&checkpoint.combat,s->allegiance);
    gameplay_player_t *p=&checkpoint.combat.player;
    p->health=s->health;p->shield=s->shield;p->grenades=s->grenades;p->plasma_grenades=s->plasma_grenades;p->grenade_type=s->grenade_type;p->shield_off=s->shield_off;
    p->god_mode=(uint8_t)god_mode;p->invulnerable=(uint8_t)god_mode;
    for(unsigned k=0;k<s->actor_count && checkpoint.combat.persistent_count<GP_MAX_PERSISTENT;k++) {
        const save_actor_t *a=&s->actors[k];
        gameplay_persistent_t *r=&checkpoint.combat.persistent[checkpoint.combat.persistent_count++];
        memset(r,0,sizeof(*r));
        r->id=a->id;memcpy(r->pos,a->pos,sizeof(r->pos));r->yaw=a->yaw;r->health=a->health;r->shield=a->shield;r->dead=a->dead;r->waypoint=a->waypoint;
    }
    for(unsigned k=0;k<s->collected_count && checkpoint.combat.pickup_save_count<GP_MAX_PERSISTENT;k++) {
        gameplay_pickup_save_t *r=&checkpoint.combat.pickup_save[checkpoint.combat.pickup_save_count++];
        memset(r,0,sizeof(*r));
        r->id=s->collected[k];   /* nothing remaining: gameplay_spawn_pickup reports it taken */
    }
    devices_init(&checkpoint.doors);
    devices_load_scenario(&checkpoint.doors,campaign.doors,campaign.door_count,campaign.groups,campaign.group_count);
    save_world_apply_devices(&checkpoint.doors,s);
    weapon_init(&checkpoint.weapon);
    weapon_t *w=&checkpoint.weapon;
    for(unsigned k=0;k<WPN_TYPES;k++) {
        w->slots[k]=(weapon_slot_t){s->slots[k].mag,s->slots[k].reserve,s->slots[k].owned,s->slots[k].overheated,s->slots[k].heat,s->slots[k].age};
    }
    w->kind=s->weapon_kind<WPN_TYPES ? s->weapon_kind : 0;
    w->slots[w->kind].owned=1;
    w->mag=w->slots[w->kind].mag;w->reserve=w->slots[w->kind].reserve;w->heat=w->slots[w->kind].heat;w->age=w->slots[w->kind].age;
    w->overheated=(uint8_t)w->slots[w->kind].overheated;
    memcpy(checkpoint.combat.player_pos,s->eye,12);
    memcpy(checkpoint.eye,s->eye,12);checkpoint.yaw=s->yaw;checkpoint.pitch=s->pitch;checkpoint.armed=s->armed;
    checkpoint.head=s->head>0.0f ? s->head : COLL_HEAD;checkpoint.fall=0;checkpoint.grounded=0;
    checkpoint.music=s->music;checkpoint.music_volume=s->music_volume;checkpoint.music_alt=(int)s->music_alt;
    checkpoint.hud_hide=s->hud_hide;checkpoint.hud_blink=s->hud_blink;
    checkpoint.player_input_off=s->input_off;checkpoint.cinematic_on=s->cinematic_on;checkpoint.look_invert_script=s->look_invert;
    checkpoint.player_max_body=s->max_body>0.0f ? s->max_body : 75.0f;checkpoint.player_max_shield=s->max_shield;
    if(s->max_body>0.0f) gameplay_set_player_max(&checkpoint.combat,s->max_body,s->max_shield); else gameplay_set_player_max(&checkpoint.combat,-1.0f,-1.0f);
    checkpoint.combat.player.shield_off=s->shield_off;   /* the setter derives it from the maximum; the save's flag wins as before */
    memset(&checkpoint.scam,0,sizeof(checkpoint.scam));
    /* F11 (work item H): the saved game keeps the vehicle table of the checkpoint (poses, ships mid path, riders, cargo, marines walking to a seat; a driven truck restarts at rest) and the
     * player's seat, as game_state_revert puts every vehicle and the seated player back bit for bit. checkpoint.eye is the spot outside the seat: vehicle_checkpoint_apply snaps the Chief into
     * the seat after the BSP load, and if the table does not come back (no rows, no vehicles.bin, a placement that changed) he stands there on foot and the vehicles start from the object bits. */
    checkpoint.vehicles_valid=0;checkpoint.vehicle_seat=checkpoint.vehicle_seat_slot=-1;
    if(vehicle_ready && s->vehicle_count && save_world_apply_vehicles(&checkpoint.vehicles,s,&vehicle_defs)>0) {
        int seat_slot=-1,seat_index=-1;
        checkpoint.vehicles_valid=1;checkpoint.vehicles_bsp=(int)s->bsp;
        if(save_world_player_seat(&checkpoint.vehicles,&seat_slot,&seat_index)) { checkpoint.vehicle_seat_slot=seat_slot;checkpoint.vehicle_seat=seat_index; }
    }
    ai_reset(&checkpoint.ai,&campaign,&ai_data);
    ai_senses_set(&checkpoint.ai,s->blind,s->deaf);   /* the rest of the encounter state is not kept by a save (it is rebuilt by ai_reset and the units' placement) */
    checkpoint_valid=1;
    return 0;
}

/* fx.c's four particle sheets by tag path: the same bitmap has a different tag index in every map (a10's were hard-coded). */
static void resolve_fx_sheets(void) {
    static const char *const paths[FX_SHEETS] = { "effects\\particles\\flash\\bitmaps\\flash h generic muzzle", "effects\\particles\\flash\\bitmaps\\sparks impact",
                                                 "effects\\particles\\air\\bitmaps\\smoke cloud", "effects\\particles\\flash\\bitmaps\\fire cloud",
                                                 "effects\\decals\\bullet holes\\bitmaps\\plasma burn", "weapons\\needler\\bitmaps\\needler contrail" };
    unsigned found = 0;
    for (uint32_t i = 0; i < asset_tag_count() && found != (1u << FX_SHEETS) - 1u; i++) {
        const char *name = asset_tag_name(i);
        if (!name) continue;
        for (unsigned s = 0; s < FX_SHEETS; s++)
            if (!(found >> s & 1u) && !strcmp(name, paths[s])) { fx_set_sheet_tag(s, i); found |= 1u << s; }
    }
}

/* The map's projectile and response tables (weapons.bin) and the matg grenade types' projectiles, for gameplay.c. */
static void bind_projectile_tables(void) {
    const wpn_projectile_def_t *defs;const wpn_response_t *responses;unsigned def_count,response_count;
    weapon_projectile_tables(&defs,&def_count,&responses,&response_count);
    gameplay_set_projectile_defs(defs,def_count,responses,response_count);
    const wpn_grenade_def_t *frag=weapon_grenade(0),*plasma=weapon_grenade(1);
    gameplay_set_grenade_defs(frag ? frag->projectile_def : WPN_NO_PROJECTILE,plasma ? plasma->projectile_def : WPN_NO_PROJECTILE);
}

static float world_trace(void *user,const float a[3],const float b[3],float radius) {
    unsigned job=frame_profile_enter(&frame_profile,FP_PHYSICS,timer_us_gettime64());
    (void)user;coll_trace_t t;coll_trace(a,b,radius,&t);
    float n[3];float f=devices_trace(&devices,a,b,radius,n);
    frame_profile_enter(&frame_profile,job,timer_us_gettime64());
    return f<t.fraction?f:t.fraction;
}

/* PERF_PLAN phase 6 item 2: the AI line of sight (gameplay_world_t.trace_sight, and src/ai.c's firing position ray). OpenCE ai.c:2286-2335
 * ai_test_line_of_sight: structure + sight-blocking objects (vehicles, scenery, machines: physics/collisions.h:60) with two-sided surfaces
 * ignored (:2335). Here: the BSP's solid hull without the two-sided sheets (coll_trace_vision), placed scenery (objcoll) and the door panels
 * (devices_trace). AI seeing through glass, grates and foliage sheets is OpenCE behaviour. Vehicles do not block (not in either table). */
static float world_trace_sight(void *user,const float a[3],const float b[3]) {
    unsigned job=frame_profile_enter(&frame_profile,FP_PHYSICS,timer_us_gettime64());
    (void)user;coll_trace_t t,s;coll_trace_vision(a,b,&t);
    if(objcoll_trace(a,b,0.0f,&s) && s.fraction<t.fraction) t.fraction=s.fraction;
    float n[3];float f=devices_trace(&devices,a,b,0.0f,n);
    frame_profile_enter(&frame_profile,job,timer_us_gettime64());
    return f<t.fraction?f:t.fraction;
}

/* PERF_PLAN phase 6 item 1 / phase 7: the PVS gate (gameplay_world_t.coarse_vis; OpenCE ai.c:2314 scenario_test_pvs before any sight ray,
 * encounters.c:704-716 the dormancy desire from the players' PVS). A body is -1 the player, else an actor slot; its cluster is cached with the
 * feet it was found at and looked up again (one BSP point descent) once the body moved 0.25 wu or a BSP load replaced the PVS. Unknown
 * cluster (no PVS on the disc, a probe in solid): 1, possible, so the port never rejects or sleeps on a lookup it could not make. */
#define VIS_BODIES (GP_MAX_ACTORS+1)
static int16_t vis_cluster[VIS_BODIES];
static float vis_cluster_at[VIS_BODIES][3];
static uint32_t vis_cluster_epoch[VIS_BODIES], vis_epoch;
static const uint32_t *vis_cluster_pvs;
static int body_cluster(int body) {
    const float *feet=body<0 ? gameplay.player_pos : gameplay.actors[body].pos;
    int k=body+1;
    float dx=feet[0]-vis_cluster_at[k][0],dy=feet[1]-vis_cluster_at[k][1],dz=feet[2]-vis_cluster_at[k][2];
    if(vis_cluster_epoch[k]!=vis_epoch || dx*dx+dy*dy+dz*dz>0.25f*0.25f) {
        float probe[3]={feet[0],feet[1],feet[2]+0.3f};   /* off the floor: the feet point itself can sit on the solid side */
        vis_cluster[k]=(int16_t)cluster_at(probe);memcpy(vis_cluster_at[k],feet,12);vis_cluster_epoch[k]=vis_epoch;
    }
    return vis_cluster[k];
}
static int world_coarse_vis(void *user,int a,int b) {
    (void)user;
    if(!pvs || a<-1 || b<-1 || a>=GP_MAX_ACTORS || b>=GP_MAX_ACTORS) return 1;
    if(vis_cluster_pvs!=pvs) { vis_cluster_pvs=pvs;vis_epoch++; }
    int ca=body_cluster(a),cb=body_cluster(b);
    if(ca<0 || cb<0 || (uint32_t)ca>=pvs_count || (uint32_t)cb>=pvs_count) return 1;
    return (int)(pvs[(uint32_t)ca*pvs_words+((uint32_t)cb>>5)]>>((uint32_t)cb&31u)&1u);
}

/* world_trace plus the surface normal of whichever of the BSP and the door panels is hit first (projectile reflection and attach). */
static float world_trace_n(void *user,const float a[3],const float b[3],float radius,float normal[3]) {
    unsigned job=frame_profile_enter(&frame_profile,FP_PHYSICS,timer_us_gettime64());
    (void)user;coll_trace_t t;coll_trace(a,b,radius,&t);
    float dn[3]={0,0,1};float f=devices_trace(&devices,a,b,radius,dn);
    frame_profile_enter(&frame_profile,job,timer_us_gettime64());
    if(f<t.fraction) { memcpy(normal,dn,12);return f; }
    if(t.fraction<1) memcpy(normal,t.normal,12);
    return t.fraction;
}

/* world_trace plus what was struck, for the player's melee fan (units.c:9062 collision_test_vector): the BSP surface's material type and
 * the id of the door panel hit first. A door's own collision material is not baked (the coll model tags are traced without one), so a
 * door reports COLL_MATERIAL_NONE: its bash opens it (machine_try_to_open_with_damage) but plays no material sound. */
static float world_trace_m(void *user,const float a[3],const float b[3],float radius,unsigned *material,int *device) {
    unsigned job=frame_profile_enter(&frame_profile,FP_PHYSICS,timer_us_gettime64());
    (void)user;coll_trace_t t;coll_trace(a,b,radius,&t);
    float dn[3];int id=-1;float f=devices_trace_hit(&devices,a,b,radius,dn,&id);
    frame_profile_enter(&frame_profile,job,timer_us_gettime64());
    if(f<t.fraction) { *material=COLL_MATERIAL_NONE;*device=id;return f; }
    *material=t.fraction<1 ? t.material : COLL_MATERIAL_NONE;*device=-1;
    return t.fraction;
}

/* The fall / jump trace of the player's body (feet sphere at a, head sphere `head` above) clipped by the machines' collision, as bipeds.c collides with
 * every machine's coll tag (physics/collisions.c): the nearer hit of the BSP trace t and the devices wins, the normal faces the mover. Without it the
 * extended a30 bridge would be a ghost: the player's gravity trace only knew the BSP and the scenery. */
static void body_devices_clip(const float a[3],const float b[3],float head,coll_trace_t *t) {
    if(!campaign_mode || !devices.count) return;
    float n[3],hn[3];
    float ha[3]={a[0],a[1],a[2]+head},hb[3]={b[0],b[1],b[2]+head};
    float f=devices_trace(&devices,a,b,COLL_RADIUS,n);
    float hf=devices_trace(&devices,ha,hb,COLL_RADIUS,hn);
    if(hf<f) { f=hf;memcpy(n,hn,12); }
    if(f<t->fraction) { t->fraction=f;memcpy(t->normal,n,12);t->material=COLL_MATERIAL_NONE;t->push[0]=t->push[1]=0.0f; }
}

/* The FALLBACK mover (no .dcm, a stale one, a short heap: amove_on() is 0): the static BSP slide with no step-up (coll_slide_height), then the moving door panels clip that
 * motion. A low door lip is a wall here. The old device_step (a second step-up invention, for the door lips) was removed with the BSP one; measured with the REAL open pose
 * (tests/door_open_walk_test.c, docs/PERF_NOTES.md "K2-C3"): in a10 and d40 about 2.5% of the door-axis lines of the open pose end at a threshold a 0.12 wu raise would clear, the
 * rest pass or meet a panel standing beside the opening. The fallback: a disc cannot lack the files (a missing .dcm is a build failure, tests/test_campaign_staging.py), but a short heap can still select it (a30 pod and bridge are stuck then). */
static int move_body(float pos[3],const float delta[3],float head) {
    float origin[3];memcpy(origin,pos,12);
    int blocked=coll_slide_height(pos,delta,head);
    if(!campaign_mode) return blocked;
    float n[3],head_a[3]={origin[0],origin[1],origin[2]+head};
    float head_b[3]={pos[0],pos[1],pos[2]+head};
    float frac=devices_trace(&devices,head_a,head_b,COLL_RADIUS,n);
    float feet_n[3],feet_frac=devices_trace(&devices,origin,pos,COLL_RADIUS,feet_n);
    if(feet_frac<frac) { frac=feet_frac;memcpy(n,feet_n,12); }
    if(frac<1) {
        shz_vec3_t start=shz_vec3_init(origin[0],origin[1],origin[2]);
        shz_vec3_t finish=shz_vec3_init(pos[0],pos[1],pos[2]);
        shz_vec3_t motion=shz_vec3_sub(finish,start);
        shz_vec3_t remainder=shz_vec3_scale(motion,1-frac);
        shz_vec3_t contact=shz_vec3_lerp(start,finish,frac);
        shz_vec3_t normal=shz_vec3_init(n[0],n[1],n[2]);
        remainder=shz_vec3_sub(remainder,shz_vec3_scale(normal,shz_vec3_dot(remainder,normal)));
        pos[0]=contact.x;pos[1]=contact.y;pos[2]=contact.z;
        float remain[3]={remainder.x,remainder.y,remainder.z};
        float candidate[3];memcpy(candidate,pos,12);coll_slide_height(candidate,remain,head);
        float f=devices_trace(&devices,pos,candidate,COLL_RADIUS,n);
        for(int k=0;k<3;k++) pos[k]+=(candidate[k]-pos[k])*f;
        blocked=1;
    }
    return blocked;
}

/* ---- the gameplay actors on OpenCE's biped mover (src/actor_mover.c over src/bipmove.c; docs/PERF_NOTES.md "Actors on OpenCE's mover") ----
 * OpenCE: bipeds.c biped_update_moving :3534 -> biped_update_physics :2371 -> collision_move_pill :2633 (the AI biped is ONE sphere, biped_get_physics_pill :664), the support rule
 * :2842 decides the ground plane and the airborne flag, gravity :2432. The mover owns the state of every actor slot (ground plane, velocity, airborne); the old coll_slide_height path
 * (move_body + coll_ground below) runs when the BSP has no .dcm or the mover refused to load (amove_load printed why); since K2 it has no step-up.
 * Not features of the move yet (bipmove.h "Objects"): the door panels. They clip the finished step as before (devices_trace, the sphere of the biped's radius), stopping at the
 * contact and sliding the rest of the step along it through the mover once. Door lips are WALLS for an actor on this path (and for the player's: K2-C3 measured how many, tests/door_open_walk_test.c).
 * Placed scenery is a feature source of the mover itself (objcoll.c objcoll_gather -> bipmove.c append_part: stage 6, collisions.c:930-960), no post clip. */
static amove_body_t actor_who(const gameplay_actor_t *a) {
    amove_body_t w={a->id,a->variant_tag,a->kind,0,a->yaw};
    return w;
}
static float bip_world_clip(const float origin[3],const float pos[3],float radius,float lift,float normal[3]) {
    float f=1.0f;
    if(campaign_mode && devices.count) {
        float a[3]={origin[0],origin[1],origin[2]+lift},b[3]={pos[0],pos[1],pos[2]+lift},n[3];
        f=devices_trace(&devices,a,b,radius,n);
        if(f<1.0f) memcpy(normal,n,12);
    }
    return f;
}
/* One step of a body that keeps state, then the door panel clip. pos = feet. Returns 1 when blocked. */
static int bip_step(unsigned body,const amove_body_t *who,float pos[3],const float delta[3]) {
    float origin[3];memcpy(origin,pos,12);
    int blocked=amove_step(body,who,gameplay.tick,pos,delta);
    float radius=amove_radius(who),lift=amove_origin_lift(who),n[3];
    float f=bip_world_clip(origin,pos,radius,lift,n);
    if(f<1.0f) {
        shz_vec3_t start=shz_vec3_init(origin[0],origin[1],origin[2]),finish=shz_vec3_init(pos[0],pos[1],pos[2]);
        shz_vec3_t rest=shz_vec3_scale(shz_vec3_sub(finish,start),1.0f-f),contact=shz_vec3_lerp(start,finish,f),normal=shz_vec3_init(n[0],n[1],n[2]);
        rest=shz_vec3_sub(rest,shz_vec3_scale(normal,shz_vec3_dot(rest,normal)));
        pos[0]=contact.x;pos[1]=contact.y;pos[2]=contact.z;
        amove_moved(body,pos);
        float leg[3]={rest.x,rest.y,0.0f};
        if(leg[0]*leg[0]+leg[1]*leg[1]>1.0e-8f) {   /* the rest of the step along the panel, through the mover (the walls still count) */
            float mid[3];memcpy(mid,pos,12);
            amove_step(body,who,gameplay.tick,pos,leg);
            float g=bip_world_clip(mid,pos,radius,lift,n);
            if(g<1.0f) { for(int k=0;k<3;k++) pos[k]=mid[k]+(pos[k]-mid[k])*g;amove_moved(body,pos); }
        }
        blocked=1;
    }
    return blocked;
}
/* The stateless walk of a kind (steering probes, a body with no slot): nothing is stored. Returns 1 when blocked. */
static int bip_probe(const amove_body_t *who,float pos[3],const float delta[3],float *reach) {
    float origin[3];memcpy(origin,pos,12);
    float r=1.0f;
    int blocked=amove_probe_reach(who,pos,delta,&r);
    float n[3],f=bip_world_clip(origin,pos,amove_radius(who),amove_origin_lift(who),n);
    if(f<1.0f) { for(int k=0;k<3;k++) pos[k]=origin[k]+(pos[k]-origin[k])*f;blocked=1;r*=f; }
    if(reach) *reach=r;   /* the share of the walk the body got along its own path (a slope is not a block), then the door / prop clip */
    return blocked;
}

/* ---- the player on the same mover (src/actor_mover.c amove_player_step; docs/PERF_NOTES.md "K2: the player on OpenCE's mover") ----
 * OpenCE: the player runs the same biped_update_moving :3534 -> biped_update_physics :2371 -> collision_move_pill :2633 as every biped, with a pill (biped_get_physics_pill :664:
 * height from the crouch blend) instead of one sphere. The port keeps its own velocity model (speed, instant acceleration, jump, crouch blend, gravity) and the mover only turns it
 * into a position and a ground / airborne answer. Like the actors the door panels clip the finished step (both spheres of the pill), the rest of the step slides along the level
 * (and its scenery, which is a feature source of the mover) through the mover; a panel top the body lands on is its floor (the extended a30 bridge). */
static float player_clip(void *user,const float a[3],const float b[3],float height,float normal[3]) {
    float f=1.0f,r=amove_player_radius();
    (void)user;
    if(!(campaign_mode && devices.count)) return f;
    for(int s=0;s<2;s++) {
        float pa[3]={a[0],a[1],a[2]+(s ? height : 0.0f)},pb[3]={b[0],b[1],b[2]+(s ? height : 0.0f)};
        float n[3],df=devices_trace(&devices,pa,pb,r,n);
        if(df<f) { f=df;memcpy(normal,n,12); }
    }
    return f;
}
/* One frame of the walking player. feet = the lower sphere's centre. move = the world xy step (the port's desired velocity times dt). Updates fall_speed (wu/s down) and grounded;
 * *impact is the landing speed (wu/s) when this frame landed, else 0. Returns the mover's "blocked by a wall". Call only while amove_on(). */
static int player_walk_bip(float feet[3],const float move[3],const float heading[2],float dt,float head,float *fall_speed,int *grounded,float *impact) {
    uint64_t t0=timer_us_gettime64();
    float crouch=shz_clampf((COLL_HEAD-head)*shz_invf(COLL_HEAD-COLL_CROUCH_HEAD),0.0f,1.0f);
    amove_player_in_t in={{move[0],move[1]},{heading[0],heading[1]},dt,crouch,*fall_speed,!*grounded};
    amove_player_out_t out;
    float origin[3];
    *impact=0.0f;
    if(amove_player_step(&in,feet,&out)) return 0;
    memcpy(origin,out.start,12);   /* the clip sweeps from where the step started (a placement may have been lifted out of a wall first) */
    *fall_speed=out.fall_speed;*grounded=out.grounded;*impact=out.impact;
    amove_clip_t clip;   /* the door panels clip the finished step (the props are features of the mover) */
    amove_player_clip(origin,feet,crouch,player_clip,NULL,&clip);
    if(clip.on_floor) {   /* a floor the mover does not know: a panel, the bridge */
        if(!out.grounded) *impact=*fall_speed>0.0f ? *fall_speed : 0.0f;
        *fall_speed=0.0f;*grounded=1;
        amove_player_on_floor(clip.floor_normal);
    } else if(clip.ceiling && *fall_speed<0.0f) *fall_speed=0.0f;   /* a jump under a lintel */
    amove_add_us((uint32_t)(timer_us_gettime64()-t0));
    return out.blocked;
}

/* The stateless move (gameplay_world_t.move, the steering probes' fallback, a corpse with the mover off). */
static int actor_move(void *user,float pos[3],const float delta[3]) {
    uint64_t t0=timer_us_gettime64();
    unsigned job=frame_profile_enter(&frame_profile,FP_PHYSICS,t0);
    (void)user;
    PERF_ADD(trace_move);
    int blocked;
    if(amove_on()) {
        amove_body_t who={GP_INVALID_ID,GP_INVALID_ID,GP_MARINE,0,0.0f};   /* no identity: the marine's row (the radius and slope limit of the most common biped) */
        blocked=bip_probe(&who,pos,delta,NULL);
    } else {
        pos[2]+=COLL_RADIUS;
        blocked=move_body(pos,delta,COLL_HEAD);
        coll_ground(pos,.4f);pos[2]-=COLL_RADIUS;
    }
    uint64_t t1=timer_us_gettime64();
    frame_profile_enter(&frame_profile,job,t1);
    if(amove_on()) amove_add_us((uint32_t)(t1-t0));
    return blocked;
}
/* gameplay_world_t.move_actor: the walking actor in `slot` (gameplay.c move_actor and the melee advance). */
static int actor_move_slot(void *user,int slot,float pos[3],const float delta[3]) {
    if(!amove_on() || slot<0 || slot>=GP_MAX_ACTORS) return actor_move(user,pos,delta);
    uint64_t t0=timer_us_gettime64();
    unsigned job=frame_profile_enter(&frame_profile,FP_PHYSICS,t0);
    PERF_ADD(trace_move);
    amove_body_t who=actor_who(&gameplay.actors[slot]);
    int blocked=bip_step((unsigned)slot,&who,pos,delta);
    uint64_t t1=timer_us_gettime64();
    frame_profile_enter(&frame_profile,job,t1);
    amove_add_us((uint32_t)(t1-t0));
    return blocked;
}
/* Gravity for the actors that are in the air and did not walk (amove_settle): OpenCE runs the physics of every biped every tick. */
static int settle_slot_of(void *user,unsigned body,amove_slot_t *out) {
    (void)user;
    if(body>=GP_MAX_ACTORS) return 0;   /* a corpse only slides with its clip (corpse_tick) */
    gameplay_actor_t *a=&gameplay.actors[body];
    if(!a->occupied || a->state==GP_DEAD || a->dormant || (a->ai_flags&GP_AI_SEATED)) return 0;
    out->pos=a->pos;out->who=actor_who(a);
    return 1;
}
static void actor_fall_kills(void);   /* below, with combat_world */
static void actor_settle(void) {
    if(!amove_on()) return;
    uint64_t t0=timer_us_gettime64();
    if(amove_settle(gameplay.tick,settle_slot_of,NULL)) amove_add_us((uint32_t)(timer_us_gettime64()-t0));
    actor_fall_kills();
}

/* ---- M4: persistent actor animators, pings, deaths and bodies (docs/WEAPON_AUDIT.md M4) ----
 * OpenCE (CONFIRMED unless marked, paths from OpenCE/source):
 *  - units/units.c:unit_animation_compute_interpolation_frame_count 10027-10050: an ordinary state change (idle <-> move, a hard ping's
 *    return to its desired state, 10440-10450) blends 6 ticks; units.c:6804 object_start_interpolation(unit, 3) for a ping or a kill;
 *    objects/objects.c:1452 object_start_interpolation (a retrigger inside a running blend keeps it when the new count is shorter than
 *    what is left), :3843 the index advances once per tick and the blend ends at index >= count, models/model_animations.c:758 the weight
 *    is (index + 1) / count. DC: the from pose is the frozen (clip, time) of the switch, not a snapshot (pose_layers).
 *  - units.c:unit_ping_animation 6509-6953 picks the clip: soft ping (neither hard nor killed) is an overlay started at frame 0 and cleared
 *    when its counter reaches the last frame (10300-10310: frames 0..n-2 show); a hard ping replaces the base state and returns to the
 *    desired state at the end of its clip (plays every frame); a kill plays once and holds frame_count - 2 (10351-10391). The permutation
 *    is chosen up front (anim_damage_pick, model_animations.c:692), the direction falls back to FRONT when a left / right / back clip is
 *    the front entry's chain (6837-6872), and a hard ping or a kill turns the unit to the damage (6902-6950, unit_align_facing) unless the
 *    biped has `don't reface during pings`.
 *  - bipeds.c:biped_update_moving 3643-3774: the clip's frame_info moves a dying biped every tick until the clip's last frame (corpse_motion).
 *  - units.c:6817-6834: the weapon is dropped weapon_drop_delay ticks after the death; everything else at the death (unit_died, 2743).
 * DC adaptations: the body is a corpse_pool entry (16 slots, not an object pool) driven by corpse_step + actor_move; the gameplay actor
 * slot stays "dying" for the clip's length (gameplay_set_death_duration) so slot reuse, autosave and the danger test see it; no airborne
 * death (the DC actors never leave the ground), no limp body physics (CPU), no root motion for a hard ping (gameplay.c keeps moving the actor). */
#define PING_BLEND_TICKS DEATH_BLEND_TICKS
_Static_assert((int)GP_SIDE_FRONT == (int)ANIM_DAMAGE_FRONT && (int)GP_SIDE_LEFT == (int)ANIM_DAMAGE_LEFT &&
               (int)GP_SIDE_RIGHT == (int)ANIM_DAMAGE_RIGHT && (int)GP_SIDE_BACK == (int)ANIM_DAMAGE_BACK, "gameplay.c sides are the antr direction rows");
_Static_assert((int)GP_PART_GUT == (int)ANIM_PART_GUT && (int)GP_PART_CHEST == (int)ANIM_PART_CHEST && (int)GP_PART_HEAD == (int)ANIM_PART_HEAD,
               "gameplay.c parts are the antr part rows");

static uint32_t animator_tick;   /* the gameplay tick the actor animators have been advanced to */
/* A ping seen by combat_event, started by sync_actor_models at its own tick (a frame can span several ticks). */
typedef struct { uint32_t id, tick; uint8_t pending; } actor_ping_t;
static actor_ping_t actor_ping[GP_MAX_ACTORS];
/* ---- AI melee animation (OpenCE, all CONFIRMED unless marked; paths relative to OpenCE/source) ----
 *  - ai/action_charge.c:714 -> units/units.c:4334 unit_melee_attack_begin: a unit not in hard ping, dying, a seat transition, ai impulse, another melee,
 *    a grenade throw, a resurrect or a leap (4345-4361) takes unit_animation_set_state(_unit_state_melee_attack) (4388), or melee_airborne when its biped
 *    is airborne; melee_attack_state = 1 (4412). gameplay.c melee_try_strike is that call: GP_EVENT_ACTOR_MELEE, melee_state GP_MELEE_SWING, melee_age 0.
 *  - units.c:10501 unit_animation_set_state: the clip is the stand seat's weapon CLASS animation _unit_weapon_class_animation_melee_attack (10611; units.h
 *    :294, the 40th of the list) of the class unit_set_or_test_seat_and_weapon_label (8151) chose for the unit's weapon label, a permutation drawn with
 *    animation_choose_random_permutation_internal (10753), started at frame 0 with object_start_interpolation(6) (10762 unit_animation_compute_
 *    interpolation_frame_count: 6 for every state but idle/turn <-> idle/turn and the landings). A state with no clip is refused (10739: the melee
 *    states are not in unit_animation_state_can_be_entered_without_animation), which unit_melee_attack_begin reports as no swing.
 *  - units.c:10312-10341 unit_update_animation: one frame a tick; the counter reaching the key frame (animation_update result 1) calls unit_cause_melee_damage
 *    (8840, gameplay.c melee_blow); reaching the last frame (result 2) ends the state and applies the desired state again (10445-10496, 6 tick blend), so
 *    the clip shows frames 0 .. n - 2. The unit state is melee_attack for all of it: a weapon overlay cannot start (3533 anim_overlay_may_start).
 *    unit_preprocess_node_orientations (11327) puts a running weapon overlay and the soft ping over the base clip whatever the state (pose_layers).
 *  - units.c:1342 unit_get_melee_range_and_ticks reads the same slot WITHOUT the permutation pick (the head clip): it times the CHARGE (the strike test,
 *    gameplay.c melee_try_strike reads the head's key tick), while the picked permutation times the swing itself (10312 unit_update_animation).
 * DC adaptations: the clip is the pose of gameplay_actor_t.melee_age, not a counter of its own, so the blow and the animation cannot drift apart and a
 * checkpoint restored in a swing resumes it (melee_state is in the snapshot, the animator is not): base.t = max(melee_age - 1, 0). gameplay.c's
 * melee_swing lands the blow on the tick that starts with melee_age == key tick and then counts it up, so the key frame is on screen on the tick of the
 * blow (OpenCE: the counter reaching the key frame is the blow, 10326), and the last frame shown is frame_count - 2 like OpenCE's.
 * The permutation (10753 animation_choose_random_permutation_internal; the sword class' "stand sword melee%0" 28 frames key 15 -> "%1" 35 frames key 13, the
 * flood elite's 51 -> 37 frames, a 0.5 cumulative head weight on both) is gameplay.c's draw, NOT the level's: gameplay.c melee_try_strike draws it from the game
 * state stream as the swing begins and times the whole swing and the blow from that permutation's numbers (melee_picked), so the level must show the same
 * clip or the animation and the blow drift (the head clip ends 7 ticks before the sword's %1 swing does). GP_EVENT_ACTOR_MELEE carries it in target[2]
 * (actor_melee_t.perm); a swing the animator first sees without its event (a checkpoint restored in a swing) takes it from the actor
 * (gameplay_actor_melee_perm: melee_perm is in the gameplay_t snapshot). actor_melee_clip walks the DCMC chain `perm` links from the head
 * (anim_melee_next), the chain animation_choose_random_permutation_internal (model_animations.c:692) walks with gameplay.c's draw in place of its own; a bake
 * that cut the chain plays the head. The melee airborne clip is not played (the actors never leave the ground). The animation sound (the clip's `sound` reference) and the hit sound (units.c:8802 unit_melee_sound)
 * are not played: the sfx pack carries neither and gameplay.c reports no hit material.
 * Level-side per actor slot, runtime only like actor_ping (actor_death_reset and a new spawn clear it). pending / tick: GP_EVENT_ACTOR_MELEE is in,
 * sync_actor_models starts the clip at that tick; active: the animator's base clip is the swing (clip), the hard ping end and the locomotion follow
 * of actor_advance stand aside. */
typedef struct { uint32_t id, tick; int16_t clip; uint8_t pending, active, perm; } actor_melee_t;
static actor_melee_t actor_melee[GP_MAX_ACTORS];
/* A weapon that falls weapon_drop_delay ticks after the death (units.c:6817). */
typedef struct { uint32_t id, due; float pos[3]; unsigned kind, reserve, loaded, age_q; } weapon_drop_t;
static weapon_drop_t weapon_drops[GP_MAX_ACTORS];
static unsigned weapon_drop_count;

/* The deterministic gameplay stream (gameplay.c random_next: xorshift32 on gameplay.rng) as a float in [0, 1) for the permutation walk.
 * gameplay.c has no public float draw; this is the same sequence, so a replay and a checkpoint stay deterministic. */
static float gameplay_random01(void) {
    uint32_t x = gameplay.rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    gameplay.rng = x;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

/* The first loaded model of this tag that has a skeleton over its graph (sync_actor_models picks the first match as well). */
static const model_t *animated_model(uint32_t tag) {
    /* the Chief's tag names two models when the level places him too (the placed one keeps the cinematic graph): the body is the one over
     * the player graph 1393 with the damage table */
    if (models && player_body >= 0 && (uint32_t)player_body < model_count && models[player_body].tag == tag)
        return models[player_body].graph && models[player_body].rig ? &models[player_body] : NULL;
    for (uint32_t j = 0; models && j < model_count; j++)
        if (models[j].tag == tag) return models[j].graph && models[j].rig ? &models[j] : NULL;
    return NULL;
}

/* OpenCE biped_update_animation chooses move-front when the throttle is forward; unit_animation_set_state resolves that slot in the
 * same seat / weapon family (the stand seat's weapon class of the weapon label, anims.pak DCWC). */
/* WP7b: the move clip of the direction the throttle has (gameplay.c a->move_dir: the candidate facing, actor_moving.c:2854-2929). OpenCE
 * bipeds.c:3607-3635 picks move_front / +1 back / +2 left / +3 right from throttle.i / throttle.j, and the candidate "left" (the body faces the
 * movement rotated +90 degrees) has throttle.j = -1 (:2680-2699, the unit moves to its right): the move-RIGHT clip, GP_MOVE_FACE_RIGHT the
 * move-LEFT clip. A slot is 0 back, 1 left, 2 right. */
static int move_dir_slot(unsigned dir) {
    return dir == GP_MOVE_BACK ? 0 : dir == GP_MOVE_FACE_RIGHT ? 1 : dir == GP_MOVE_FACE_LEFT ? 2 : -1;
}
static int move_dir_state(unsigned dir) {   /* the ANIM_UNIT_MOVE_* state bipeds.c:3607-3635 derives */
    return dir == GP_MOVE_BACK ? ANIM_UNIT_MOVE_BACK : dir == GP_MOVE_FACE_RIGHT ? ANIM_UNIT_MOVE_LEFT : dir == GP_MOVE_FACE_LEFT ? ANIM_UNIT_MOVE_RIGHT : ANIM_UNIT_MOVE_FRONT;
}

/* The move clip of this actor's weapon class and direction; a class or model without the directional clip falls back to move-front (-1: none). */
static int actor_move_clip(const gameplay_actor_t *a, const model_t *m) {
    int stance = a->weapon < WPN_TYPES ? (int)a->weapon : a->weapon == GP_NO_WEAPON ? WPN_TYPES : -1;   /* the weapon class */
    int slot = move_dir_slot(a->move_dir);
    if (slot >= 0) {
        int clip = stance >= 0 && m->stance_dir[stance][slot] >= 0 ? m->stance_dir[stance][slot] : stance >= 0 && m->stance_idle[stance] >= 0 ? -1 : m->move_dir_clip[slot];
        if (clip >= 0) return clip;
    }
    return stance >= 0 && m->stance_move[stance] >= 0 ? m->stance_move[stance] : m->move;
}

static void actor_locomotion(const gameplay_actor_t *a, const model_t *m, int *idle, int *move) {
    int stance = a->weapon < WPN_TYPES ? (int)a->weapon : a->weapon == GP_NO_WEAPON ? WPN_TYPES : -1;   /* the weapon class */
    *idle = stance >= 0 && m->stance_idle[stance] >= 0 ? m->stance_idle[stance] : m->idle;
    *move = actor_move_clip(a, m);
}

/* Starts a base clip. blend > 0 freezes the pose being left and blends into the new one over `blend` ticks, unless a longer blend is
 * still running (objects.c:1466: restart when blend >= count - index). */
static void animator_start(gameplay_animator_t *an, int anim, int looping, unsigned blend) {
    if (blend && an->base.anim >= 0) {
        unsigned left = an->blend.count ? (unsigned)an->blend.count - an->blend.index : 0u;
        if (blend >= left) {
            an->blend.prev_anim = an->base.anim;
            an->blend.prev_t = an->base.t;
            an->blend.index = 0;
            an->blend.count = (uint8_t)blend;
        }
    }
    an->base.anim = (int16_t)anim;
    an->base.t = 0.0f;
    an->base.looping = (uint8_t)looping;
    an->base.done = 0;
}

/* The base clip by `ticks` 30 Hz ticks: a locomotion loop follows its loop frame (anim_update), a ping or a kill plays once, ignoring the
 * baked `next` (the permutation was chosen up front) and holds its last frame. */
static void animator_advance_base(const anim_set_t *set, gameplay_anim_t *b, unsigned ticks) {
    if (b->anim < 0 || !ticks) return;
    animator_t t = { b->anim, b->t, b->looping, b->done };
    if (b->looping) anim_update(set, &t, (float)ticks / ANIM_FPS);
    else anim_update_oneshot(set, &t, (float)ticks / ANIM_FPS);
    b->t = t.t;
    b->done = (uint8_t)t.done;
}

/* The swing gameplay.c is running (melee_swing; a hard ping whose clip exists ends it in the damage tick, units.c:6797 / :7965-7985, and one with no clip leaves it running; a dead actor has a body). */
static int actor_swinging(const gameplay_actor_t *a) {
    return a->melee_state == GP_MELEE_SWING && a->ping_kind != GP_PING_HARD && a->state != GP_DEAD;
}

/* One actor's animator by `ticks` ticks (the order of objects.c:3843 then units.c:10454 unit_update_animation): the running blend
 * counts first, so one started in this call begins at its first weight; then the base clip (a loop follows the locomotion state with a
 * 6 tick blend, a hard ping that reached its end returns to it), then the soft ping overlay. A swing's base clip (actor_melee[slot].active)
 * is posed from gameplay.c's melee_age by actor_animate and ends with gameplay.c's swing: neither the locomotion follow nor the hard ping end
 * applies to it. */
static void actor_advance(int slot, gameplay_actor_t *a, const model_t *m, int locomotion, unsigned ticks) {
    gameplay_animator_t *an = &a->anim;
    const anim_set_t *set = &m->graph->set;
    int swing = actor_melee[slot].active;
    if (an->blend.count && ticks) {
        unsigned index = (unsigned)an->blend.index + ticks;
        if (index >= an->blend.count) { an->blend.count = 0; an->blend.index = 0; }
        else an->blend.index = (uint8_t)index;
    }
    if (an->base.anim < 0) {
        if (locomotion >= 0) animator_start(an, locomotion, 1, 0);
    } else if (an->base.looping && locomotion >= 0 && an->base.anim != locomotion)
        animator_start(an, locomotion, 1, STATE_BLEND_TICKS);
    if (!swing) animator_advance_base(set, &an->base, ticks);
    if (!swing && an->base.anim >= 0 && !an->base.looping && an->base.done) {   /* units.c:10440: the hard ping ended, back to the desired state */
        gameplay_ping_finished(&gameplay, slot, GP_PING_HARD);
        if (locomotion >= 0) animator_start(an, locomotion, 1, STATE_BLEND_TICKS);
    }
    if (an->overlay.anim >= 0 && ticks) {
        an->overlay.t += (float)ticks;
        if ((int)an->overlay.t >= anim_frame_count(set, an->overlay.anim) - 1) {   /* units.c:10300: cleared when the counter reaches the last frame */
            an->overlay.anim = -1;
            an->overlay.t = 0.0f;
            gameplay_ping_finished(&gameplay, slot, GP_PING_SOFT);
        }
    }
}

/* ---- M4 fire overlay (OpenCE, all CONFIRMED, paths relative to OpenCE/source; gap_traces section 1 and the anim.h "AI weapon overlays" block) ----
 *  - items/weapons.c:weapon_fire 2802 weapon_set_state(primary_recoil) is the same call for an AI and a player weapon; weapon_set_state (2249)
 *    calls units/units.c:unit_handle_weapon_state_change (3590), which maps the state to the unit's overlay_action (primary_recoil = 1), and
 *    unit_animation_start_overlay_action (3517) starts it: `overlay_action >= unit.animation.overlay_action` (a new shot restarts, 3523),
 *    refused while the unit is in hard ping, dying, a seat transition, ai impulse, melee, throw grenade, resurrect, leap start or leap melee
 *    (3527-3540); the clip is weapon type animation slot 4 (fire-1) of the stand seat's weapon class of the weapon label, a permutation
 *    chosen with animation_choose_random_permutation_internal (model_animations.c:692) and started at frame 0. No clip: nothing plays.
 *  - units.c:unit_update_animation 10454-10485: one frame per 30 Hz tick; the overlay is cleared when the counter reaches frame_count - 1
 *    (it shows frames 0 .. n - 2), except that a unit in turn_right or move_front (unit_animation_overlay_action_loops, 7951) re-picks the
 *    permutation and plays on: a walking shooter's recoil loops. unit_died (2743) clears the overlay (2844).
 *  - units.c:unit_preprocess_node_orientations 11327: base clip, then this overlay (11358), then the soft ping (11368), both
 *    overlay_animation_apply at full weight, then the blend against the previous pose (objects.c:2623). pose_layers is that order.
 * DC adaptations: the shot is gameplay.c's GP_EVENT_ACTOR_SHOT (every actor shoots its primary trigger: ai_trigger is the weapon's first);
 * the unit state OpenCE tests is derived from the animator (dead, a non-looping base = the hard ping, moving = move_front, else idle: DC
 * actors have no melee, grenade or seat animations); the permutation draws the deterministic gameplay stream like every other pick, so a
 * replay and a checkpoint agree. HYPOTHESIS (not traced, at most one tick): whether frame 0 is shown on the tick of the shot. */
static int actor_unit_state(const gameplay_actor_t *a) {
    if (a->state == GP_DEAD) return ANIM_UNIT_DYING;
    if (actor_swinging(a)) return ANIM_UNIT_MELEE_ATTACK;   /* units.c:4388 (the DC actors never leave the ground: no melee_airborne), refuses a weapon overlay */
    if (a->anim.base.anim >= 0 && !a->anim.base.looping) return ANIM_UNIT_HARD_PING;   /* the only other non-looping base of a living actor */
    return a->moving > 0 ? move_dir_state(a->move_dir) : ANIM_UNIT_IDLE;   /* WP7b: move_dir is the throttle's direction; WP7: from the movement, not the combat state (bipeds.c:3607-3634 derives it from the throttle) */
}

/* GP_EVENT_ACTOR_SHOT: start the actor's fire-1 overlay at gameplay.tick. A model whose graph has no DCFA row, a weapon label the row does
 * not list, or a weapon type with no fire-1 clip (the elite rifle, sword) changes nothing. */
static void actor_fire_start(int slot, const gameplay_actor_t *a) {
    actor_fire_t *f = &actor_fire[slot];
    const model_t *m = animated_model(a->model_tag);
    if (!m || !m->graph->fire_blob) return;
    const wpn_def_t *d = a->weapon < WPN_TYPES ? weapon_def(a->weapon) : NULL;
    if (!d && a->weapon != GP_NO_WEAPON) return;   /* GP_WEAPON_UNKNOWN: no label to look the weapon class up by */
    if (d && d->tag == WPN_NONE) return;
    int16_t clips[ANIM_FIRE_CLIPS];
    if (anim_fire_find(m->graph->fire_blob, m->graph->fire_size, d ? d->label : "", d ? sizeof(d->label) : 0, clips) < 0) return;
    int action = anim_overlay_for_weapon_state(ANIM_WEAPON_PRIMARY_RECOIL);
    int current = f->active && f->id == a->id ? f->action : ANIM_OVERLAY_NONE;
    if (!anim_overlay_restarts(current, action) || !anim_overlay_may_start(actor_unit_state(a))) return;
    int head = anim_fire_clip(clips, action);
    if (head < 0) return;
    int clip = anim_fire_pick(m->graph->fire_blob, m->graph->fire_size, head, gameplay_random01());
    if (clip < 0 || anim_frame_count(&m->graph->set, clip) < 1 || !anim_is_overlay(&m->graph->set, clip)) return;
    f->id = a->id; f->last = gameplay.tick; f->head = (int16_t)head; f->clip = (int16_t)clip; f->frame = 0;
    f->action = (uint8_t)action; f->active = 1;
}

/* The overlay's counter to `now` (units.c:10454): anim_overlay_tick per tick, cleared on reaching the last frame unless the unit walks
 * forward or turns right, which re-picks the permutation from the chain head. */
static void actor_fire_advance(int slot, const gameplay_actor_t *a, const model_t *m, uint32_t now) {
    actor_fire_t *f = &actor_fire[slot];
    if (!f->active) return;
    if (f->id != a->id || a->state == GP_DEAD || !m->graph->fire_blob) { f->active = 0; return; }   /* a reused slot, or unit_died (2844) */
    const anim_set_t *set = &m->graph->set;
    uint32_t ticks = now > f->last ? now - f->last : 0;
    if (ticks > 240) ticks = 240;
    f->last = now;
    int state = actor_unit_state(a);
    for (; ticks && f->active; ticks--) {
        int frame = f->frame;
        int result = anim_overlay_tick(anim_frame_count(set, f->clip), anim_loop_frame(set, f->clip), state, &frame);
        f->frame = (int16_t)frame;
        if (result == ANIM_OVERLAY_CLEARED) f->active = 0;
        else if (result == ANIM_OVERLAY_REPICK) {
            int clip = anim_fire_pick(m->graph->fire_blob, m->graph->fire_size, f->head, gameplay_random01());
            if (clip < 0 || anim_frame_count(set, clip) < 1) f->active = 0;
            else f->clip = (int16_t)clip;
        }
    }
}

/* The melee attack clip of this actor's weapon class (units.c:10611): the DCMC row of the weapon label the variant carries, the label
 * unit_get_current_weapon_label hands unit_set_or_test_seat_and_weapon_label (wpn_variant_t.weapon_label, "" unarmed), read through the same variant
 * link gameplay.c's melee_def_of takes its numbers from, then the permutation gameplay.c drew (`perm` links down the chain from the head, 0 the head: see the
 * block above). -1: no row, no such label, a class with no melee animation, or a clip too short to pose. */
static int actor_melee_clip(const gameplay_actor_t *a, const model_t *m, unsigned perm) {
    const wpn_variant_t *v = a->vlink == GP_VLINK_LINKED ? wpn_variant_at(a->variant) : NULL;
    int16_t clip;
    if (!v || !m->graph->melee_blob) return -1;
    if (anim_melee_find(m->graph->melee_blob, m->graph->melee_size, v->weapon_label, sizeof(v->weapon_label), &clip) < 0) return -1;
    for (unsigned i = 0; i < perm && clip >= 0; i++) {
        int16_t next;
        if (anim_melee_next(m->graph->melee_blob, m->graph->melee_size, clip, &next) < 0 || next < 0) break;   /* the chain ends: the clip stays */
        clip = next;
    }
    return clip >= 0 && clip < m->graph->set.anim_count && anim_frame_count(&m->graph->set, clip) > 1 ? clip : -1;
}

/* The swing clip's frame at gameplay.c's melee_age (see the block above): the key frame is on screen on the tick of the blow, and the last
 * frame shown is frame_count - 2 (a swing that outlasts its clip holds the last frame it has). */
static float actor_melee_time(const gameplay_actor_t *a, const model_t *m) {
    int last = anim_frame_count(&m->graph->set, a->anim.base.anim) - 1;
    int frame = a->melee_age > 0 ? (int)a->melee_age - 1 : 0;
    return (float)(frame < last ? frame : last);
}

/* The swing begins (units.c:10501 unit_animation_set_state): the clip of the permutation gameplay.c drew replaces the base clip with a 6 tick blend from
 * the pose it leaves. No clip: the swing stays gameplay.c's timer alone (the unit keeps its locomotion pose). */
static void actor_melee_start(int slot, gameplay_actor_t *a, const model_t *m, unsigned perm) {
    int clip = actor_melee_clip(a, m, perm);
    if (clip < 0) return;
    animator_start(&a->anim, clip, 0, STATE_BLEND_TICKS);
    actor_melee[slot].clip = (int16_t)clip;
    actor_melee[slot].active = 1;
}

/* The swing is over (melee_end, or a hard ping that interrupted it): the unit applies its desired state again, with the 6 tick blend, unless
 * a ping already replaced the swing's clip (actor_ping_start ran first). */
static void actor_melee_end(int slot, gameplay_actor_t *a, int locomotion) {
    actor_melee_t *g = &actor_melee[slot];
    g->active = 0;
    if (locomotion >= 0 && a->anim.base.anim == g->clip && !a->anim.base.looping) animator_start(&a->anim, locomotion, 1, STATE_BLEND_TICKS);
}

/* The bipd's DCDA row: the variant's unit tag (wpn_variant_t.unit_tag, export_weapons.py: actv `unit`) picks its thresholds, an actor
 * with no variant gets the graph's default row. 1 when the row exists. */
static int actor_damage_row(const gameplay_actor_t *a, const model_t *m, anim_damage_thresholds_t *th) {
    memset(th, 0, sizeof(*th));
    if (!m->graph->has_damage) return 0;
    const wpn_variant_t *v = weapon_variant(a->variant_tag);
    return anim_damage_thresholds(&m->graph->damage, v ? v->unit_tag : 0, th) >= 0;
}

/* Called for every spawn, a respawn after populate_actors suspended the unit included (gameplay_spawn clears them). The biped tag's soft /
 * hard ping and hard death thresholds and the minimum interrupt ticks (the cache's seconds x 30) come from the DCDA row; a graph without
 * one leaves the actor unable to ping, as before. */
static void actor_set_thresholds(int slot, const gameplay_actor_t *a) {
    actor_fire[slot].active = 0;   /* a new unit in the slot starts with no weapon overlay (the spawn zeroes its animator the same way) */
    memset(&actor_melee[slot], 0, sizeof(actor_melee[slot]));   /* and no swing clip: the animator it zeroed is not in a swing */
    const model_t *m = animated_model(a->model_tag);
    anim_damage_thresholds_t th;
    if (!m || !actor_damage_row(a, m, &th)) return;
    gameplay_set_actor_thresholds(&gameplay, slot, th.soft_ping, th.hard_ping, th.hard_death, th.hard_ticks,
                                  (th.flags & ANIM_DAMAGE_RESISTS_PINGS) ? GP_UNIT_RESISTS_PINGS : 0u);
    gameplay_set_actor_soft_interrupt(&gameplay, slot, th.soft_ticks);
}

/* units.c:6902-6950: the facing a ping or kill turns the unit to. v is the damage's travel direction in 2D; back keeps it, front reverses it,
 * left / right turn it a quarter (the clip then plays as a hit from that side). A damage with no direction leaves the facing alone. */
static float snapped_yaw(float yaw, const float dir[3], unsigned side) {
    shz_vec2_t v = shz_vec2_init(dir[0], dir[1]);
    if (shz_vec2_magnitude_sqr(v) < 1.0e-12f) return yaw;
    v = shz_vec2_normalize(v);
    shz_vec2_t f = side == GP_SIDE_FRONT ? shz_vec2_init(-v.x, -v.y) : side == GP_SIDE_LEFT ? shz_vec2_init(-v.y, v.x) :
                   side == GP_SIDE_RIGHT ? shz_vec2_init(v.y, -v.x) : v;
    return shz_atan2f(f.y, f.x);
}

/* gameplay.c asks, in the damage tick, whether a ping has a clip (units.c:6797: the state changes only when the animation is found; a hard ping with none
 * leaves a swing running). Same test as actor_ping_start, over every permutation of the chain so the random pick there cannot disagree with this answer. */
static int level_ping_clip(void *user, int actor, unsigned kind, unsigned side, unsigned part) {
    (void)user;
    if (actor < 0 || actor >= GP_MAX_ACTORS) return 0;
    const model_t *m = animated_model(gameplay.actors[actor].model_tag);
    if (!m || !m->graph || !m->graph->has_damage) return 0;
    const anim_set_t *set = &m->graph->set;
    const anim_damage_t *d = &m->graph->damage;
    int type = kind == GP_PING_HARD ? ANIM_DAMAGE_HARD_PING : ANIM_DAMAGE_SOFT_PING;
    int head = anim_damage_head(d, type, (int)side, (int)part);
    if (head < 0) return 0;
    int steps = 0;
    for (int c = head; c >= 0 && steps <= d->clip_count; c = anim_damage_next(d, c), steps++) {
        int frames = anim_frame_count(set, c);
        if (frames <= 0 || (kind == GP_PING_SOFT && (!anim_is_overlay(set, c) || frames < 2))) return 0;
    }
    return 1;
}

/* A ping gameplay.c accepted (GP_EVENT_ACTOR_PING), started where its tick falls in this frame's span. A soft ping is the overlay clip
 * (type 1) at frame 0; a hard ping is the base clip with a 3 tick blend and the facing turned to the damage. No clip there (the table
 * entry is NONE) means no animation (units.c:7797): the gate is freed at once. */
static void actor_ping_start(int slot, gameplay_actor_t *a, const model_t *m) {
    const anim_set_t *set = &m->graph->set;
    const anim_damage_t *d = &m->graph->damage;
    unsigned kind = a->ping_kind, side = a->ping_side;
    int type = kind == GP_PING_HARD ? ANIM_DAMAGE_HARD_PING : ANIM_DAMAGE_SOFT_PING;
    int head = anim_damage_head(d, type, (int)side, a->ping_part);
    int clip = head >= 0 ? anim_damage_pick(d, head, gameplay_random01()) : -1;
    int frames = anim_frame_count(set, clip);
    if (clip < 0 || frames <= 0 || (kind == GP_PING_SOFT && (!anim_is_overlay(set, clip) || frames < 2))) {
        gameplay_ping_finished(&gameplay, slot, kind);
        return;
    }
    if (kind == GP_PING_SOFT) {
        a->anim.overlay.anim = (int16_t)clip;
        a->anim.overlay.t = 0.0f;
        return;
    }
    if (side != GP_SIDE_FRONT && anim_damage_is_front_clip(d, type, a->ping_part, clip)) side = GP_SIDE_FRONT;
    anim_damage_thresholds_t th;
    actor_damage_row(a, m, &th);
    if (!(th.flags & ANIM_DAMAGE_DOES_NOT_REORIENT)) a->yaw = snapped_yaw(a->yaw, a->ping_dir, side);
    animator_start(&a->anim, clip, 0, PING_BLEND_TICKS);
}

/* One living actor's animator for this frame: the ticks since the last call, split at a ping's tick or at the tick a swing began (the clip of a
 * swing already running when the actor is first seen here, a checkpoint restored in one, starts at the frame's first tick). */
static void actor_animate(int slot, gameplay_actor_t *a, const model_t *m, unsigned delta) {
    int idle, move;
    actor_locomotion(a, m, &idle, &move);
    int locomotion = a->moving > 0 && move >= 0 ? move : idle;   /* WP7: the throttle (gameplay.c a->moving), not a->state: a shot sets GP_ATTACK while the legs keep walking (bipeds.c:3607-3634) */
    actor_ping_t *pg = &actor_ping[slot];
    actor_melee_t *mg = &actor_melee[slot];
    if (mg->id != a->id) { mg->id = a->id; mg->active = mg->pending = 0; }   /* a reused slot drops the stale swing */
    unsigned before = delta;
    int ping = pg->pending && pg->id == a->id && a->state != GP_DEAD && m->graph->has_damage &&
               (a->ping_kind == GP_PING_SOFT || a->ping_kind == GP_PING_HARD);
    int swing = actor_swinging(a);
    int begin = swing && !mg->active, end = !swing && mg->active;
    if (ping || (begin && mg->pending)) {
        uint32_t at = ping ? pg->tick : mg->tick;
        before = at > animator_tick ? at - animator_tick : 0u;
        if (before > delta) before = delta;
    } else if (begin) before = 0;
    int hard = ping && a->ping_kind == GP_PING_HARD;   /* read before actor_ping_start: a ping with no clip finishes at once and clears the kind */
    pg->pending = 0;
    unsigned perm = mg->pending ? mg->perm : gameplay_actor_melee_perm(a);   /* the event's draw; a swing seen without its event (a restored checkpoint) reads the actor's */
    mg->pending = 0;
    actor_advance(slot, a, m, begin ? -1 : locomotion, before);   /* a unit that strikes while walking leaves the walk pose for the swing, not an idle in between (units.c:10501 blends from the pose it is in) */
    if (ping) actor_ping_start(slot, a, m);
    if (begin) actor_melee_start(slot, a, m, perm);
    /* A hard ping that interrupts the swing ends it AT the ping's tick (units.c:6683-6720 unit_ping_animation sets the hard_ping state at once; the
     * state then counts every later tick, 10425-10500 unit_update_animation). The swing flag must go before the ticks after the ping are advanced:
     * actor_advance skips the base clip and the blend of a swinging actor, so with the flag still set the ping clip lost those (delta - before)
     * ticks and popped. actor_melee_end leaves a ping clip that replaced the swing alone. */
    if (hard) {
        /* A hard ping with no clip for this hit (actor_ping_start freed the gate and cleared the kind) changes no animation state in OpenCE: unit_ping_animation sets the hard_ping
         * state only when animation_choose_random_permutation_internal found a clip (units.c:6786-6805), so a swing gameplay.c still runs goes on (actor_swinging again). */
        if (actor_swinging(a)) end = 0;
        else if (end) { actor_melee_end(slot, a, locomotion); end = 0; }
    }
    actor_advance(slot, a, m, locomotion, delta - before);
    if (end) actor_melee_end(slot, a, locomotion);   /* the swing ended on its own (melee_end), or under a soft ping: after the ticks, as before */
    if (mg->active) a->anim.base.t = actor_melee_time(a, m);
    actor_fire_advance(slot, a, m, animator_tick + delta);   /* the weapon overlay counts the ticks since its shot, after the base clip's state is known */
}

/* A dead biped's body (units.c:7029-7292 unit_damage_aftermath: unit_ping_animation, then unit_died), shared by an actor's death and the
 * player's: the clip is the unit damage table's soft / hard kill row of that direction and part; where the table has none (or the damage
 * ran no ping animation: silent, does_not_ping, units.c:7090, :7099, HYPOTHESIS) the stand seat's landing-dead clip plays (units.c:6764-6810
 * the fallback; airborne-dead is never needed, the DC actors do not leave the ground). The facing turns to the damage (units.c:6902-6950)
 * unless the biped does not reorient. The body is a corpse_pool entry that plays the clip from this tick, blending from `from` (the pose
 * the unit was in, advanced to now; NULL: none). m: an animated model with a DCDA row. Returns the corpse slot or -1 (no clip, no room);
 * *out_yaw the turned facing, *out_frames the clip's length, *out_from_table 0 for the seat fallback. */
static int body_start(const model_t *m, uint32_t actor_id, int is_player, const float pos[3], float yaw, const float dir[3],
                      unsigned side, unsigned part, int hard, unsigned flags, int reorient, const gameplay_anim_t *from,
                      float *out_yaw, int *out_frames, int *out_from_table) {
    const anim_set_t *set = &m->graph->set;
    const anim_damage_t *d = &m->graph->damage;
    int type = hard ? ANIM_DAMAGE_HARD_KILL : ANIM_DAMAGE_SOFT_KILL;
    int head = (flags & (GP_HITF_NO_PING | GP_HITF_SILENT)) ? -1 : anim_damage_head(d, type, (int)side, (int)part);
    int from_table = head >= 0;
    if (head < 0) head = anim_damage_landing_dead(d);
    int clip = head >= 0 ? anim_damage_pick(d, head, gameplay_random01()) : -1;
    int frames = anim_frame_count(set, clip);
    if (clip < 0 || frames <= 0) return -1;
    if (from_table && side != GP_SIDE_FRONT && anim_damage_is_front_clip(d, type, (int)part, clip)) side = GP_SIDE_FRONT;
    if (reorient) yaw = snapped_yaw(yaw, dir, side);
    corpse_spawn_t s = { .model_tag = m->tag, .actor_id = actor_id, .pos = { pos[0], pos[1], pos[2] }, .yaw = yaw,
                         .start_tick = gameplay.tick, .clip = (int16_t)clip, .clip_frames = (uint16_t)frames, .is_player = (uint8_t)is_player };
    int cs = corpse_add(&corpse_pool, &s, corpse_frame);
    if (cs < 0) return -1;
    corpse_blend[cs].prev_anim = -1;
    corpse_blend[cs].prev_t = 0.0f;
    if (from && from->anim >= 0) {
        gameplay_anim_t pose = *from;
        if (gameplay.tick > animator_tick) animator_advance_base(set, &pose, gameplay.tick - animator_tick);
        corpse_blend[cs].prev_anim = pose.anim;
        corpse_blend[cs].prev_t = pose.t;
    }
    corpse_blend[cs].ticks = from_table ? PING_BLEND_TICKS : STATE_BLEND_TICKS;   /* the seat clip is reached by a state change: units.c:10027 */
    corpse_vis[cs].valid = 0;
    *out_yaw = yaw; *out_frames = frames; *out_from_table = from_table;
    return cs;
}

/* GP_EVENT_ACTOR_DEAD: the kill record is on the actor (death_side, death_part, death_hard, death_flags, death_dir). Returns 1 when a body
 * with a clip started, and sets the actor's dying time to the clip's length (slot reuse, autosave and the danger test follow it) and
 * *drop_delay to the weapon's drop delay (units.c:6817). 0 leaves the old death (the idle pose rolled 90 degrees for the actor's default
 * dying second): a model with no DCDA row. */
static int actor_death_start(int slot, gameplay_actor_t *a, unsigned *drop_delay) {
    *drop_delay = 0;
    actor_fire[slot].active = 0;   /* unit_died (units.c:2844) clears the weapon overlay; the soft ping overlay is NOT cleared (it keeps its counter) */
    actor_melee[slot].active = actor_melee[slot].pending = 0;   /* and the melee attack state (2846 melee_attack_state = 0); the body blends from the swing's pose */
    const model_t *m = animated_model(a->model_tag);
    if (!m || !m->graph->has_damage) return 0;
    anim_damage_thresholds_t th;
    actor_damage_row(a, m, &th);
    float yaw;
    int frames, from_table;
    int cs = body_start(m, a->id, 0, a->pos, a->yaw, a->death_dir, a->death_side, a->death_part, a->death_hard, a->death_flags,
                        !(th.flags & ANIM_DAMAGE_DOES_NOT_REORIENT), &a->anim.base, &yaw, &frames, &from_table);
    if (cs < 0) return 0;
    a->yaw = yaw;
    gameplay_set_death_duration(&gameplay, slot, (float)frames * (1.0f / ANIM_FPS));
    /* units.c:6817: the delay is drawn only where the table clip started; the seat fallback leaves weapon_drop_delay_ticks 0 (it falls at once) */
    *drop_delay = from_table ? gameplay_weapon_drop_delay(&gameplay, (unsigned)frames, (a->death_flags & GP_HITF_INSTANT) != 0) : 0u;
    return 1;
}

/* biped_update_moving for a dying body: frame_info of the clip's frame, dx forward and dy left in world units per tick, dyaw radians. The
 * last frame's info is never applied (units.c:10385 sets ignore_translation when the counter reaches frame_count - 1). A graph with no
 * DCDA row or a clip with no frame_info does not move. */
static int corpse_motion(void *user, uint32_t tag, int clip, int frame, float out[3]) {
    (void)user;
    const model_t *m = animated_model(tag);
    if (!m || !m->graph->has_damage || frame >= anim_frame_count(&m->graph->set, clip) - 1) return 0;
    float info[4];
    if (anim_damage_frame_info(&m->graph->damage, clip, frame, info) == ANIM_INFO_NONE) return 0;
    out[0] = info[0]; out[1] = info[1]; out[2] = info[3];
    return 1;
}

/* The bodies' root motion to this tick. corpse_step moves a body freely; the move is taken back and made through the BSP and the door
 * panels like an actor's (actor_move), so a falling body slides to the wall and settles on the floor, never through it. */
/* A body's slide with the clip's root motion. OpenCE mover: a dead biped runs the same physics (bipeds.c:3643-3774, BIPMOVE_IN_DEAD: no walkable surface) with the row of the
 * unit it was (found by the actor id: the gameplay slot stays "dying" for the clip); a body whose actor is gone slides as a marine. */
static void corpse_move(int slot,corpse_t *c,const float delta[3]) {
    if(!amove_on()) { actor_move(NULL,c->pos,delta);return; }
    uint64_t t0=timer_us_gettime64();
    unsigned job=frame_profile_enter(&frame_profile,FP_PHYSICS,t0);
    PERF_ADD(trace_move);
    amove_body_t who={c->actor_id,GP_INVALID_ID,GP_MARINE,1,c->yaw};
    for(int k=0;k<GP_MAX_ACTORS;k++) if(gameplay.actors[k].occupied && gameplay.actors[k].id==c->actor_id) { who.variant_tag=gameplay.actors[k].variant_tag;who.kind=gameplay.actors[k].kind;break; }
    bip_step((unsigned)(GP_MAX_ACTORS+slot),&who,c->pos,delta);
    uint64_t t1=timer_us_gettime64();
    frame_profile_enter(&frame_profile,job,t1);
    amove_add_us((uint32_t)(t1-t0));
}
static void corpse_tick(uint32_t now) {
    float before[CORPSE_MAX][3];
    for (int i = 0; i < CORPSE_MAX; i++) memcpy(before[i], corpse_pool.c[i].pos, 12);
    corpse_step(&corpse_pool, now, corpse_motion, NULL);
    for (int i = 0; i < CORPSE_MAX; i++) {
        corpse_t *c = &corpse_pool.c[i];
        float delta[3] = { c->pos[0] - before[i][0], c->pos[1] - before[i][1], 0.0f };
        if (!c->used || (delta[0] == 0.0f && delta[1] == 0.0f)) continue;
        memcpy(c->pos, before[i], 12);
        if (c->is_player) continue;   /* the player's biped uses player physics: its throttle replaces frame_info, its death clip does not slide (bipeds.c:3762-3834) */
        corpse_move(i, c, delta);
    }
}

/* Weapon drops (units.c:6817-6834): spawned at the body's position when the delay is up, the weapon's own magazine and spare rounds
 * decided at the death (combat_event). A drop with no delay, or with the queue full, falls at once. */
static void drop_weapon_now(const weapon_drop_t *w) {
    float pos[3] = { w->pos[0], w->pos[1], w->pos[2] };
    int slot = corpse_find_by_actor(&corpse_pool, w->id);
    const corpse_t *c = slot >= 0 ? corpse_get(&corpse_pool, slot) : NULL;
    if (c) memcpy(pos, c->pos, 12);
    gameplay_spawn_weapon_pickup(&gameplay, 0x10000u + w->id, 0, w->kind, w->reserve, w->loaded, w->age_q, pos);
}

static void actor_drop_weapon(uint32_t id, unsigned delay, unsigned kind, unsigned reserve, unsigned loaded, unsigned age_q, const float pos[3]) {
    weapon_drop_t w = { id, gameplay.tick + delay, { pos[0], pos[1], pos[2] }, kind, reserve, loaded, age_q };
    if (delay == 0 || weapon_drop_count >= GP_MAX_ACTORS) drop_weapon_now(&w);
    else weapon_drops[weapon_drop_count++] = w;
}

static void weapon_drops_update(uint32_t now) {
    for (unsigned i = 0; i < weapon_drop_count; ) {
        if ((int32_t)(now - weapon_drops[i].due) < 0) { i++; continue; }
        drop_weapon_now(&weapon_drops[i]);
        weapon_drops[i] = weapon_drops[--weapon_drop_count];
    }
}

/* The game state reverts (restore_checkpoint, a new game), or the BSP unloads (drops = 1): the bodies are cosmetic and not checkpointed
 * (the persistent ledger keeps the dead ids dead), the pending drops belong to deaths that no longer happened, and the animators
 * restored with the gameplay snapshot start their tick clock at its tick. */
static void actor_death_reset(int drops) {
    if (drops) for (unsigned i = 0; i < weapon_drop_count; i++) drop_weapon_now(&weapon_drops[i]);
    weapon_drop_count = 0;
    corpse_clear(&corpse_pool);
    memset(corpse_blend, 0, sizeof(corpse_blend));
    memset(corpse_vis, 0, sizeof(corpse_vis));
    memset(actor_ping, 0, sizeof(actor_ping));
    memset(actor_fire, 0, sizeof(actor_fire));
    memset(actor_melee, 0, sizeof(actor_melee));
    animator_tick = gameplay.tick;
}

/* gameplay.c voice events to src/aivox.c (unit_make_damage_sound, unit_scream, actor_stimulus_prop_sighted). The death reads the record
 * gameplay.c wrote on the actor before the event: how it died and whether the actor was in definite combat (it saw an enemy in the last
 * two seconds). A scripted kill (ai_kill, a removed encounter) and a silent damage make no sound. docs/AUDIO.md, Vocals. */
static void voice_event(unsigned kind,uint32_t id,const float target[3]) {
    if(!aivox.loaded) return;
    int slot=-1;
    for(int i=0;i<GP_MAX_ACTORS;i++) if(gameplay.actors[i].occupied && gameplay.actors[i].id==id) { slot=i;break; }
    if(slot<0) return;
    const gameplay_actor_t *a=&gameplay.actors[slot];
    aivox_who_t who={slot,id,a->variant_tag,a->faction};
    if(kind==GP_EVENT_ACTOR_HURT) aivox_hurt(&aivox,&who,target[0],target[1]);
    else if(kind==GP_EVENT_ACTOR_SIGHTED) aivox_sighted(&aivox,&who,(int)target[0],(unsigned)target[1]);
    else if(kind==GP_EVENT_ACTOR_SCREAM) aivox_scream(&aivox,&who);
    else if(kind==GP_EVENT_ACTOR_DEAD && a->death_kind!=GP_HIT_SCRIPTED && !(a->death_flags&GP_HITF_SILENT)) {
        aivox_death_t how={a->last_seen>0.0f,(a->death_flags&GP_HITF_INSTANT)!=0 || a->death_kind==GP_HIT_EXPLOSION,
                           (a->death_flags&GP_HITF_KILLED_INSTANTLY)!=0};   /* damage.c:1229 headshot rule (unit_make_damage_sound's killed_instantly) */
        aivox_die(&aivox,&who,&how);
    }
}

/* ---- M4 player death (OpenCE; CONFIRMED unless marked; paths relative to OpenCE/source; recorded in docs/WEAPON_AUDIT.md M4) ----
 *  - units/units.c:unit_died 2743 -> game/players.c:player_died 807-832: unit_index = NONE and the control struct is zeroed, so the first
 *    person weapon (first_person_weapons.c:654, perspective neutral), the HUD panels, nav points and damage indicators (interface/hud.c:1433-
 *    1457) and the input stop on the tick of the death; the HUD messages and the motion sensor tick go on (hud_game.c hides by f.visible).
 *  - effects/player_effects.c:player_effect_update 626: while a local player has no unit its damage indicators and per player effect
 *    (screen flash, camera shake and impulse) are cleared and game/player_rumble.c:rumble_player_clear runs: the killing blow's flash and
 *    rumble are wiped. HYPOTHESIS: the scripted effect (a global, not per player) keeps shaking in OpenCE; here rumble_clear ends both.
 *  - units/units.c:unit_ping_animation 6509 runs for the player's unit like any unit's: the cyborg's s-kill row of the damage's side, part
 *    gut (the DC has no per node part for the player: a labelled adaptation), never a hard kill (cyborg hard_death_threshold is 0, CONFIRMED
 *    from the a10 dump). The body stays a visible corpse and holds frame_count - 2. DC: the third person Chief is player_body, a model over
 *    graph 1393 (player_body_load); where it cannot load the death is camera-only, focused on the creation eye.
 *  - camera/director.c:choose_camera_game 683-746 swaps in the dead camera on the next frame (src/deadcam.c, real frame seconds).
 *  - game/game.c:game_tick 330-403 is unchanged by a death: AI, scripts, effects and the corpse keep simulating (campaign_step and
 *    campaign_events run on; game_safe_to_save is false while any player is dead, game.c:533 / players.c:965, so autosave_frame does not).
 *  - game/players.c:5135 main_lost_map -> main/main.c:2169 main_lost_map_private: 92 GAME ticks after the death game_state_revert (src/
 *    death_timer.h). Pausing extends the wait. No checkpoint: a full map reset, never a no-op (level_campaign status 5).
 * REMOVED, documented: the "YOU DIED - RETRYING" text, the red full-screen rect of the killing blow, and the real-seconds retry timer. None of
 * them is in OpenCE (gap_traces section 6: no text, fade, flash or slow motion in single player; the 92 ticks are game time). The damage
 * flash of a non-lethal hit (the stand-in for the damage effect's screen flash) stays. */
static void player_death_reset(void) {
    death_timer_reset(&death_clock);
    deadcam_done(&dead_cam);
    dead_view_on = 0;
    chasecam_reset(&chase_cam);   /* a revert, a death, a BSP unload or the level exit: no ease carries over */
    chase_view_on = chase_view_seated = 0;
    int s = corpse_find_player(&corpse_pool);
    if (s >= 0) { corpse_remove(&corpse_pool, s); corpse_vis[s].valid = 0; }
}

/* GP_EVENT_PLAYER_DEAD, in the tick of the death (before anything else reads the new state): `pos` is the player's feet. */
static void player_died(const float pos[3]) {
    gameplay_player_t *p = &gameplay.player;
    autosave_cancel(&autosave);campaign.saving=0;   /* players.c:5139 main_lost_map -> main.c:930 sets saving_map FALSE: a checkpoint request in progress dies with the player (game_saving is false from here) */
    p->damage_flash = 0.0f;   /* player_effect_update: the flash is wiped (the red rect drawn from it is gone) */
    rumble_clear();
    death_timer_start(&death_clock, gameplay.tick);
    set_camera();   /* the axes of the view the player died looking through */
    dead_cam_seed ^= (uint32_t)timer_us_gettime64() * 2654435761u;   /* dead_camera_new draws from the LOCAL render seed */
    deadcam_start(&dead_cam, &dead_cam_seed, cam, fwd_axis, 2.0f * shz_atan2f(320.0f, focal));   /* focal: tan(half horizontal fov) = 320 / focal */
    dead_view_on = 0;
    const model_t *bm = player_body >= 0 && (uint32_t)player_body < model_count ? &models[player_body] : NULL;
    if (!bm || !bm->graph || !bm->rig || !bm->graph->has_damage) {
        printf("Player death: no body model, camera-only dead camera\n");
        return;
    }
    /* units.c:7090-7150: the damage travels from its source to the unit; a damage with no source (hit_source == the player) has no direction
     * (angle 0, BACK, no facing alignment) */
    float dir[3] = { pos[0] - p->hit_source[0], pos[1] - p->hit_source[1], 0.0f };
    unsigned side = gameplay_damage_side(dir, yaw);
    anim_damage_thresholds_t th;
    memset(&th, 0, sizeof(th));
    if (player_body_bipd != UINT32_MAX) anim_damage_thresholds(&bm->graph->damage, player_body_bipd, &th);
    /* the pose the body blends from: the player's third person unit was in its idle (HYPOTHESIS, approximation: its real state and time are
     * not simulated while the first person view hides it) */
    gameplay_anim_t from = { (int16_t)bm->idle, 1, 0, 0.0f };
    float body_yaw;
    int frames, from_table;
    /* Killed in the air: OpenCE switches the dying biped to _unit_state_dying_airborne (units.c:6751-6757) and the biped keeps its physics, so
     * it falls and lands. The DC does not play the airborne-dead fall clip for the player (docs/WEAPON_AUDIT.md, 'No airborne death'); the
     * ground clip plays on a body snapped to the floor under the death point, as drop_weapon grounds a dropped weapon (a sphere trace down). */
    float body_pos[3] = { pos[0], pos[1], pos[2] + COLL_RADIUS };
    coll_ground(body_pos, 8.0f);
    body_pos[2] -= COLL_RADIUS;
    int cs = body_start(bm, CORPSE_NO_ACTOR, 1, body_pos, yaw, dir, side, GP_PART_GUT, 0, 0, !(th.flags & ANIM_DAMAGE_DOES_NOT_REORIENT),
                        bm->idle >= 0 ? &from : NULL, &body_yaw, &frames, &from_table);
    if (cs < 0) printf("Player death: no death clip, camera-only dead camera\n");
}

/* One frame of the dead camera in REAL seconds (0 while paused: the modal pause never gets here), focused on the body's bounding-sphere centre
 * (objects.c:2941: node 0, 'bip01 pelvis', times the bounding offset (-0.02, 0, 0)), or the creation eye when the body is gone. The trace is
 * the level's world trace (BSP, scenery, door panels; no bipeds, as OpenCE's ray set). Sets dead_view_on for render(). */
static void dead_camera_frame(float dt) {
    dead_view_on = 0;
    if (!campaign_mode || cinema_mode || !gameplay.player.dead || !deadcam_active(&dead_cam)) return;
    float focus[3];
    const float *at = NULL;
    int cs = corpse_find_player(&corpse_pool);
    const corpse_t *c = cs >= 0 ? corpse_get(&corpse_pool, cs) : NULL;
    if (c && player_body >= 0 && (uint32_t)player_body < model_count && models[player_body].graph && models[player_body].rig) {
        const model_t *m = &models[player_body];
        anim_mat_t skin[ANIM_MAX_NODES], bind, node;
        PROFILE_JOB(FP_ANIMATION, pose_corpse(m, c, cs, skin));
        model_node_bind(m, 0, &bind);
        anim_mat_mul(&skin[0], &bind, &node);   /* node 0's matrix in model space: columns are the axes, then the position */
        shz_vec3_t local = shz_vec3_add(shz_vec3_init(node.elem[9], node.elem[10], node.elem[11]),
                                        shz_vec3_scale(shz_vec3_init(node.elem[0], node.elem[1], node.elem[2]), -0.02f));
        float r[9];
        rotation(c->yaw, 0, 0, r);   /* the body's placement: row major, model -> world */
        for (int k = 0; k < 3; k++)
            focus[k] = c->pos[k] + shz_vec3_dot(shz_vec3_init(r[k * 3], r[k * 3 + 1], r[k * 3 + 2]), local);
        at = focus;
    }
    dead_view_on = deadcam_update(&dead_cam, dt, at, world_trace, NULL, &dead_view);
}

/* A sound at a world point: louder the nearer the camera, panned by which side of it the point lies (scripted_effect's law). OpenCE
 * plays effect sounds as spatial impulse sounds (effects.c effect_new -> sound_new at the effect's location); the port has no
 * distance model beyond this one. */
static void world_sound(const float pos[3],uint32_t sound,int volume) {
    if(sound==WPN_NONE) return;
    float dx=pos[0]-cam[0],dy=pos[1]-cam[1],dz=pos[2]-cam[2];
    float dist=sqrtf(dx*dx+dy*dy+dz*dz);
    float near=1.0f-dist*(1.0f/45.0f);
    near=near<0.15f ? 0.15f : near>1.0f ? 1.0f : near;
    float side=dist>1e-3f ? (dx*right_axis[0]+dy*right_axis[1]+dz*right_axis[2])/dist : 0.0f;
    sfx_play(sound,(int)((float)volume*near),128+(int)(side*90.0f));
}

/* ---- Carrier burst: GP_EVENT_CARRIER_BURST (OpenCE, CONFIRMED, paths relative to OpenCE/source) ----
 *  - units/units.c:10374 unit_update_animation (the dying animation has ended) -> unit_destroy (2689): object_destroy(unit) first (objects/damage.c:623: the `body destroyed
 *    effect`, then object_delete, so the carrier's body is gone), then unit_test_spawning (1617): once (unit flag _unit_spawned_actors_bit), `spawned actor count`
 *    forms = random_range(lower, upper + 1) (3 .. 6 for characters\floodcarrier), actors_spawn_from_unit (ai/actors.c:2866) with the bipd's `spawned actor` variant
 *    (characters\flood_infection\flood_infection) and `spawned velocity` * 0.033333335. gameplay.c carrier_pop is the pop and the count draw.
 *  - ai/actors.c:2866 actors_spawn_from_unit: the encounter and squad are the carrier actor's (2882-2883; a unit with no actor reads fake_encounter / fake_squad); only
 *    when BOTH exist (2897) does it make forms: per form a random angle, object_new at the carrier's origin + 0.3 up and 0.3 along the angle, biped_fix_position,
 *    actor_customize_unit, actor_create_for_unit into that encounter and squad in actor_default_state_alert, actor_verify_activation, then biped_accelerate by
 *    (forward * random(0.5, 1), random(0.8, 1.5)) * the throw velocity (2933-2940). gameplay_burst_form draws the angle, speed and lift in that order. A failed
 *    actor_create_for_unit deletes the form ("cannot create actor to be spawned from unit", 2917-2921).
 *  - ai/encounters.c:2068 encounter_attach_actor / :2138 encounter_attach_unit: the new actor joins the encounter's list and encounter, squad and platoon original_count++ (the
 *    script predicates, ai_living_count and ai_strength, count it from then on); encounters.c:940-988 recounts current_count from the living actors.
 * DONE: the carrier's body goes with the pop (object_delete: its corpse is removed); a carrier whose spawn row has no encounter or squad makes no form (2897); the forms'
 *   placement draws are made from the gameplay stream in OpenCE's order, form by form, so the stream (a replay, a checkpoint) does not depend on whether the forms can exist.
 *   Each form is then made in carrier_burst_flush, after the update that popped the carrier (gameplay_spawn would reuse the dead carrier's slot inside its own update): a runtime
 *   spawn row in the carrier's encounter and squad (campaign.h "Runtime spawn rows": alive, original_count + 1, counted by every script predicate and by ai.c), the unit state of
 *   its squad, an actor at feet + the 0.3 / 0.3 offset put on the floor, and alerted (target the player = -1, last_seen 2 ticks, last_target the player: actor_default_state_alert
 *   as the port knows an alert actor, the same fields ai_magically_see_players sets). The row, the actor's persistent record and the checkpoint / save follow the ordinary
 *   unit rules (the snapshot arrays carry the row, the save header keeps the package's count).
 * DREAMCAST ADAPTATIONS / DIFFERENCES (kept apart from the confirmed rules above):
 *   - The pool is bounded: CAMPAIGN_DYNAMIC_SPAWNS rows (24). A form with no unused row takes the row of a dead or erased one (its old placement count goes with it); when every row
 *     holds a living form, or the persistent table (GP_MAX_PERSISTENT) has no record left, the form is not made, as OpenCE can fail to create an actor (2917).
 *   - The 32 resident actor slots (GP_MAX_ACTORS): the form is a unit of the squad whether or not it is resident; populate_actors makes the 32 nearest resident, so a form of a
 *     crowded fight can wait as a persistent record until a slot is free, and a slot of a dying body is never taken from it. Not a OpenCE rule (it has 256 actors).
 *   - The throw (biped_accelerate, speed 0.5-1 and lift 0.8-1.5 of 0.1 wu per tick) is drawn and not applied: gameplay.c has no airborne state for actors (HYPOTHESIS: the
 *     form would land within ~1 wu of the carrier), so the form stands on the floor at feet + the offset.
 *   - The infection form's variant (`spawned actor`) is not baked: the model, variant, kind and faction are copied from the package's infection form row of the carrier's encounter
 *     (campaign_dynamic_template). A package without one makes no forms (campaign_dynamic_enable). No c-map has a campaign module yet: this has run on the host only. */
_Static_assert(GP_INFECTION==CAMPAIGN_KIND_INFECTION && GP_CARRIER==CAMPAIGN_KIND_CARRIER,"campaign.h names the two kinds of the runtime rows");
static unsigned carrier_burst_log[3];   /* bursts seen, forms drawn (OpenCE's placement draws), forms not made (queue full, no row, no record) */

#define BURST_QUEUE 32
typedef struct { uint32_t parent; float at[3], yaw; } burst_form_t;
static burst_form_t burst_queue[BURST_QUEUE];   /* the forms drawn by the bursts of the last update, made by carrier_burst_flush; not checkpointed (flushed in the frame they are drawn) */
static unsigned burst_pending;

static void carrier_burst_reset(void) { burst_pending=0; }

static unsigned carrier_burst(uint32_t id,const float feet[3],const float info[3]) {
    unsigned count=info[0]>0.0f ? (unsigned)(info[0]+0.5f) : 0u;
    int cs=corpse_find_by_actor(&corpse_pool,id);
    if(cs>=0) { corpse_remove(&corpse_pool,cs);corpse_vis[cs].valid=0; }   /* object_destroy: the body is deleted with the pop */
    carrier_burst_log[0]++;
    const campaign_spawn_t *row=campaign.spawns && id<campaign.spawn_count ? &campaign.spawns[id] : NULL;
    if(!row || row->encounter==CAMPAIGN_NONE || row->squad==CAMPAIGN_NONE) {   /* actors.c:2897 */
        printf("carrier %lu burst: no encounter and squad, no infection forms (as OpenCE)\n",(unsigned long)id);
        return 0;
    }
    unsigned queued=0;
    for(unsigned k=0;k<count;k++) {
        float offset[3],velocity[3];
        gameplay_burst_form(&gameplay,offset,velocity);   /* placement (feet + offset) and throw (velocity, wu per tick, not applied: see above) of form k */
        carrier_burst_log[1]++;
        if(burst_pending>=BURST_QUEUE) { carrier_burst_log[2]++;continue; }
        burst_form_t *q=&burst_queue[burst_pending++];
        q->parent=id;q->at[0]=feet[0]+offset[0];q->at[1]=feet[1]+offset[1];q->at[2]=feet[2]+offset[2];
        q->yaw=atan2f(offset[1],offset[0]);   /* placement_data.forward is the drawn angle's direction */
        queued++;
    }
    printf("carrier %lu burst: %u of %u infection forms queued\n",(unsigned long)id,queued,count);
    return queued;
}

/* biped_fix_position (actors.c:2907) in the port's terms: the floor under the point, else the carrier's own level. */
static void burst_floor(float pos[3],float carrier_z) {
    float p[3]={pos[0],pos[1],pos[2]+COLL_RADIUS};
    if(coll_ground(p,0.6f)) pos[2]=p[2]-COLL_RADIUS; else pos[2]=carrier_z;
}

static int burst_record_room(void) {
    if(gameplay.persistent_count<GP_MAX_PERSISTENT) return 1;
    for(unsigned k=0;k<gameplay.persistent_count;k++) if(gameplay.persistent[k].id==GP_INVALID_ID) return 1;
    return 0;
}

static void populate_actors(void);
static void carrier_burst_flush(void) {
    if(!burst_pending) return;
    uint32_t made[BURST_QUEUE];unsigned made_count=0;
    for(unsigned k=0;k<burst_pending;k++) {
        burst_form_t *q=&burst_queue[k];
        int row=campaign_dynamic_spawn(&campaign,q->parent,q->at,q->yaw);
        if(row<0) { carrier_burst_log[2]++;continue; }   /* no template, or every row holds a living form */
        gameplay_forget_actor(&gameplay,(uint32_t)row);   /* a reused row: the old unit's record and slot go */
        int cs=corpse_find_by_actor(&corpse_pool,(uint32_t)row);
        if(cs>=0) { corpse_remove(&corpse_pool,cs);corpse_vis[cs].valid=0; }
        if(!burst_record_room()) { campaign_dynamic_release(&campaign,(uint32_t)row);carrier_burst_log[2]++;continue; }   /* actors.c:2917: not made */
        const campaign_spawn_t *par=&campaign.spawns[q->parent];
        float feet[3]={q->at[0],q->at[1],q->at[2]};
        burst_floor(feet,par->pos[2]);
        memcpy(campaign.spawns[row].pos,feet,sizeof(feet));
        ai_place_spawned(&ai_state,&ai_data,&campaign,(uint32_t)row);
        made[made_count++]=(uint32_t)row;
    }
    burst_pending=0;
    if(!made_count) return;
    populate_actors();   /* the 32 nearest units are resident: the forms are, unless the fight is crowded */
    for(unsigned k=0;k<made_count;k++)
        for(int i=0;i<GP_MAX_ACTORS;i++) {
            gameplay_actor_t *a=&gameplay.actors[i];
            if(!a->occupied || a->id!=made[k] || a->state==GP_DEAD || gameplay.player.dead) continue;
            a->target=-1;a->last_seen=2.0f;memcpy(a->last_target,gameplay.player_pos,sizeof(a->last_target));   /* actor_default_state_alert */
            break;
        }
}

static void combat_event(void *user,unsigned kind,uint32_t id,const float pos[3],const float target[3]) {
    (void)user;
    if(kind==GP_EVENT_SOUND) { world_sound(pos,id,200);return; }   /* a thrown grenade's bounce, armed and explosion sounds (gameplay.c collide / detonate) */
    if(kind&(GP_EVENT_ACTOR_HURT|GP_EVENT_ACTOR_SIGHTED|GP_EVENT_ACTOR_SCREAM|GP_EVENT_ACTOR_DEAD)) voice_event(kind,id,target);
    if(kind==GP_EVENT_ACTOR_DEAD) {
        campaign_set_dead(&campaign,id);
        /* Drops use the same persistent ID after reload/revisit. actors.c:2440 actor_customize_unit gives the variant's drop values: the
         * weapon (a player kind: dropped as that weapon with a random share of its magazine or battery and spare rounds), otherwise
         * nothing a player can use. An actor the table does not know keeps the old pistol ammo box. */
        gameplay_actor_t *dead=NULL;int dead_slot=-1;
        for(int i=0;i<GP_MAX_ACTORS;i++) if(gameplay.actors[i].occupied && gameplay.actors[i].id==id) { dead=&gameplay.actors[i];dead_slot=i;break; }
        /* M4: the death clip, the body and the weapon's drop delay (units.c:6817). No clip (a model with no DCDA row): the weapon falls at once. */
        unsigned drop_delay=0;
        if(dead) actor_death_start(dead_slot,dead,&drop_delay);
        const wpn_variant_t *v=dead ? weapon_variant(dead->variant_tag) : NULL;
        if(id<campaign.spawn_count && (campaign.state.spawn_flags[id]&CAMPAIGN_SPAWN_F_NO_DROP)) { /* unit_doesnt_drop_items (units.c:12104) */ }
        else if(!v) gameplay_spawn_pickup(&gameplay,0x10000u+id,0,GP_PICKUP_AMMO,24,pos);
        else if(dead->weapon<WPN_TYPES && weapon_def(dead->weapon)->tag!=WPN_NONE) {
            unsigned kind=dead->weapon;
            const wpn_def_t *d=weapon_def(kind);
            uint32_t h=(id*2654435761u)^0x9e3779b9u;
            float u1=(float)((h>>8)&0xffff)/65535.0f,u2=(float)((h*2246822519u>>8)&0xffff)/65535.0f;
            float frac=v->drop_loaded_lo+(v->drop_loaded_hi-v->drop_loaded_lo)*u1;   /* "drop weapon loaded": a fraction of the magazine / battery */
            frac=fminf(fmaxf(frac,0.0f),1.0f);
            int battery=d->rounds_loaded_maximum<=0;
            /* actors.c:3375-3407: a zero range leaves the weapon at weapon_new's default (a full magazine, the rest of the initial rounds) */
            int def_loaded=d->rounds_total_initial<d->rounds_loaded_maximum ? d->rounds_total_initial : d->rounds_loaded_maximum;
            int set_loaded=v->drop_loaded_lo>0 || v->drop_loaded_hi>0, set_ammo=v->drop_ammo_lo>0 || v->drop_ammo_hi>0;
            unsigned loaded=battery ? 0u : set_loaded ? (unsigned)(frac*(float)d->rounds_loaded_maximum+0.5f) : (unsigned)def_loaded;
            unsigned reserve=battery ? 0u : set_ammo ? v->drop_ammo_lo+(unsigned)((float)(v->drop_ammo_hi-v->drop_ammo_lo+1)*u2) : (unsigned)(d->rounds_total_initial-def_loaded);
            if(!battery && !set_loaded && set_loaded==0 && v->drop_loaded_hi<=0) frac=0;
            if(!battery && reserve>(unsigned)d->rounds_total_maximum) reserve=(unsigned)d->rounds_total_maximum;
            unsigned age_q=battery ? (set_loaded ? (unsigned)((1.0f-frac)*255.0f+0.5f) : 0u) : 0u;   /* weapons.c:1330: a battery's loaded amount is 1 - age */
            actor_drop_weapon(id,drop_delay,kind,reserve,loaded,age_q,pos);   /* unit_died also drops the carried grenades and rolls the death wildfire: neither is ported (docs/WEAPON_AUDIT.md M4 adaptations) */
        }
    }
    if(kind==GP_EVENT_ACTOR_PING) {   /* a flinch gameplay.c accepted: sync_actor_models starts the clip at this tick (hard ping or soft overlay) */
        for(int i=0;i<GP_MAX_ACTORS;i++) if(gameplay.actors[i].occupied && gameplay.actors[i].id==id) {
            actor_ping[i].id=id;actor_ping[i].tick=gameplay.tick;actor_ping[i].pending=1;
            break;
        }
    }
    if(kind==GP_EVENT_ACTOR_MELEE) {   /* a swing began (units.c:4334 unit_melee_attack_begin): sync_actor_models starts its clip at this tick (actor_animate) */
        for(int i=0;i<GP_MAX_ACTORS;i++) if(gameplay.actors[i].occupied && gameplay.actors[i].id==id) {
            if(actor_melee[i].id!=id) actor_melee[i].active=0;
            actor_melee[i].id=id;actor_melee[i].tick=gameplay.tick;actor_melee[i].pending=1;
            actor_melee[i].perm=(uint8_t)target[2];   /* the permutation gameplay.c drew as the swing began (0 the chain head, 1 its next): it times the swing */
            break;
        }
    }
    if(kind==GP_EVENT_ACTOR_SHOT) {   /* the shooter's own weapon: its trigger's firing effect sound (weapons.c:2591) */
        /* weapons.c:2802 weapon_fire -> units.c:3590 unit_handle_weapon_state_change -> unit_animation_start_overlay_action: the shot starts the
         * weapon type's fire-1 overlay (actor_fire_start: the restart priority, the refused states, the DCFA clip by weapon label; the pose
         * order and the per tick counter are in pose_actor / actor_fire_advance; docs/WEAPON_AUDIT.md M4 fire overlay) */
        uint32_t sound=weapon_trigger(WPN_PISTOL,0) ? weapon_trigger(WPN_PISTOL,0)->effects[0].fire_sound : WPN_NONE;
        for(int i=0;i<GP_MAX_ACTORS;i++) if(gameplay.actors[i].occupied && gameplay.actors[i].id==id) {
            const gameplay_actor_t *ga=&gameplay.actors[i];
            /* the variant's own weapon first (an AI-only weapon such as the hunter's fuel rod has no WPN_* kind: it used to fall back to the pistol) */
            const wpn_variant_t *va=ga->vlink==GP_VLINK_LINKED ? wpn_variant_at(ga->variant) : NULL;
            const wpn_trigger_def_t *t=va ? weapon_trigger_at(va->ai_trigger) : NULL;
            if(!t || t->effects[0].fire_sound==WPN_NONE) t=ga->weapon<WPN_TYPES ? weapon_trigger(ga->weapon,0) : NULL;
            if(t && t->effects[0].fire_sound!=WPN_NONE) sound=t->effects[0].fire_sound;
            actor_fire_start(i,&gameplay.actors[i]);
            break;
        }
        sfx_play(sound,100,128);
    }
    if(kind==GP_EVENT_EXPLOSION) fx_explosion(&fx_pool,pos,target[0]>0 ? target[0] : 2.5f);   /* the detonating projectile's damage cutoff radius */
    if(kind==GP_EVENT_CARRIER_BURST) carrier_burst(id,pos,target);   /* units.c:2689 unit_destroy -> unit_test_spawning: the body goes, the forms are queued for carrier_burst_flush */
    if(kind==GP_EVENT_PLAYER_HURT) rumble_player_damage(id,target[0]);
    if(kind==GP_EVENT_PLAYER_DEAD) player_died(pos);   /* M4: detach the first person view, wipe the flash and rumble, the body and the dead camera, the 92 tick clock */
}
static const gameplay_world_t combat_world={world_trace,actor_move,combat_event,NULL,world_trace_n,world_trace_m,world_trace_sight,world_coarse_vis};
static void actor_fall_kills(void) {
    for(int i=0;i<GP_MAX_ACTORS;i++) {   /* bipeds.c:837-850 biped_falling_damage: a biped that falls faster than the tag's maximum falling velocity takes the maximum distance damage (a kill), so an
                                          * actor over a hole in the collision does not fall forever and stay in the living count. Run after gameplay_update, not inside the actor loop. Departure: only this
                                          * branch of the fall (no harmful fall damage, no hard landing freeze), see actor_mover.c */
        if(!amove_fell((unsigned)i)) continue;
        gameplay_actor_t *a=&gameplay.actors[i];
        if(a->occupied && a->state!=GP_DEAD) gameplay_damage_actor(&gameplay,i,10000,&combat_world);
    }
}

/* hs damage_object on the player (work item F, a30 con_emitter_death): objects/damage.c object_cause_damage :1458 draws real_random_range(damage_lower_bound, damage_upper_bound) of the damage
 * effect (scale and multiplier 1, no owner team: no difficulty factor) and the shield and body pools take it (gameplay raw damage, the player's cyborg rows of the tag are 1.0: the compiler
 * checks that). The effect's screen flash, vibration and sound are the events the compiler emits next to this one. */
static void player_script_damage(uint32_t lower_bits, float upper) {
    float lower;
    memcpy(&lower, &lower_bits, sizeof(lower));
    if(gameplay.player.dead || !(upper>=lower) || !(upper>0.0f)) return;
    float amount=shz_lerpf(lower,upper,gameplay_random01());   /* real_random_range(lower, upper) */
    if(amount>0.0f) gameplay_damage_player(&gameplay,amount,&combat_world);
}

/* The blow of the player's melee, on the tick the swing's key frame lands (bipeds.c:4410 -> units.c:8996 unit_cause_player_melee_damage).
 * The damage scale is units.c:9237-9257: the forward speed over the run speed, 0 to 1 (the port's player moves by its throttle, 1 is the
 * run: a Dreamcast adaptation, there is no translational velocity object), and 1.5 once airborne more than 15 ticks. A door struck
 * opens when it was placed "opened by melee" (machine_try_to_open_with_damage); the material's melee_hit_sound and the damage effect's
 * sound play when a material was struck (unit_melee_sound, :8802). */
static void player_melee_blow(void) {
    set_camera();
    const wpn_melee_t *m=weapon_melee(weapon.kind);
    float scale=throttle_forward*(gameplay.player.crouched ? .55f : 1.0f);
    scale=scale<0.0f ? 0.0f : scale>1.0f ? 1.0f : scale;
    if(air_time>15.0f/30.0f) scale=1.5f;
    gameplay_melee_t r=gameplay_melee(&gameplay,cam,fwd_axis,m,scale,&combat_world);
    if(r.device>=0) devices_melee_open(&devices,(unsigned)r.device);
    if(r.hit && r.material!=0xFFFFu) {
        uint32_t surface=weapon_melee_hit_sound(r.material);
        if(surface!=WPN_NONE) sfx_play(surface,200,128);
        if(m->damage_sound!=WPN_NONE) sfx_play(m->damage_sound,200,128);
    }
}

/* src/ai.c glue: the BSP's portals as the navigation graph (rebuilt when a BSP loads), the world trace for line of sight, and the
 * command list status script predicates read. */
static ai_nav_portal_t ai_nav_portals[AI_NAV_MAX_PORTALS];
static ai_nav_t ai_navigation;
static const void *ai_nav_source;
static int ai_cluster(void *user,const float p[3]) { (void)user;return cluster_at(p); }
static float ai_trace(void *user,const float a[3],const float b[3]) { return world_trace_sight(user,a,b); }   /* the firing position LOS: ai_test_line_of_sight (actor_firing_position.c:1523), two-sided ignored (phase 6) */
/* WP7: can the body walk a -> b? The steering's corner skip, detour probes and reachability penalty ask the REAL body move (actor_move: both spheres,
 * the OpenCE mover's climb and slide), not a sphere sweep: a sweep at the body's height passed over sills between 0.12 and 0.15 wu that the body cannot climb
 * and sent a stuck unit into the same obstacle again (harness, docs/PERF_NOTES.md "AI movement (WP7)"). a and b are at the same height (ai.c adds
 * AI_PATH_LIFT to the feet). Returns the fraction of the way the body got (1: all of it). */
static float ai_body_trace_for(void *user,const gameplay_actor_t *actor,const float a[3],const float b[3]) {
    float pos[3]={a[0],a[1],a[2]-AI_PATH_LIFT},delta[3]={b[0]-a[0],b[1]-a[1],0.0f};
    float length=shz_sqrtf(delta[0]*delta[0]+delta[1]*delta[1]);
    if(length<1.0e-4f) return 1.0f;
    if(actor && amove_on()) {   /* OpenCE mover: the stateless probe of THIS actor's biped row, nothing of its state is touched. The mover keeps its speed along a slope, so the answer is the
                                 * share of the walk it covered (amove_probe_reach), not the xy it made; a drop it would fall off counts as blocked there */
        uint64_t t0=timer_us_gettime64();
        unsigned job=frame_profile_enter(&frame_profile,FP_PHYSICS,t0);
        PERF_ADD(trace_move);
        amove_body_t who=actor_who(actor);
        float reach=1.0f;
        bip_probe(&who,pos,delta,&reach);
        uint64_t t1=timer_us_gettime64();
        frame_profile_enter(&frame_profile,job,t1);
        amove_add_us((uint32_t)(t1-t0));
        return reach>=0.999f ? 1.0f : reach;
    } else actor_move(user,pos,delta);
    float made=shz_sqrtf((pos[0]-a[0])*(pos[0]-a[0])+(pos[1]-a[1])*(pos[1]-a[1]));
    return made>=0.999f*length ? 1.0f : made/length;
}
static float ai_body_trace(void *user,const float a[3],const float b[3]) { return ai_body_trace_for(user,NULL,a,b); }
static float ai_body_trace_actor(void *user,const gameplay_actor_t *actor,const float a[3],const float b[3]) { return ai_body_trace_for(user,actor,a,b); }
static int level_cl_status(void *user,uint32_t ref) { (void)user;return ai_command_list_status(&ai_state,&ai_data,&campaign,ref); }
static int level_ai_status(void *user,uint32_t ref) { (void)user;return ai_status(&ai_state,&campaign,&gameplay,ref); }   /* hs ai_status (ai_script.c:2988) */

/* ---- marines walking to a seat (work item E, ai_go_to_vehicle; vehicle.c vehicle_board_step owns the rule, src/ai.c AI_U_BOARD the steering) ---- */
#define BOARD_FLOOR_LIFT 3.0f   /* wu: the retry height of the floor trace when the seat marker lies inside the floor (the same value as VEHICLE_EXIT_LIFT) */
/* vehicle_board_ops_t.actor: 1 resident and alive, 0 not resident, -1 gone */
static int board_actor(void *user,unsigned spawn,float pos[3]) {
    (void)user;
    if(spawn>=campaign.spawn_count || !campaign_spawn_alive(&campaign,spawn)) return -1;
    for(int k=0;k<GP_MAX_ACTORS;k++) {
        const gameplay_actor_t *a=&gameplay.actors[k];
        if(!a->occupied || a->id!=spawn) continue;
        if(a->state==GP_DEAD) return -1;
        memcpy(pos,a->pos,12);
        return 1;
    }
    return 0;   /* populate_actors keeps a walking unit resident, so this is the few ticks before it is made */
}
/* action_vehicle_find_destination: the floor under the seat marker, as the actors position (feet) */
static int board_floor(void *user,const float seat[3],float out[3]) {
    (void)user;
    float p[3]={seat[0],seat[1],seat[2]};
    if(!coll_ground(p,VEHICLE_BOARD_FLOOR_DROP)) {
        p[0]=seat[0];p[1]=seat[1];p[2]=seat[2]+BOARD_FLOOR_LIFT;
        if(!coll_ground(p,VEHICLE_BOARD_FLOOR_DROP+BOARD_FLOOR_LIFT)) return 0;
    }
    out[0]=p[0];out[1]=p[1];out[2]=p[2]-COLL_RADIUS;
    return 1;
}
/* the walk ended: the unit sits (vehicle_riders_frame holds it) or goes back to its squad */
static void board_done(void *user,unsigned spawn,int seated) {
    (void)user;(void)seated;
    ai_set_boarding(&ai_state,spawn,0);
}
/* ai_world_t.board_dest */
static int level_board_dest(void *user,uint32_t spawn,float dest[3]) {
    (void)user;
    if(!vehicle_ready) return 0;
    if(vehicle_board_dest(&vehicles,spawn,dest)) return 1;
    return vehicle_board_find(&vehicles,spawn)>=0 ? 2 : 0;
}
/* One 30 Hz tick of action_vehicle_perform for every unit that was sent to a seat (before the AI tick that steers it). */
static void vehicle_boarding_tick(void) {
    static const vehicle_board_ops_t ops={board_actor,board_floor,board_done};
    if(!vehicle_ready) return;
    vehicle_board_step(&vehicles,&vehicle_defs,&ops,NULL);
}

static void ai_nav_build(void) {
    if(ai_nav_source==portals) return;
    ai_nav_source=portals;
    ai_navigation.portal_count=0;
    if(!portals || counts[5]==0 || counts[5]>AI_NAV_MAX_PORTALS) return;   /* too big for the table: the units walk straight */
    for(uint32_t i=0;i<counts[5];i++) {
        ai_nav_portals[i].front=portals[i].front;ai_nav_portals[i].back=portals[i].back;
        memcpy(ai_nav_portals[i].centroid,portals[i].centroid,12);
    }
    ai_navigation.portals=ai_nav_portals;ai_navigation.portal_count=(int)counts[5];ai_navigation.cluster_count=(int)counts[1];
    ai_navigation.cluster_at=ai_cluster;ai_navigation.user=NULL;
}

/* One or more 30 Hz AI ticks before the combat update. */
static void ai_frame(float dt) {
    if(!ai_data.storage) { campaign.cl_status=NULL;campaign.ai_status=NULL;return; }
    campaign.cl_status=level_cl_status;campaign.ai_status=level_ai_status;campaign.cl_user=NULL;
    ai_nav_build();
    ai_world_t world={NULL,ai_navigation.portal_count>0 ? &ai_navigation : NULL,ai_trace,&combat_world,ai_body_trace,level_board_dest};
    /* PERF_PLAN phase 6 item 7 [D]: the catch-up cap of gameplay_update (gameplay.h GP_MAX_STEPS), with its clip and epsilon, so the AI and the
     * combat update always run the same number of ticks; the ticks over the cap are dropped (gameplay.dropped_ticks counts the frames). */
    float step_dt=dt>GP_STEP*GP_MAX_STEPS ? GP_STEP*GP_MAX_STEPS : dt;
    unsigned steps=0;
    for(ai_acc+=step_dt;ai_acc+0.000001f>=GP_STEP && steps++<GP_MAX_STEPS;) {
        ai_acc-=GP_STEP;if(ai_acc<0.0f) ai_acc=0.0f;
        prof_ai_ticks++;vehicle_boarding_tick();ai_update(&ai_state,&ai_data,&campaign,&gameplay,&world);
    }
}

static float scripted_actor_health(const campaign_spawn_t *s,float value);   /* below, with the other CAMP_ACTOR code */
static void populate_actors(void) {
    chunk_key_t candidates[CAMPAIGN_MAX_SPAWNS];unsigned count=0;
    uint8_t riding[CAMPAIGN_MAX_SPAWNS];uint16_t riders[VEHICLE_MAX*VEHICLE_MAX_SEATS];
    memset(riding,0,sizeof(riding));
    for(int k=vehicle_ready ? vehicle_ride_spawns(&vehicles,riders,VEHICLE_MAX*VEHICLE_MAX_SEATS) : 0;k-->0;) if(riders[k]<CAMPAIGN_MAX_SPAWNS) riding[riders[k]]=1;   /* P-C3: a squad unit that holds a dropship seat stays resident (its slot is bound to the seat) */
    for(int k=vehicle_ready ? vehicle_board_spawns(&vehicles,riders,VEHICLE_BOARD_MAX) : 0;k-->0;) if(riders[k]<CAMPAIGN_MAX_SPAWNS) riding[riders[k]]=1;   /* work item E: so does one that walks to a seat (the sort puts them first, GP_MAX_ACTORS stays 32) */
    for(uint32_t i=0;i<campaign.spawn_count;i++) {
        const campaign_spawn_t *s=&campaign.spawns[i];
        if(s->bsp!=(unsigned)loading_bsp || !campaign_spawn_alive(&campaign,s->id) || ai_unit_held(&ai_state,s->id)) continue;   /* a squad delay: no actor yet */
        float start[3];campaign_spawn_start_pos(&campaign,s->id,start);   /* its start, or where a dropship interim order put it (P-A5) */
        const float *pos=start;
        for(unsigned k=0;k<gameplay.persistent_count;k++) if(gameplay.persistent[k].id==s->id) { pos=gameplay.persistent[k].pos;break; }
        for(int k=0;k<GP_MAX_ACTORS;k++) if(gameplay.actors[k].occupied && gameplay.actors[k].id==s->id) { pos=gameplay.actors[k].pos;break; }
        float dx=pos[0]-cam[0],dy=pos[1]-cam[1],dz=pos[2]-cam[2];
        candidates[count++]=(chunk_key_t){s->id<CAMPAIGN_MAX_SPAWNS && riding[s->id] ? -1.0f : dx*dx+dy*dy+dz*dz,(uint16_t)i};
    }
    qsort(candidates,count,sizeof(candidates[0]),chunk_key_cmp);
    if(count>GP_MAX_ACTORS) count=GP_MAX_ACTORS;
    for(int k=0;k<GP_MAX_ACTORS;k++) if(gameplay.actors[k].occupied) {
        int keep=0;for(unsigned j=0;j<count;j++) if(gameplay.actors[k].id==campaign.spawns[candidates[j].i].id) keep=1;
        if(!keep && (gameplay.actors[k].state!=GP_DEAD || gameplay_actor_death_done(&gameplay.actors[k]))) gameplay_suspend_actor(&gameplay,k);   /* a dying body keeps its slot for its clip (M4) */
    }
    for(unsigned j=0;j<count;j++) {
        const campaign_spawn_t *s=&campaign.spawns[candidates[j].i];
        int had_record=0;
        for(unsigned k=0;k<gameplay.persistent_count;k++) if(gameplay.persistent[k].id==s->id) { had_record=1;break; }
        float at[3];campaign_spawn_start_pos(&campaign,s->id,at);
        int slot=gameplay_spawn(&gameplay,s->id,(uint16_t)s->encounter,s->model_tag,(uint8_t)s->kind,(uint8_t)s->faction,at,s->yaw);
        if(slot>=0) {
            ai_apply_actor(&ai_state,s->id,&gameplay.actors[slot]);
            uint8_t sf=campaign.state.spawn_flags[s->id];
            gameplay.actors[slot].flags=(sf&CAMPAIGN_SPAWN_F_INVULNERABLE) ? GP_ACTOR_INVULNERABLE : 0;
            /* actors.c:2400 actor_customize_unit: the variant's vitality, collision body and fire block. EVERY spawn, a respawn after a
             * suspend included (gameplay_spawn clears the link); an unlinked actor fights on the legacy numbers. The setter leaves
             * a->variant_tag alone (the first-time marker below). Before the scripted health, which is a fraction of the linked maximum. */
            if(gameplay.actors[slot].vlink==GP_VLINK_UNSET) gameplay_set_actor_variant_tag(&gameplay,slot,s->variant_tag);
            if(!had_record && (sf&CAMPAIGN_SPAWN_F_HEALTH)) { gameplay.actors[slot].health=scripted_actor_health(s,campaign.state.spawn_health[s->id]); gameplay.actors[slot].shield=0; }
        }
        if(slot>=0 && gameplay.actors[slot].variant_tag==GP_INVALID_ID) {
            gameplay_actor_t *a=&gameplay.actors[slot];
            if(!ai_data.storage) gameplay_set_waypoints(&gameplay,slot,s->waypoints,s->waypoint_count);   /* with ai.bin the command list walks them */
            a->variant_tag=s->variant_tag;
            /* actors.c:2440 actor_customize_unit: the variant's weapon and grenades. The grenade count is OpenCE's random range,
             * drawn from the spawn id so a revisit gives the same actor the same count. */
            const wpn_variant_t *v=weapon_variant(s->variant_tag);
            if(v) {
                int k=weapon_kind_for_tag(v->weapon_tag);
                a->weapon=v->weapon_tag==WPN_NONE ? GP_NO_WEAPON : k>=0 ? (uint8_t)k : GP_WEAPON_UNKNOWN;
                a->grenade_type=v->grenade_type<GP_GRENADE_TYPES ? (uint8_t)v->grenade_type : GP_NO_WEAPON;
                a->ai_trigger=v->ai_trigger;
                unsigned span=v->grenade_max>=v->grenade_min ? v->grenade_max-v->grenade_min+1u : 1u;
                a->grenades=a->grenade_type==GP_NO_WEAPON ? 0 : (uint8_t)(v->grenade_min+(s->id*2654435761u>>16)%span);
            }
            actor_set_thresholds(slot,a);   /* M4: after every spawn, a respawn after a suspend included (gameplay_spawn clears them): the bipd's ping thresholds */
        }
    }
}

/* The cryotube is a stationary campaign prop, not a physics vehicle. OpenCE's unit_open selects its "stand opening" unit-seat clip;
 * unit_try_and_exit_seat selects seat animation 8 on the Chief. Animate those source clips on the named pod placement and render the Chief
 * attached to its "driver" marker while the scripted camera is active. */
static void sync_cryo_choreography(void) {
    if(!campaign_mode || cinema_mode || !models || !placements) return;
    uint32_t now=gameplay.tick;
    for(uint32_t i=0;i<static_placement_count;i++) {
        placement_t *p=&placements[i];
        if(p->script_name<0 || p->script_name>=CAMPAIGN_MAX_OBJECTS) continue;
        if(!cryo_hatch_open[p->script_name]) { p->anim.anim=-1; continue; }
        model_t *m=&models[p->model];
        if(!m->graph || !m->rig) continue;
        int clip=anim_find(&m->graph->set,"stand opening");
        int frames=clip>=0 ? anim_frame_count(&m->graph->set,clip) : 0;
        if(clip<0 || frames<=0) continue;
        uint32_t elapsed=now>=cryo_hatch_start[p->script_name] ? now-cryo_hatch_start[p->script_name] : 0;
        p->anim.anim=clip;
        p->anim.t=elapsed<(uint32_t)frames ? (float)elapsed : (float)(frames-1);
        p->anim.looping=0;
    }
    if(player_body<0 || (uint32_t)player_body>=model_count) return;
    const model_t *body=&models[player_body];
    if(!body->graph || !body->rig) return;
    int exit_clip=anim_find(&body->graph->set,"CT-driver exit");
    int exit_frames=exit_clip>=0 ? anim_frame_count(&body->graph->set,exit_clip) : 0;
    int idle_clip=anim_find(&body->graph->set,"CT-driver unarmed idle");
    int idle_frames=idle_clip>=0 ? anim_frame_count(&body->graph->set,idle_clip) : 0;
    int scripted_view=scam.on && scam.have;   /* the seated Chief is seen only from a scripted camera: the first person eye is inside his head */
    if((exit_clip<0 || exit_frames<=0) && (idle_clip<0 || idle_frames<=0)) return;
    for(uint32_t object=0;object<CAMPAIGN_MAX_OBJECTS;object++) {
        int exiting=cryo_exit_active[object] && exit_clip>=0 && exit_frames>0;
        int seated=!cryo_exit_active[object] && cryo_seated[object] && scripted_view && idle_clip>=0 && idle_frames>0;
        if(!exiting && !seated) continue;
        placement_t *tube=NULL;
        for(uint32_t i=0;i<static_placement_count;i++)
            if(placements[i].script_name==(int)object) { tube=&placements[i];break; }
        if(!tube || !campaign_cryo_model(models[tube->model].tag) || placement_count>=placement_capacity) continue;
        const model_t *m=&models[tube->model];
        unsigned node;
        anim_mat_t marker,bind,node_world,local,place,world;
        if(!model_marker(m,"driver",tube->variant,&node,&marker)) continue;
        model_node_bind(m,node,&bind);
        node_world=bind;
        if(tube->anim.anim>=0 && m->graph && m->rig) {
            anim_mat_t skin[ANIM_MAX_NODES];
            pose_placement(m,&tube->anim,0,0.0f,skin);
            anim_mat_mul(&skin[node],&bind,&node_world);
        }
        anim_mat_mul(&node_world,&marker,&local);
        placement_matrix(tube,&place);
        anim_mat_mul(&place,&local,&world);
        placement_t *chief=&placements[placement_count++];
        memset(chief,0,sizeof(*chief));
        chief->model=(uint16_t)player_body;chief->actor=-1;chief->device=-1;chief->script_name=-1;
        chief->kind=1;chief->scale=1.0f;chief->seated=1;
        memcpy(chief->pos,world.elem+9,12);
        shz_mat3x3_transpose((const shz_mat3x3_t *)world.elem,(shz_mat3x3_t *)chief->r);
        if(seated) {   /* OpenCE: the seat's idle clip until the exit clip starts */
            chief->anim.anim=idle_clip;
            chief->anim.t=(float)(now%(uint32_t)idle_frames);
            chief->anim.looping=1;
        } else {
            uint32_t elapsed=now>=cryo_exit_start[object] ? now-cryo_exit_start[object] : 0;
            chief->anim.anim=exit_clip;
            chief->anim.t=elapsed<(uint32_t)exit_frames ? (float)elapsed : (float)(exit_frames-1);
            chief->anim.looping=0;
        }
        placement_visibility(chief);
    }
}

/* The actors' and the bodies' placements, rebuilt every frame from persistent state (M4): each actor's animator in gameplay_actor_t,
 * advanced by the ticks since the last call (no more tick % frames), and the corpse pool. Called once per frame. */
static void sync_actor_models(void) {
    if(!models || !placements || !placement_order) { loading_error=1;return; }
    placement_count=static_placement_count;
    corpse_frame++;
    uint32_t now=gameplay.tick;
    if(now<animator_tick) animator_tick=now;   /* the clock went back without a reset: no animation time passes */
    unsigned delta=now-animator_tick;
    if(delta>240) delta=240;
    weapon_drops_update(now);
    corpse_tick(now);
    for(int i=0;i<GP_MAX_ACTORS;i++) {
        gameplay_actor_t *a=&gameplay.actors[i];
        /* a dead actor whose clip is over, or whose body the pool draws, has no placement of its own */
        if(!a->occupied || (a->state==GP_DEAD && (a->pop_done || gameplay_actor_death_done(a) || corpse_find_by_actor(&corpse_pool,a->id)>=0))) continue;
        unsigned model=model_count;
        for(unsigned j=0;j<model_count;j++) if(models[j].tag==a->model_tag) { model=j;break; }
        if(model==model_count) { loading_error=1;continue; }
        if(placement_count>=placement_capacity) { loading_error=1;return; }
        placement_t *p=&placements[placement_count++];
        memset(p,0,sizeof(*p));p->model=(uint16_t)model;p->actor=(int16_t)i;p->device=-1;p->scale=1;
        /* the spawn's dce-map-editor LOD (campaign spawn flags bits 1-2; spawn id == row index, campaign.c validate) */
        if(a->id<campaign.spawn_count && campaign.spawns && campaign.spawns[a->id].id==a->id)
            p->lod=(uint8_t)((campaign.spawns[a->id].flags&CAMPAIGN_SPAWN_LOD_MASK)>>CAMPAIGN_SPAWN_LOD_SHIFT);
        /* a dead actor with no death clip (a model with no DCDA row) keeps the old death: the idle pose rolled 90 degrees */
        memcpy(p->pos,a->pos,12);rotation(a->yaw,0,a->state==GP_DEAD?1.5707963f:0,p->r);
        const model_t *mm=&models[model];
        if(mm->graph && mm->rig) {
            actor_animate(i,a,mm,delta);
            p->anim.anim=a->anim.base.anim;   /* draw_models poses an actor placement from a->anim (pose_actor); this only says it is animated */
            p->anim.t=a->anim.base.t;p->anim.looping=a->anim.base.looping;
        } else p->anim.anim=-1;
        placement_visibility(p);
    }
    animator_tick=now;
    for(int s=0;s<CORPSE_MAX;s++) {   /* the bodies, after the actors: a placement each, actor -1, the corpse flag */
        const corpse_t *c=corpse_get(&corpse_pool,s);
        if(!c) continue;
        if(corpse_fade_alpha(c)<=0.0f) { corpse_remove(&corpse_pool,s);corpse_vis[s].valid=0;continue; }   /* faded out: gone */
        unsigned model=model_count;
        if(c->is_player && player_body>=0 && (uint32_t)player_body<model_count) model=(unsigned)player_body;   /* the Chief's body, not a placed Chief over the cinematic graph */
        else for(unsigned j=0;j<model_count;j++) if(models[j].tag==c->model_tag) { model=j;break; }
        if(model==model_count || !models[model].graph || !models[model].rig) continue;   /* its model is not loaded in this BSP: not drawn, kept until evicted */
        if(placement_count>=placement_capacity) break;
        placement_t *p=&placements[placement_count++];
        memset(p,0,sizeof(*p));p->model=(uint16_t)model;p->actor=-1;p->device=-1;p->scale=1;p->corpse=(uint8_t)(s+1);
        memcpy(p->pos,c->pos,12);rotation(c->yaw,0,0,p->r);
        p->anim.anim=c->clip;p->anim.t=corpse_hold_time(&models[model],c,now);
        /* a settled body keeps its cluster reach; a moving one flows through the portals again each frame */
        if(corpse_vis[s].valid) { memcpy(p->reach,corpse_vis[s].reach,sizeof(p->reach));p->cluster=corpse_vis[s].cluster; }
        else {
            placement_visibility(p);
            memcpy(corpse_vis[s].reach,p->reach,sizeof(p->reach));corpse_vis[s].cluster=p->cluster;corpse_vis[s].valid=c->done;
        }
    }
    sync_vehicle_placements();   /* P-B3: the gameplay vehicles and their seated riders, after the actors and the bodies */
    sync_cryo_choreography();
}

/* Footsteps of the moving actors (src/footstep.c, bipeds.c biped_try_to_make_footsteps): the foot frames of the move clip
 * sync_actor_models poses (same stance/move choice), replayed per gameplay tick as frame = tick % frames. Actors stay in the stand
 * seat, so every step is the run event; an actor whose model has no foot tag (captain, monitor ...) is silent. */
static void actor_footsteps(void) {
    if(!footstep_loaded() || !models) return;
    for(int i=0;i<GP_MAX_ACTORS;i++) {
        const gameplay_actor_t *a=&gameplay.actors[i];
        int foot=a->occupied && a->state!=GP_DEAD && a->moving>0 ? footstep_foot_for_model(a->model_tag) : -1;   /* WP7: walking = throttled (a->moving), whatever the combat state says */
        unsigned model=model_count;
        for(unsigned j=0;j<model_count && foot>=0;j++) if(models[j].tag==a->model_tag) { model=j;break; }
        if(model==model_count || !models[model].graph) { footstep_actor_stop(i);continue; }
        const model_t *mm=&models[model];
        int move=actor_move_clip(a,mm);   /* WP7b: the clip of the direction the unit moves in (back / strafe too), so the steps do not go silent */
        /* M4: the actor has its own animator now (it starts the move clip at frame 0 and blends 6 ticks into it), so the steps follow the
         * frame it really shows: silent while it is not in the move loop (a hard ping, a death), and the tick handed to the replay is
         * offset so that (tick % frames) is the animator's frame (the footstep module replays frame = tick % frames per tick). The offset
         * is constant while the loop's wrap point is frame 0 (CONFIRMED for the a10 marine, elite and grunt idle and move-front clips:
         * none has a loop frame; the footstep module's own tick % frames replay would drift on a graph that does). */
        if(a->anim.base.anim!=move || !a->anim.base.looping) { footstep_actor_stop(i);continue; }
        int left=0,right=0;
        anim_foot_frames(&mm->graph->set,move,&left,&right);
        unsigned frames=(unsigned)anim_frame_count(&mm->graph->set,move);
        uint32_t tick=gameplay.tick;
        if(frames) { unsigned shown=(unsigned)(a->anim.base.t+0.5f)%frames;tick+=(shown+frames-tick%frames)%frames; }   /* t is whole ticks up to float error */
        footstep_actor_step(i,a->id,foot,a->pos,frames,(unsigned)left,(unsigned)right,tick);
    }
}

static void populate_pickups(void) {
    float feet[3]={cam[0],cam[1],cam[2]-coll_eye_offset(player_head)-COLL_RADIUS};
    gameplay_update_pickup_residency(&gameplay,feet,4.0f);
    for(unsigned i=0;i<static_placement_count;i++) {
        placement_t *p=&placements[i];
        if(p->kind!=3 && p->kind!=4) continue;
        /* weapons.bin items: the scenario weapon / equipment palette by model tag. Over shield and other powerups are not in
         * the port yet (the old name match never recognised the over shield either). */
        const wpn_item_t *item=weapon_item(models[p->model].tag);
        if(!item) continue;
        unsigned kind,amount=item->amount;
        if(item->kind==WPN_ITEM_HEALTH) kind=GP_PICKUP_HEALTH;
        else if(item->kind==WPN_ITEM_GRENADE && item->grenade_type<GP_GRENADE_TYPES) kind=GP_PICKUP_GRENADE+item->grenade_type;
        else if(item->kind==WPN_ITEM_WEAPON && item->weapon_kind<WPN_PLAYABLE) kind=GP_PICKUP_WEAPON+item->weapon_kind;
        else if(item->kind==WPN_ITEM_AMMO && item->weapon_kind<WPN_PLAYABLE) kind=GP_PICKUP_AMMO+item->weapon_kind;
        else continue;
        uint32_t id=2166136261u;const uint8_t *bytes=(const uint8_t *)p->pos;
        for(unsigned k=0;k<12;k++) id=(id^bytes[k])*16777619u;
        id^=models[p->model].tag;
        for(unsigned k=0;k<gameplay.pickup_save_count;k++) if(gameplay.pickup_save[k].id==id && !gameplay.pickup_save[k].remaining) p->hidden=1;
        float dx=p->pos[0]-cam[0],dy=p->pos[1]-cam[1];
        if(p->hidden || p->absent || dx*dx+dy*dy>9) continue;   /* absent: a scripted object not created yet (object_create) */
        int slot=gameplay_spawn_pickup(&gameplay,id,models[p->model].tag,kind,amount,p->pos);
        if(slot==GP_SPAWN_DEAD) p->hidden=1;
    }
}

/* The shot just fired by the player (weapons.c:2373 trigger_create_projectiles): one hitscan or projectile per
 * projectiles_per_shot, each turned by the trigger's error. Hitscan projectiles are traced now with the distance damage scale and
 * the overpenetration of their response table; the others enter the pool with the aim assist target to home on. */
static void fire_player_shot(const float aim[3]) {
    const wpn_trigger_def_t *t=weapon_trigger(weapon.kind,weapon.last_trigger);
    if(!t) return;
    float dirs[16][3];
    int n=weapon_shot_directions(&weapon,aim,zoom_level>=0,dirs,16);
    for(int i=0;i<n;i++) {
        if(t->projectile_def==WPN_NO_PROJECTILE) {   /* the built-in table (no weapons.bin): flat damage */
            if(t->hitscan) gameplay_hitscan(&gameplay,cam,dirs[i],weapon_range(&weapon),weapon_damage(&weapon),&combat_world);
        } else if(t->hitscan) {
            gameplay_shot_t shot;
            gameplay_hitscan_def(&gameplay,t->projectile_def,cam,dirs[i],-1,&combat_world,&shot);
            if(shot.hit_world) fx_impact(&fx_pool,shot.point,shot.normal);
            const wpn_projectile_def_t *pd=weapon_projectile(t->projectile_def);
            if(pd && pd->contrail_tag!=WPN_NONE) {   /* the assault rifle and the sniper leave a streak (projectile contrail, W7) */
                float range=pd->max_range>0 ? pd->max_range : 60.0f,end[3];
                if(shot.hit_world || shot.bodies) memcpy(end,shot.point,12);
                else for(int k=0;k<3;k++) end[k]=cam[k]+dirs[i][k]*range;
                float start[3]={cam[0]+fwd_axis[0]*0.5f+right_axis[0]*0.10f-up_axis[0]*0.06f,cam[1]+fwd_axis[1]*0.5f+right_axis[1]*0.10f-up_axis[1]*0.06f,
                                cam[2]+fwd_axis[2]*0.5f+right_axis[2]*0.10f-up_axis[2]*0.06f};
                add_tracer(start,end,0.07f,0.012f,0xffffe0a0u);
            }
        } else {
            float origin[3]={cam[0]+dirs[i][0]*0.3f,cam[1]+dirs[i][1]*0.3f,cam[2]+dirs[i][2]*0.3f};
            gameplay_fire_projectile(&gameplay,t->projectile_def,origin,dirs[i],-1,aim_has ? aim_cur.actor : GP_TARGET_NONE);
        }
    }
}

/* ---- weapon swap and drops (players.c:4261 player_examine_nearby_item, :3768 player_handle_weapon_swap, units.c:7743) ----
 * A weapon on the ground the player cannot pick up (two are carried) is offered with the swap prompt. The action button (the reload
 * button, hud icon 18) held for SWAP_HOLD_TICKS swaps: the weapon in hand drops at the player's feet and the new one is readied;
 * a tap still reloads (the reload command is the release of a short press while a swap is on offer). */
#define SWAP_HOLD_TICKS 7
#define SWAP_REACH 0.9f
static int swap_slot=-1;
static int wall_kit;   /* 1: a wall health/shield kit is in action range (OpenCE action/reload) */
static uint8_t crouch_latched;   /* dedicated crouch button (dual-stick D-pad down): tap toggles */
static float reload_hold;
static uint8_t swap_latched;
static uint32_t drop_serial;

static int reload_command(int held,float dt) {
    int tap=0;
    if(held) reload_hold+=dt;
    else { tap=reload_hold>0 && reload_hold<SWAP_HOLD_TICKS*GP_STEP; reload_hold=0;swap_latched=0; }
    if(wall_kit) return 0;   /* the action button uses the kit this frame; it does not reload */
    return swap_slot>=0 ? tap : held;
}

/* Takes a collected or swapped-for weapon pickup into the inventory. */
static void take_weapon_pickup(const gameplay_collected_t *c) {
    unsigned kind=c->kind-GP_PICKUP_WEAPON;
    if(kind>=WPN_TYPES) return;
    const wpn_def_t *d=weapon_def(kind);
    unsigned loaded=c->loaded==GP_LOADED_FULL ? (unsigned)(d->rounds_loaded_maximum>0 ? d->rounds_loaded_maximum : 0) : c->loaded;
    if(weapon_take(&weapon,kind,(int)loaded,(int)c->amount,(float)c->age_q/255.0f)) { viewmodel_init();zoom_level=-1; }
}

/* A dropped weapon lies 0.3 world units ahead of the player, on the ground; its id is persistent (pickup_save), model_tag 0 marks
 * a procedural drop (gameplay_update_pickup_residency restores it). */
static void drop_weapon(unsigned kind,int loaded,int reserve,float age,const float feet[3]) {
    float pos[3]={feet[0]+fwd_axis[0]*0.3f,feet[1]+fwd_axis[1]*0.3f,feet[2]};
    pos[2]+=COLL_RADIUS;coll_ground(pos,.4f);pos[2]-=COLL_RADIUS;
    unsigned q=(unsigned)(age*255.0f+0.5f);
    gameplay_spawn_weapon_pickup(&gameplay,0x20000000u|(drop_serial++&0xfffffffu),0,kind,(unsigned)(reserve<0?0:reserve),(unsigned)(loaded<0?0:loaded),q>255?255:q,pos);
}

static void update_weapon_swap(const float feet[3]) {
    hud_game_swap_prompt(-1);
    swap_slot=-1;
    if(vehicle_offer.result>=VEH_ACT_ENTER_VEHICLE || control_offer>=0) { reload_hold=0;return; }   /* player_set_action_result: enter_vehicle (8), touch_device (10) and flip_vehicle (11, G / V2) outrank swap_for_weapon (6) */
    if(!campaign_armed || gameplay.player.dead || weapon_count(&weapon)<2) { reload_hold=0;return; }
    gameplay_collected_t c;
    int slot=gameplay_nearest_weapon(&gameplay,feet,SWAP_REACH,&c,&combat_world);
    if(slot<0) { reload_hold=0;return; }
    unsigned kind=c.kind-GP_PICKUP_WEAPON;
    if(kind>=WPN_TYPES || !weapon_can_swap(&weapon,kind,(float)c.age_q/255.0f)) { reload_hold=0;return; }
    swap_slot=slot;
    hud_game_swap_prompt(weapon_def(kind)->pickup_message);
    if(reload_hold<SWAP_HOLD_TICKS*GP_STEP || swap_latched) return;
    swap_latched=1;
    gameplay_remove_pickup(&gameplay,slot);   /* first: the dropped weapon needs a pickup slot */
    unsigned dk;int dl,dr;float da;
    int r=weapon_drop_current(&weapon,&dk,&dl,&dr,&da);
    if(r==1) drop_weapon(dk,dl,dr,da,feet);
    take_weapon_pickup(&c);
    hud_game_item(weapon_def(kind)->pickup_message,0,(int)(timer_ms_gettime64()*30/1000));
}

/* ---- driver mode (vehicles spec P-B4, docs/VEHICLES.md "Driver mode") ----
 * OpenCE: game/players.c player_examine_nearby_objects -> player_examine_nearby_vehicle (only a player with no parent object examines), player_set_action_result,
 * player_handle_action (enter_vehicle -> unit_enter_seat); units/units.c unit_find_nearby_seat, unit_enter_seat (the unit is attached to the seat marker and
 * becomes the vehicle's driver / gunner), unit_try_and_exit_seat -> the exit animation -> unit_exit_seat_end (a PLAYER driver's control is copied into the
 * vehicle in every animation state, units.c unit_update); camera/following_camera.c + camera/observer.c (the third person camera); interface/hud.c
 * (the enter_vehicle / exit_vehicle state messages). The port keeps the player's body at the seat (cam is the body's eye: AI, volumes and saves see
 * a seated player) and only the picture is the chase camera (render()). */
#define VEHICLE_SEAT_EYE 0.30f   /* wu above the seat marker: the seated Chief's eye. HYPOTHESIS (not read), only the AI's and the volumes' view of him */
#define VEHICLE_OFFER_RADIUS 10.0f   /* players.c / the spec's search radius; the 1.0 wu seat test inside it decides */

/* The Chief's clip length in ticks (the clips are 30 fps data): 0 when the clip or his graph is missing, which makes the transition instant. */
static int vehicle_clip_ticks(int clip) {
    if (clip < 0 || player_body < 0 || !models[player_body].graph) return 0;
    int n = anim_frame_count(&models[player_body].graph->set, clip);
    return n > 0 ? (n > 255 ? 255 : n) : 0;
}

/* The player's bounding sphere centre (unit_find_nearby_seat measures from it). OpenCE objects.c: node 0 transformed by the tag's bounding offset, which for
 * the cyborg is (-0.02, 0, 0) with a radius of 0.45: the pelvis. The port has no node 0 for the player, so the centre is the middle of the pill (feet sphere
 * centre + half the head height, about 0.35 wu over the sole, where a 2.1 m Chief has his pelvis). HYPOTHESIS for the height; the 1.0 wu test is generous around it. */
static void vehicle_body_centre(float centre[3]) {
    centre[0] = cam[0]; centre[1] = cam[1];
    centre[2] = cam[2] - coll_eye_offset(player_head) + 0.5f * player_head;
}

/* player_examine_nearby_objects for the vehicles, once a frame on foot: the ENTER_VEHICLE proposal and its prompt. It outranks every weapon action
 * (enum order), so while it is up update_weapon_swap stands down and the action button does not reload. */
static void vehicle_offer_update(float dt, const float feet[3]) {
    vehicle_action_reset(&vehicle_offer);
    if (player_vehicle >= 0) return;   /* seated: vehicle_player_frame owns the exit prompt */
    hud_game_vehicle_prompt(0, -1, -1);
    float speed2 = 0.0f;
    if (vehicle_player_last_valid && dt > 0.001f) {
        float d[3] = { feet[0] - vehicle_player_last[0], feet[1] - vehicle_player_last[1], feet[2] - vehicle_player_last[2] };
        const float ticks = dt * 30.0f;   /* wu per tick squared: the magnitude is not taken (the fsrra magnitude of a zero step is NaN) */
        speed2 = shz_vec3_magnitude_sqr(shz_vec3_init(d[0], d[1], d[2])) / (ticks * ticks);
    }
    memcpy(vehicle_player_last, feet, 12);
    vehicle_player_last_valid = 1;
    if (!vehicle_ready || player_vehicle >= 0 || gameplay.player.dead || player_input_off || cinematic_on) return;
    /* player_examine_nearby_vehicle: !unit_overcharged (weapons.c weapon_overcharged: the primary trigger charging or charged, a held plasma pistol shot) */
    if (weapon.trigger_state == WPN_TRIGGER_CHARGING || weapon.trigger_state == WPN_TRIGGER_CHARGED) return;
    float centre[3];
    vehicle_body_centre(centre);
    for (int i = 0; i < VEHICLE_MAX; i++) {
        const vehicle_t *v = &vehicles.v[i];
        if (!v->created || v->type >= VEHICLE_TYPES_MAX || vehicle_model[v->type] < 0 || v->parent) continue;
        if (shz_vec3_distance_sqr(shz_vec3_init(centre[0], centre[1], centre[2]), shz_vec3_init(v->com[0], v->com[1], v->com[2])) >
            VEHICLE_OFFER_RADIUS * VEHICLE_OFFER_RADIUS) continue;
        vehicle_examine_player(&vehicle_defs, v, i, vehicle_seat_marker[v->type], centre, speed2, &vehicle_offer);
    }
    if (vehicle_offer.result == VEH_ACT_ENTER_VEHICLE) {
        const vehicle_t *v = &vehicles.v[vehicle_offer.object];
        const dcvh_type_t *ty = &vehicle_defs.types[v->type];
        hud_game_swap_prompt(-1);
        hud_game_vehicle_prompt(1, vehicle_defs.seats[ty->first_seat + vehicle_offer.seat].icon_text, ty->icon_text);
    } else if (vehicle_offer.result == VEH_ACT_FLIP_VEHICLE) {   /* CE fidelity G / V2: hud.c :580 _hud_message_flip_vehicle with the vehicle's icon text */
        hud_game_swap_prompt(-1);
        hud_game_vehicle_prompt(5, vehicle_defs.types[vehicles.v[vehicle_offer.object].type].icon_text, -1);
    }
}

/* players.c player_examine_nearby_objects -> player_examine_nearby_device, once a frame on foot: the touch_device proposal (action result 10, which outranks
 * enter_vehicle 8, swap_for_weapon 6 and reload 0, so a control on offer takes the vehicle's and the swap's prompts and the action key does not reload).
 * Camera = the unit's camera position (the eye), aiming vector = where the player looks; the Chief's bounding sphere is the one the vehicle seat test uses
 * (DEVICE_BIPED_RADIUS, cyborg 0.45). hud.c: custom_device (the custom name) or touch_device. */
static void control_offer_update(void) {
    control_offer = -1;
    if (!device_controls.count || player_vehicle >= 0 || gameplay.player.dead || player_input_off || cinematic_on) return;
    float centre[3];
    vehicle_body_centre(centre);
    control_offer = device_control_examine(&devices, &device_controls, centre, DEVICE_BIPED_RADIUS, cam, fwd_axis);
    if (control_offer < 0) return;
    const device_control_t *c = &device_controls.c[control_offer];
    vehicle_action_reset(&vehicle_offer);   /* the higher action result wins the player's one action */
    hud_game_swap_prompt(-1);
    if (c->custom_name >= 0) hud_game_vehicle_prompt(3, c->custom_name, -1);
    else hud_game_vehicle_prompt(4, c->icon_text, -1);
}

/* players.c player_handle_action, _player_action_result_touch_device -> device_touched -> control_touched -> control_toggle on the press of the action key. */
static void control_player_touch(void) {
    if (control_offer < 0 || control_offer >= (int)device_controls.count) return;
    const device_control_t *c = &device_controls.c[control_offer];
    int changed = device_control_touch(&devices, c);
    printf("Control %u touched: group %s\n", (unsigned)c->id, changed ? "changed" : "denied");
    reload_hold = 0; swap_latched = 1; control_latch = 1;
    control_offer = -1;
}

/* player_handle_action -> unit_enter_seat for the player.  vehicle_enter_instant: no enter clip (vehicle_load_magic puts the unit in at once, P-C2). */
static int vehicle_enter_instant;
static void vehicle_player_enter(int vi, int seat) {
    const vehicle_t *v = &vehicles.v[vi];
    int clip = seat < VEHICLE_SEATS_DRAWN && vehicle_seat_draw[v->type][seat].ok ? vehicle_seat_draw[v->type][seat].enter : -1;
    if (!vehicle_enter(&vehicles, &vehicle_defs, vi, seat, vehicle_enter_instant ? 0 : vehicle_clip_ticks(clip))) return;
    player_vehicle = vi; player_seat = seat;
    vehicle_action_reset(&vehicle_offer);
    hud_game_vehicle_prompt(0, -1, -1);
    hud_game_swap_prompt(-1);
    zoom_level = -1; aim_has = 0; weapon.melee_ticks = 0;          /* unit_enter_seat: unit_unzoom, the weapon put away */
    gameplay.player.crouched = 0; player_head = COLL_HEAD;
    reload_hold = 0; swap_slot = -1; swap_latched = 1;
    aim_yaw_held = aim_pitch_held = 0.0f;
    throttle_forward = throttle_left = 0.0f;
    printf("Vehicle: entered %s seat %d (slot %d)\n", vehicle_defs.seats[vehicle_defs.types[v->type].first_seat + seat].label, seat, vi);
}

/* units.c unit_exit_seat_end: the root of the exit clip's last frame in the seat marker's frame (the node matrix the unit is detached at), or none. */
static int vehicle_exit_hint(unsigned type, int seat, float out[3]) {
    if (seat >= VEHICLE_SEATS_DRAWN || !vehicle_seat_draw[type][seat].ok || player_body < 0 || !models[player_body].graph) return 0;
    int clip = vehicle_seat_draw[type][seat].exit;
    const anim_set_t *set = &models[player_body].graph->set;
    int n = clip >= 0 ? anim_frame_count(set, clip) : 0;
    if (n <= 0 || set->node_count == 0 || set->node_count > ANIM_MAX_NODES) return 0;
    anim_orient_t o[ANIM_MAX_NODES];
    anim_orient_base(set, clip, (float)(n - 1), o);
    memcpy(out, o[0].pos, 12);
    return 1;
}

/* The body test of vehicle_exit_position: a floor under the point, head room, and nothing solid between the seat and the spot (the BSP only: vehicles
 * are not solids for on-foot units in v1, adaptation 12). ctx is the seat's world position. feet = the feet sphere's centre on the floor. */
static int vehicle_exit_fit(void *ctx, const float p[3], float feet[3]) {
    const float *seat = ctx;
    float pos[3] = { p[0], p[1], p[2] + 0.4f }, top[3];
    coll_trace_t t;
    if (!coll_ground(pos, 3.0f)) return 0;
    memcpy(top, pos, 12);
    top[2] += 0.05f;
    if (coll_trace_body(pos, top, &t) && t.fraction < 1.0f) return 0;
    float from[3] = { seat[0], seat[1], pos[2] };
    if (coll_trace_body(from, pos, &t) && t.fraction < 1.0f) return 0;
    memcpy(feet, pos, 12);
    return 1;
}

/* Where the player would stand if he left now (feet sphere centre), without leaving. 0 when the vehicle or seat is gone. */
static int vehicle_player_exit_point(float feet[3]) {
    if (player_vehicle < 0) return 0;
    const vehicle_t *v = &vehicles.v[player_vehicle];
    if (!v->created || vehicle_player_seat(v) != player_seat || v->type >= VEHICLE_TYPES_MAX || player_seat >= VEHICLE_MAX_SEATS) return 0;
    const vehicle_marker_t *mk = &vehicle_seat_marker[v->type][player_seat];
    float seat_w[3], hint[3];
    vehicle_model_to_world(&vehicle_defs, v, mk->ok ? mk->pos : (const float[3]){ 0, 0, 0 }, seat_w);
    vehicle_body_t body = { vehicle_exit_fit, seat_w, COLL_RADIUS };
    if (vehicle_exit_position(&vehicle_defs, v, player_seat, mk, vehicle_exit_hint(v->type, player_seat, hint) ? hint : NULL, &body, feet)) return 1;
    memcpy(feet, seat_w, 12);
    return 1;
}

/* unit_exit_seat_end for the player: the end of the exit clip, a death, a vehicle that went away. */
static void vehicle_player_leave(void) {
    if (player_vehicle < 0) return;
    float feet[3];
    int have = vehicle_player_exit_point(feet);
    const float eye = coll_eye_offset(player_head);
    if (have) vehicle_exit_finish(&vehicles, player_vehicle);
    else { feet[0] = cam[0]; feet[1] = cam[1]; feet[2] = cam[2] - eye; }
    cam[0] = feet[0]; cam[1] = feet[1]; cam[2] = feet[2] + eye;
    player_fall = 0.0f; player_grounded = 1;
    pitch = pitch > 1.4f ? 1.4f : pitch < -1.4f ? -1.4f : pitch;
    reload_hold = 0; swap_latched = 1; swap_slot = -1;
    zoom_level = -1;
    vehicle_player_clear();
    viewmodel_init();                                              /* unit_adjust_for_seat_change: the weapon is readied again */
    printf("Vehicle: left the seat\n");
}

/* The saved player position while seated is where he would stand outside (vehicles spec D11): a revert puts him beside where the vehicle was. */
static void vehicle_checkpoint_eye(float eye[3]) {
    float feet[3];
    memcpy(eye, cam, 12);
    if (vehicle_player_exit_point(feet)) { eye[0] = feet[0]; eye[1] = feet[1]; eye[2] = feet[2] + coll_eye_offset(player_head); }
}

/* Vehicles spec D11, P-B6. The checkpoint keeps the whole vehicle table (pointer free, about 1.9 KB) and the player's seat, so a revert puts every truck
 * where it was with its speed, riders and enter / exit clip, and a player who was driving back at the wheel. OpenCE: saved games/game_state.c
 * game_state_save / game_state_revert write and read the whole game state image, and the object data (vehicles with their seats and riders) is a game state data
 * array (objects.c object_header_data = game_state_data_new), so a revert restores every vehicle bit for bit and a driver at the wheel. The saved GAME (VMU) keeps the table and the seat too
 * (save_world.c, SAVE_VERSION 5; game_state_save_to_persistent_storage reverts to the checkpoint and writes the whole image): checkpoint.eye is the spot OUTSIDE the seat (vehicle_checkpoint_eye),
 * and the revert or the Continue then snaps him into the seat on the first frame (vehicle_player_frame). The labelled differences of a Continue: a driven truck restarts at rest and the units
 * restart their AI (docs/SAVEGAME.md). */
static void vehicle_checkpoint_save(void) {
    checkpoint.vehicles = vehicles;
    checkpoint.vehicles_valid = vehicle_ready;
    checkpoint.vehicles_bsp = vehicle_bsp;
    checkpoint.vehicle_seat = player_seat;
    checkpoint.vehicle_seat_slot = player_vehicle;
}

/* restore_checkpoint: the BSP load that follows empties the table (vehicle_models_load), so the saved one is put back after that. A saved game has no
 * table (vehicles_valid 0): the vehicles come back from the object bits at their placements and the player is on foot. */
static void vehicle_checkpoint_restore(void) {
    vehicles_init(&vehicles);vehicle_accum=0;vehicle_retry_tick=0;
    vehicle_player_clear();
    vehicle_checkpoint_pending = checkpoint.vehicles_valid;
}

/* After the models of a BSP load: only the table of the BSP it was saved in, and only once (a later BSP switch starts empty again). */
static void vehicle_checkpoint_apply(void) {
    int pending = vehicle_checkpoint_pending;
    vehicle_checkpoint_pending = 0;
    if (!pending || !vehicle_ready || checkpoint.vehicles_bsp != vehicle_bsp) return;
    vehicles = checkpoint.vehicles;
    vehicle_accum = 0.0f;
    int slot = checkpoint.vehicle_seat_slot, seat = checkpoint.vehicle_seat;
    if (slot >= 0 && slot < VEHICLE_MAX && seat >= 0 && seat < VEHICLE_MAX_SEATS && vehicles.v[slot].created && vehicles.v[slot].rider[seat] == 1) {
        player_vehicle = slot; player_seat = seat;
        float feet[3];
        vehicle_player_frame(feet);   /* the body into the seat now, not a frame later */
    } else {
        for (int i = 0; i < VEHICLE_MAX; i++)   /* a table that names the player in no seat he has: nobody rides for him */
            for (int k = 0; k < VEHICLE_MAX_SEATS; k++) if (vehicles.v[i].rider[k] == 1) { vehicles.v[i].rider[k] = 0; if (vehicles.v[i].driver == 0) vehicles.v[i].driver = -1; }
    }
}

/* After the vehicles ran this frame: the seated body follows the seat, the exit clip's end lets him go, a death throws him out. feet is the gameplay
 * feet (the floor contact point), updated in place. */
static void vehicle_player_frame(float feet[3]) {
    if (player_vehicle < 0) return;
    const vehicle_t *v = &vehicles.v[player_vehicle];
    if (!v->created || vehicle_player_seat(v) != player_seat) { vehicle_player_leave(); return; }
    if (gameplay.player.dead || v->seat_phase == VEHICLE_PHASE_EXIT_DONE) {
        vehicle_player_leave();
        feet[0] = cam[0]; feet[1] = cam[1]; feet[2] = cam[2] - coll_eye_offset(player_head) - COLL_RADIUS;
        return;
    }
    const vehicle_marker_t *mk = &vehicle_seat_marker[v->type][player_seat];
    float seat_w[3];
    if (mk->ok) vehicle_model_to_world(&vehicle_defs, v, mk->pos, seat_w); else memcpy(seat_w, v->com, 12);
    for (int k = 0; k < 3; k++) cam[k] = seat_w[k] + v->up[k] * VEHICLE_SEAT_EYE;
    feet[0] = cam[0]; feet[1] = cam[1]; feet[2] = cam[2] - coll_eye_offset(player_head) - COLL_RADIUS;
    player_fall = 0.0f; player_grounded = 1;
    hud_game_vehicle_prompt(v->seat_phase == VEHICLE_PHASE_SEATED ? 2 : 0, vehicle_defs.types[v->type].icon_text, -1);   /* exit_vehicle: only when not busy (unit_animation_busy) */
}

/* The seated player's frame of input (the walking block is skipped): look turns the facing at the seat's rates, the sticks drive. */
static void vehicle_seated_input(const controls_out_t *co, float dt, float look_scale, float pitch_sign, int entered_now) {
    vehicle_t *v = &vehicles.v[player_vehicle];
    const dcvh_seat_t *seat = &vehicle_defs.seats[vehicle_defs.types[v->type].first_seat + player_seat];
    controls_vehicle_t cv;
    controls_vehicle_map(co, &cv);
    /* player_control.c ~1085: the look is the matg look function times the SEAT's rate (units: radians per tick), the on-foot rate where the seat names none */
    const aim_control_t *ac = aim_tags_load() == 0 ? aim_tags_control() : NULL;
    float yin = cv.look_yaw, pin = cv.look_pitch;
    if (yin != 0 && (((co->digital >> ACT_LOOK_LEFT) & 1u) || ((co->digital >> ACT_LOOK_RIGHT) & 1u))) { aim_yaw_held += dt; yin = (yin > 0 ? 1.0f : -1.0f) * aim_pitch_input(aim_yaw_held); }
    else aim_yaw_held = 0.0f;
    if (pin != 0 && (((co->digital >> ACT_LOOK_UP) & 1u) || ((co->digital >> ACT_LOOK_DOWN) & 1u))) { aim_pitch_held += dt; pin = (pin > 0 ? 1.0f : -1.0f) * aim_pitch_input(aim_pitch_held); }
    else aim_pitch_held = 0.0f;
    pin *= pitch_sign;
    pin = pin > 1.0f ? 1.0f : pin < -1.0f ? -1.0f : pin;
    float dyaw, dpitch;
    if (ac) {
        dyaw = seat->yaw_rate > 0.0f ? aim_look_function(ac, -yin) * seat->yaw_rate : aim_look_rate(ac, 0, -yin, NULL, dt);
        dpitch = seat->pitch_rate > 0.0f ? aim_look_function(ac, pin) * seat->pitch_rate : aim_look_rate(ac, 1, pin, NULL, dt);
    } else {   /* no aim tags: the plain rates of the on-foot fallback, per tick */
        dyaw = -yin * (seat->yaw_rate > 0.0f ? seat->yaw_rate : 0.06f);
        dpitch = pin * (seat->pitch_rate > 0.0f ? seat->pitch_rate : 0.04f);
    }
    const float ticks = dt * 30.0f;
    yaw += dyaw * look_scale * ticks - co->mouse_look[0] * MOUSE_RADIANS_PER_PIXEL * look_scale;
    float mouse_pitch = -co->mouse_look[1] * MOUSE_RADIANS_PER_PIXEL * look_scale * pitch_sign;
    /* player_control_modify_desired_angles: the seat's pitch range (rotated by the tilt of the vehicle) and the autolevel toward it, then the delta */
    float pmin = -1.4f, pmax = 1.4f, level = 0.0f;
    if (seat->pitch_min != 0.0f || seat->pitch_max != 0.0f) {
        pmin = seat->pitch_min; pmax = seat->pitch_max; level = seat->pitch_autolevel;
        if (v->up[2] > 0.2f) {
            shz_sincos_t y = shz_sincosf(yaw);
            float tilt = shz_asinf(shz_clampf(y.cos * v->up[0] + y.sin * v->up[1], -1.0f, 1.0f));   /* pi/2 - angle(look, up) */
            pmin -= tilt; pmax -= tilt; level -= tilt;
        }
        const float limit = 85.5f * 0.017453292f;
        pmin = shz_clampf(pmin, -limit, limit); pmax = shz_clampf(pmax, -limit, limit);
    }
    if (level != 0.0f) {
        float f = shz_fabsf(pitch - level) * 0.63661975f * ticks * 0.08f * shz_sqrtf(shz_vec3_magnitude_sqr(shz_vec3_init(v->vel[0], v->vel[1], v->vel[2])));
        pitch += (level - pitch) * shz_clampf(f, 0.0f, 1.0f);
    }
    pitch += dpitch * look_scale * ticks + mouse_pitch;
    pitch = pitch > pmax ? pmax : pitch < pmin ? pmin : pitch;
    set_camera();   /* fwd_axis from the new facing */
    vehicle_control_t *c = &vehicle_ctl[player_vehicle];
    memset(c, 0, sizeof(*c));
    c->throttle_i = cv.throttle < -1.0f ? -1.0f : cv.throttle > 1.0f ? 1.0f : cv.throttle;   /* the target speed in wu/tick (spec D10) */
    c->throttle_j = cv.strafe < -1.0f ? -1.0f : cv.strafe > 1.0f ? 1.0f : cv.strafe;
    memcpy(c->facing, fwd_axis, 12);
    c->flags = (cv.brake ? VEHICLE_CTL_JUMP : 0u) | (cv.crouch ? VEHICLE_CTL_CROUCH : 0u);
    /* CE fidelity G / V1 (units.c :5590): the seat's gunner aims along the facing and pulls the primary trigger with fire, the secondary with the grenade
     * button (the Xbox left trigger: the Banshee's fuel rod, the tank's machine gun). vehicle_guns_frame uses it only when this seat holds the gunner slot. */
    memcpy(vehicle_gun_player_aim, fwd_axis, 12);
    vehicle_gun_player_held = ((co->held >> ACT_FIRE) & 1u) | ((((co->held >> ACT_GRENADE) & 1u)) << 1);
    throttle_forward = throttle_left = 0.0f;
    /* the action button: exit, on the press (biped_update: the action control flag -> unit_try_and_exit_seat, refused while the unit is busy) */
    if (cv.action_pressed && !entered_now && v->seat_phase == VEHICLE_PHASE_SEATED) {
        vehicle_player_request_exit();
    }
}

/* render(): the chase camera of the seat (following_camera_update + observer_postcheck), 1 when there is one. The facing is yaw / pitch. */
static int vehicle_view_position(float pos[3]) {
    if (player_vehicle < 0) return 0;
    const vehicle_t *v = &vehicles.v[player_vehicle];
    if (!v->created || vehicle_player_seat(v) != player_seat || v->type >= VEHICLE_TYPES_MAX) return 0;
    vehicle_cam_t vc;
    vehicle_world_t world = { vehicle_trace, NULL };
    vehicle_camera(&vehicle_defs, v, player_seat, &vehicle_cam_marker[v->type][player_seat], yaw, pitch, &world, &vc);
    memcpy(pos, vc.position, 12);
    return 1;
}

/* The camera of this frame (vehicles spec D10, chasecam.h): the chase view while seated, the ease back to the first person view for a second after the exit,
 * nothing otherwise. following_camera_update's command (vehicle_camera_command) or the first person command (the eye) goes through the observer's
 * quintic recurrence; observer_postcheck (vehicle_camera_place) puts the camera behind the smoothed focus. Real seconds, 0 while the modal pause holds. */
static void chase_camera_frame(float dt) {
    chase_view_on = chase_view_seated = 0;
    if (!campaign_mode || cinema_mode || gameplay.player.dead || (scam.on && scam.have) || dead_view_on) {
        chasecam_reset(&chase_cam);   /* a scripted or dead camera owns the picture: the observer is cut, as OpenCE's scripted camera resets it */
        return;
    }
    chasecam_cmd_t cmd;
    int seated = 0, crouched = 0;
    if (player_vehicle >= 0) {
        const vehicle_t *v = &vehicles.v[player_vehicle];
        if (v->created && vehicle_player_seat(v) == player_seat && v->type < VEHICLE_TYPES_MAX && player_seat < VEHICLE_MAX_SEATS) {
            vehicle_camera_command(&vehicle_defs, v, player_seat, &vehicle_cam_marker[v->type][player_seat], pitch, &cmd);
            crouched = (vehicle_ctl[player_vehicle].flags & (VEHICLE_CTL_CROUCH | VEHICLE_CTL_JUMP)) != 0;   /* crouch modifier or jump */
            seated = 1;
        }
    }
    if (!seated) {
        memset(&cmd, 0, sizeof cmd);   /* first_person_camera_for_unit_and_vector: the eye, offset 0, depth 0 */
        memcpy(cmd.focus, cam, 12);
        chasecam_foot(&chase_cam, cam);
    }
    chasecam_cmd_t out;
    if (!chasecam_update(&chase_cam, dt, seated, crouched, &cmd, &out)) return;
    vehicle_world_t world = { vehicle_trace, NULL };
    vehicle_cam_t vc;
    vehicle_camera_place(out.focus, out.offset, out.distance, yaw, pitch, &world, &vc);
    memcpy(chase_view_pos, vc.position, 12);
    chase_view_on = 1;
    chase_view_seated = seated;
}

/* ---- script ops on vehicles (vehicles spec P-B5, docs/VEHICLES.md "Scripts") ----
 * OpenCE: hs/hs.c evaluates unit_scripting_enter_vehicle / unit_scripting_exit_vehicle / unit_set_enterable_by_player / hs_object_teleport on the object the name
 * resolves to, and does nothing when there is none (object index NONE). The campaign package names a vehicle by its scenario object name; the level maps it to the
 * placement (dcvh_placement_t.name_index) and the live table slot. A vehicle that does not exist (not created yet, destroyed, or placed in the other BSP) answers every
 * predicate with false and swallows every op, as OpenCE does for NONE. */
#define VEHICLE_EXIT_LIFT 3.0f   /* wu: retry height of the drop trace when the exit spot is inside the floor */
#define VEHICLE_ACTOR_SEAT_DROP 0.35f   /* a seated actor's feet hang this far under the seat marker (the same 0.35 wu the player's body centre sits over the sole, HYPOTHESIS) */
static int vehicle_slot_of_name(uint32_t name) {
    if (!vehicle_ready) return -1;
    for (unsigned pi = 0; pi < vehicle_defs.placement_count; pi++)
        if (vehicle_defs.placements[pi].name_index == (int)name) return vehicle_find_placement(&vehicles, (int)pi);
    return -1;
}

/* campaign.vehicle_query: CAMP_P_VEH_SEAT_TEST and CAMP_P_VEH_IN_VOLUME */
static int vehicle_campaign_query(void *user, uint32_t kind, uint32_t name, uint32_t code, float point[3]) {
    (void)user;
    int vi = vehicle_slot_of_name(name);
    if (vi < 0) return 0;
    if (kind == CAMP_VQ_SEAT_TEST) return vehicle_test_seat_list_players(&vehicle_defs, &vehicles.v[vi], code & 0xffffu);
    if (kind == CAMP_VQ_REC_TIME) return vehicle_recording_time(&vehicles, &vehicle_defs, vi);   /* recorded_animation_time */
    if (kind == CAMP_VQ_GOING) return vehicle_board_count(&vehicles, vi);   /* ai_scripting_going_to_vehicle (ai_script.c :2078): the units whose action is the vehicle action toward it */
    vehicle_bounding_centre(&vehicle_defs, &vehicles.v[vi], point);   /* scenario_trigger_volume_test_object: the object's bounding_sphere_center */
    return 1;
}

/* game_safe_to_save's vehicle rule (vehicles.c vehicle_moving_near_any_player) for the one player: only a player with no parent object counts. */
static int vehicle_moving_near_player(void) {
    if (!vehicle_ready || player_vehicle >= 0) return 0;
    float centre[3];
    vehicle_body_centre(centre);
    return vehicle_moving_near(&vehicles, &vehicle_defs, centre);
}

/* the nth (1 based) living unit of an ai reference, as the actor slot, -1 none */
static int vehicle_script_actor(uint32_t ref, unsigned n) {
    unsigned seen = 0;
    for (int k = 0; k < GP_MAX_ACTORS; k++) {
        const gameplay_actor_t *a = &gameplay.actors[k];
        if (!a->occupied || a->state == GP_DEAD || a->id >= campaign.spawn_count || !campaign_spawn_matches(&campaign.spawns[a->id], ref)) continue;
        if (++seen == (n ? n : 1u)) return k;
    }
    return -1;
}

/* where a unit leaves the seat (the feet sphere centre), without the exit clip's hint: an actor has no baked exit clip */
static int vehicle_seat_exit_spot(int vi, int seat, float feet[3]) {
    const vehicle_t *v = &vehicles.v[vi];
    if (!v->created || v->type >= VEHICLE_TYPES_MAX || seat < 0 || seat >= VEHICLE_MAX_SEATS) return 0;
    const vehicle_marker_t *mk = &vehicle_seat_marker[v->type][seat];
    float seat_w[3];
    vehicle_model_to_world(&vehicle_defs, v, mk->ok ? mk->pos : (const float[3]){ 0, 0, 0 }, seat_w);
    vehicle_body_t body = { vehicle_exit_fit, seat_w, COLL_RADIUS };
    if (vehicle_exit_position(&vehicle_defs, v, seat, mk, NULL, &body, feet)) return 1;
    memcpy(feet, seat_w, 12);
    return 1;
}

/* The unit stands at the seat's exit spot (units.c unit_exit_seat_end). `drop` (P-C3, a hovering dropship): it lands on the floor below the spot, up to 40 wu down, at
 * once: the port has no exit clip for the marines and covenant and no gravity for actors (actor_move snaps 0.4 wu), so a unit left in the air would stay in it. */
static void vehicle_actor_place_at_seat(int vi, int seat, gameplay_actor_t *a, int drop) {
    float feet[3];
    if (!vehicle_seat_exit_spot(vi, seat, feet)) return;
    if (drop && !coll_ground(feet, 40.0f)) {   /* a sphere that starts inside solid reports a miss (collision.c): the hover pose can leave the spot under the floor, so start higher */
        feet[2] += VEHICLE_EXIT_LIFT;
        if (!coll_ground(feet, 40.0f + VEHICLE_EXIT_LIFT)) feet[2] -= VEHICLE_EXIT_LIFT;
    }
    a->pos[0] = feet[0]; a->pos[1] = feet[1]; a->pos[2] = feet[2] - COLL_RADIUS;
}

/* unit_exit_seat_end for an actor: the seat is free, the unit stands beside the vehicle and the AI has it again */
static void vehicle_actor_leave(int slot) {
    gameplay_actor_t *a = &gameplay.actors[slot];
    for (int vi = 0; vi < VEHICLE_MAX; vi++) {
        int seat = vehicle_actor_seat(&vehicles.v[vi], slot);
        if (seat < 0) continue;
        vehicle_actor_place_at_seat(vi, seat, a, 0);
        vehicle_exit_actor(&vehicles, vi, seat);
        break;
    }
    a->ai_flags &= (uint16_t)~GP_AI_SEATED;
}

/* P-C3: the actor slot of a squad unit that holds a reserved seat, for vehicle_ride_bind: its slot while resident, -1 while it is not (populate_actors keeps it so), -2 once it is gone */
static int vehicle_ride_slot(void *user, unsigned spawn) {
    (void)user;
    if (spawn >= campaign.spawn_count || !campaign_spawn_alive(&campaign, spawn)) return -2;
    for (int k = 0; k < GP_MAX_ACTORS; k++) {
        const gameplay_actor_t *a = &gameplay.actors[k];
        if (a->occupied && a->id == spawn) return a->state == GP_DEAD ? -2 : k;
    }
    return -1;
}

/* P-C4: the command list of a Banshee's pilot ended with `die` (action_obey die -> unit_kill): the actor in the pilot seat dies for real (the combat world carries the death to the
 * corpse and the weapon drop); the ship is already falling (vehicle.c). The corpse stays where the pilot sat (the port has no ragdoll). */
static void vehicle_pilot_die(int vi) {
    const vehicle_t *v = &vehicles.v[vi];
    if (!v->created || v->pilot == VEH_PILOT_NONE || v->pilot_seat >= VEHICLE_MAX_SEATS || v->rider[v->pilot_seat] != 2 || !v->rider_actor[v->pilot_seat]) return;
    const int slot = v->rider_actor[v->pilot_seat] - 1;
    gameplay_actor_t *a = &gameplay.actors[slot];
    if (!a->occupied || a->state == GP_DEAD) return;
    a->flags &= (uint8_t)~GP_ACTOR_INVULNERABLE;
    gameplay_damage_actor(&gameplay, slot, 10000, &combat_world);
}

/* CE fidelity F (docs/VEHICLES.md "Banshee combat and damage"): the vehicle table in the combat world (gameplay.h gameplay_vehicle_ops_t; vehicle ids = table slots) and the
 * AI pilot's view of the level (vehicle.h vehicle_fighter_ops_t: ai.bin command lists and firing positions, the actors' targets, the sight ray). */
static int vc_ray(void *user, const float from[3], const float dir[3], float max_dist, float radius, int skip, float *dist, float normal[3]) {
    (void)user;
    return vehicle_ready ? vehicle_hull_ray(&vehicles, &vehicle_defs, from, dir, max_dist, radius, skip, dist, normal) : -1;
}
static int vc_info(void *user, int vi, gameplay_vehicle_info_t *out) {
    (void)user;
    if (!vehicle_ready || vi < 0 || vi >= VEHICLE_MAX || !vehicle_hittable(&vehicle_defs, &vehicles.v[vi])) return 0;
    const vehicle_t *v = &vehicles.v[vi];
    const dcvh_type_t *t = &vehicle_defs.types[v->type];
    const int driver = vehicle_driver_actor(v);
    memset(out, 0, sizeof(*out));
    out->max_body = t->body_vitality; out->body_mult = t->hull_body_mult; out->child_fraction = t->child_damage_fraction; out->resist_flags = t->coll_flags;
    out->material = t->hull_material; out->driven = (uint8_t)vehicle_driven(v);
    out->driver = (int16_t)(driver >= 0 && driver < GP_MAX_ACTORS && gameplay.actors[driver].occupied ? driver : -1);
    out->faction = out->driver >= 0 ? gameplay.actors[out->driver].faction : (v->driver == 0 ? GP_HUMAN : GP_NEUTRAL);   /* units.c:5553: the driver's team */
    return 1;
}
static int vc_damage(void *user, int vi, float fraction) { (void)user; return vehicle_ready ? vehicle_damage(&vehicles, &vehicle_defs, vi, fraction) : 0; }
static int vc_seat_of(void *user, int slot) { (void)user; return slot >= 0 && slot < GP_MAX_ACTORS && actor_vehicle[slot] ? actor_vehicle[slot] - 1 : -1; }
static float vc_distance(void *user, int vi, const float point[3]) { (void)user; return vehicle_ready ? vehicle_hull_distance(&vehicles, &vehicle_defs, vi, point) : -1.0f; }
static const gameplay_vehicle_ops_t vehicle_combat_ops = { vc_ray, vc_info, vc_damage, vc_seat_of, vc_distance, VEHICLE_MAX };

static int vf_atom(void *user, int list, int index, vehicle_fly_atom_t *out) {
    (void)user;
    if (list < 0 || (uint32_t)list >= ai_data.list_count || index < 0) return 0;
    const ai_list_t *l = &ai_data.lists[list];
    if ((uint32_t)index >= l->atom_count) return 0;
    const ai_atom_t *a = &ai_data.atoms[l->first_atom + (uint32_t)index];
    memset(out, 0, sizeof(*out));
    switch (a->type) {
    case AI_ATOM_GO_TO: case AI_ATOM_GO_TO_AND_FACE:
        if (a->point1 < 0 || (uint32_t)a->point1 >= l->point_count) { out->kind = VEH_ATOM_OTHER; break; }
        out->kind = VEH_ATOM_GO_TO; out->keep_moving = a->modifier == AI_GO_TO_KEEP_MOVING;
        memcpy(out->point, ai_data.points[l->first_point + (uint32_t)a->point1].pos, 12);
        break;
    case AI_ATOM_SET_RADIUS: out->kind = VEH_ATOM_SET_RADIUS; out->radius = a->p1; break;
    case AI_ATOM_DIE: out->kind = VEH_ATOM_DIE; break;
    default: out->kind = VEH_ATOM_OTHER; break;
    }
    return 1;
}
static int vf_target(void *user, int slot, float pos[3]) {
    (void)user;
    if (slot < 0 || slot >= GP_MAX_ACTORS) return -1;
    const gameplay_actor_t *a = &gameplay.actors[slot];
    if (!a->occupied || a->state == GP_DEAD || a->dormant || (a->ai_flags & GP_AI_BRAINDEAD) || ai_state.inactive) return -1;   /* no thinking: the ship gets no input */
    if (a->target == -2 || !(a->last_seen > 0.0f)) return 0;
    if (a->target == -1 && !gameplay.player.dead) { memcpy(pos, gameplay.player_pos, 12); pos[2] += 0.5f; return 1; }
    if (a->target >= 0 && a->target < GP_MAX_ACTORS && gameplay.actors[a->target].occupied && gameplay.actors[a->target].state != GP_DEAD) {
        memcpy(pos, gameplay.actors[a->target].pos, 12); pos[2] += gameplay.actors[a->target].height * 0.5f; return 1;
    }
    memcpy(pos, a->last_target, 12);
    return 1;
}
static int vf_positions(void *user, int slot, int engaged, vehicle_fly_cand_t *out, int max) {
    (void)user;
    if (slot < 0 || slot >= GP_MAX_ACTORS || !gameplay.actors[slot].occupied || gameplay.actors[slot].id >= CAMPAIGN_MAX_SPAWNS) return 0;
    const ai_unit_t *u = &ai_state.unit[gameplay.actors[slot].id];
    if (u->encounter >= ai_data.encounter_count) return 0;
    const ai_encounter_t *e = &ai_data.encounters[u->encounter];
    if (u->squad >= e->squad_count) return 0;
    const ai_squad_t *q = &ai_data.squads[e->first_squad + u->squad];
    const int defending = u->platoon < 8 && ((ai_state.encounter[u->encounter].defending >> u->platoon) & 1u);
    const uint32_t mask = q->mask[engaged ? (defending ? AI_MASK_DEFENDING : AI_MASK_ATTACKING) : (defending ? AI_MASK_DEFENDING_SEARCH : AI_MASK_ATTACKING_SEARCH)];   /* ai.c squad_mask */
    int n = 0;
    for (uint32_t i = 0; i < e->position_count && n < max; i++) {
        const ai_position_t *p = &ai_data.positions[e->first_position + i];
        if (p->group >= 32 || !((mask >> p->group) & 1u)) continue;
        memcpy(out[n].pos, p->pos, 12);
        out[n].id = (int16_t)(e->first_position + i); out[n].pad = 0;
        n++;
    }
    return n;
}
static float vf_sight(void *user, const float from[3], const float to[3]) { return world_trace_sight(user, from, to); }
static const vehicle_fighter_ops_t vehicle_fighter_glue = { vf_atom, vf_target, vf_positions, vf_sight, NULL };
static void vehicle_gun_register(void);
static void vehicle_combat_register(void) {
    gameplay_set_vehicle_ops(&vehicle_combat_ops);
    vehicle_set_fighter_ops(&vehicle_fighter_glue);
    vehicle_gun_register();   /* CE fidelity G / V1: the seated gunners */
}

/* ---- CE fidelity G / V1: the vehicle weapons (src/vehweapon.c, weapons.bin v6; docs/WEAPON_AUDIT.md "Vehicle weapons", docs/VEHICLES.md "Vehicle weapons") ----
 * OpenCE units.c :5570-5600: the vehicle takes the aiming vector and trigger of its gunner (the seated player: his facing and fire button; an AI gunner:
 * gameplay.c gunner_attack, the combat fire model with the vehicle weapon's firing variant), then its weapon fires (weapons.c). A fighter's pilot does not
 * go through the gunner path: its guns follow the AI flight (vehicle_fighter_wants_fire, phase F) with OpenCE's alignment rule (actor_combat.c:2013-2030:
 * the burst starts once weapon . aim >= 0.97). Not checkpointed (vehweapon.h). */
#define VEHICLE_GUN_ALIGNED 0.97f   /* actor_combat.c:2018 alignment_threshold beyond 1.5 wu */
static vehweapon_t vehicle_gun[VEHICLE_MAX];
static float vehicle_gun_accum;
static uint8_t vehicle_gun_pulls[VEHICLE_MAX];        /* AI gunner trigger pulls (gunner_attack) waiting for the next weapon tick */
static uint8_t vehicle_gun_has_aim[VEHICLE_MAX];
static float vehicle_gun_aim[VEHICLE_MAX][3];         /* the AI gunner's burst aim point, world */
static float vehicle_gun_error[VEHICLE_MAX];          /* its burst error, < 0 the trigger's own */

static const wpn_mount_t *vehicle_mount(const vehicle_t *v) {
    if (!v->created || v->type >= vehicle_defs.type_count) return NULL;
    return wpn_mount_for_vehi(vehicle_defs.types[v->type].vehi_tag);
}

static void vehicle_gun_frame(const vehicle_t *v, vehweapon_frame_t *f) {
    vehicle_pose_t vp;
    vehicle_node_pose(&vehicle_defs, v, &vp);
    memcpy(f->origin, vp.origin, 12);
    memcpy(f->r, vp.r, sizeof(f->r));
}

/* The actor slot that guns vehicle v through gameplay.c gunner_attack, -1 none: the unit in the gunner slot (units.c unit_update_driver_and_gunner); a
 * fighter's pilot is a rider whose guns follow its flight (below). */
static int vehicle_ai_gunner(const vehicle_t *v) {
    if (!v->created || v->gunner < 1 || v->gunner == VEHICLE_RESERVED_SLOT || v->gunner > GP_MAX_ACTORS) return -1;
    if (v->type < vehicle_defs.type_count && vehicle_defs.types[v->type].vehicle_type == 5) return -1;
    return v->gunner - 1;
}

/* the state of slot vi for its vehicle: a new vehicle in the slot (another serial) gets a fresh, loaded weapon */
static vehweapon_t *vehicle_gun_state(int vi, const wpn_mount_t *m) {
    const vehicle_t *v = &vehicles.v[vi];
    vehweapon_t *w = &vehicle_gun[vi];
    if (w->serial != v->serial || w->kind != m->weapon) {
        vehweapon_reset(w, v->serial, m->weapon, v->forward);
        vehicle_gun_pulls[vi] = 0; vehicle_gun_has_aim[vi] = 0;
    }
    return w;
}

static int vg_weapon_of(void *user, int slot, unsigned *kind, float muzzle[3]) {
    (void)user;
    if (!vehicle_ready) return 0;
    for (int vi = 0; vi < VEHICLE_MAX; vi++) {
        const vehicle_t *v = &vehicles.v[vi];
        if (vehicle_ai_gunner(v) != slot) continue;
        const wpn_mount_t *m = vehicle_mount(v);
        if (!m) return 0;
        vehweapon_frame_t f;
        vehicle_gun_frame(v, &f);
        float dir[3];
        vehweapon_muzzle(vehicle_gun_state(vi, m), m, &f, muzzle, dir);
        *kind = m->weapon;
        return 1;
    }
    return 0;
}

static void vg_fire(void *user, int slot, int pull, const float aim[3], float error) {
    (void)user;
    for (int vi = 0; vi < VEHICLE_MAX; vi++) {
        if (vehicle_ai_gunner(&vehicles.v[vi]) != slot) continue;
        if (pull && vehicle_gun_pulls[vi] < 8) vehicle_gun_pulls[vi]++;
        vehicle_gun_has_aim[vi] = aim != NULL;
        if (aim) memcpy(vehicle_gun_aim[vi], aim, 12);
        vehicle_gun_error[vi] = error;
        return;
    }
}

static const gameplay_gunner_ops_t vehicle_gunner_glue = { vg_weapon_of, vg_fire };
static void vehicle_gun_register(void) { gameplay_set_gunner_ops(&vehicle_gunner_glue); }

static void vehicle_gun_shots(const vehweapon_shot_t *s, int n, int owner, int target) {
    for (int i = 0; i < n; i++) {
        if (s[i].fire_sound != WPN_NONE) world_sound(s[i].origin, s[i].fire_sound, 200);   /* the trigger's firing effect sound, at the muzzle */
        if (s[i].projectile_def == WPN_NO_PROJECTILE) continue;
        if (s[i].hitscan) gameplay_hitscan_def(&gameplay, s[i].projectile_def, s[i].origin, s[i].dir, owner, &combat_world, NULL);
        else gameplay_fire_projectile(&gameplay, s[i].projectile_def, s[i].origin, s[i].dir, owner, target);
    }
}

/* One frame of the vehicle weapons: 30 Hz ticks (4 at most) for every armed vehicle somebody guns. */
static void vehicle_guns_frame(float dt) {
    if (!vehicle_ready || !wpn_mount_count()) { vehicle_gun_player_held = 0; return; }
    vehicle_gun_accum += dt;
    if (vehicle_gun_accum > 4.0f / 30.0f) vehicle_gun_accum = 4.0f / 30.0f;
    int ticks = 0;
    while (vehicle_gun_accum + 0.000001f >= 1.0f / 30.0f && ticks < 4) { vehicle_gun_accum -= 1.0f / 30.0f; ticks++; }
    for (int vi = 0; vi < VEHICLE_MAX && ticks; vi++) {
        const vehicle_t *v = &vehicles.v[vi];
        const wpn_mount_t *m = vehicle_mount(v);
        if (!m) continue;
        const int player = v->gunner == 0 && vehicle_player_seat(v) >= 0;
        const int ai = vehicle_ai_gunner(v);
        int pilot = -1, wants = 0, strafe = 0;
        float target[3], aim_dot = 0.0f;
        if (!player && ai < 0 && vehicle_defs.types[v->type].vehicle_type == 5 && (pilot = vehicle_driver_actor(v)) >= 0)
            wants = vehicle_fighter_wants_fire(&vehicles, &vehicle_defs, vi, target, &aim_dot), strafe = v->fly_mode == VEH_FLY_STRAFE;
        if (!player && ai < 0 && pilot < 0) continue;   /* nobody at the gun: its state holds */
        vehweapon_t *w = vehicle_gun_state(vi, m);
        vehweapon_frame_t f;
        vehicle_gun_frame(v, &f);
        for (int k = 0; k < ticks; k++) {
            unsigned held = 0;
            float desired[3], error = -1.0f;
            const float *want = NULL;
            int owner = GP_TARGET_NONE;
            if (player) {
                held = vehicle_gun_player_held; want = vehicle_gun_player_aim; owner = -1;
            } else if (ai >= 0) {
                owner = ai;
                if (vehicle_gun_has_aim[vi]) {
                    float o[3], d[3];
                    vehweapon_muzzle(w, m, &f, o, d);
                    for (int c = 0; c < 3; c++) desired[c] = vehicle_gun_aim[vi][c] - o[c];
                    want = desired;
                    float l2 = desired[0] * desired[0] + desired[1] * desired[1] + desired[2] * desired[2];
                    float along = l2 > 1.0e-8f ? (d[0] * desired[0] + d[1] * desired[1] + d[2] * desired[2]) * shz_inv_sqrtf(l2) : 0.0f;
                    if (vehicle_gun_pulls[vi] && along >= VEHICLE_GUN_ALIGNED) held = 1;   /* actor_combat.c:2013-2030: no burst before the gun is aligned */
                }
                if (vehicle_gun_pulls[vi]) vehicle_gun_pulls[vi]--;
                error = vehicle_gun_error[vi];
            } else {   /* the AI pilot of a fighter: fixed guns along the hull, fired when the target is in range and aligned */
                owner = pilot;
                if (wants && aim_dot >= VEHICLE_GUN_ALIGNED) {
                    held = 1;
                    const wpn_ai_fire_t *p = wpn_vehicle_ai_fire(m->weapon);
                    if (strafe && p && p->special_fire_mode == WPN_SPECIAL_SECONDARY_TRIGGER) held |= 2;   /* actor_combat.c:334 the strafing special fire: the fuel rod */
                }
            }
            vehweapon_aim(w, m, &f, want);
            vehweapon_shot_t shots[VEHWEAPON_MAX_SHOTS];
            int n = vehweapon_tick(w, m, &f, held, error, shots, VEHWEAPON_MAX_SHOTS);
            vehicle_gun_shots(shots, n, owner, GP_TARGET_NONE);
        }
    }
    vehicle_gun_player_held = 0;
}

/* CE fidelity G / V2 run-over (vehicle.c vehicle_runover; physics.c :1059-1195 physics_compute_biped_collision): a moving simulated vehicle (not at rest) that
 * touches a biped pushes it (biped_accelerate, the pill moved 2x the push) and, unless it is slow or the biped left it less than 90 ticks ago, deals matg
 * `vehicle collision damage` (1000 on every map: weapons.bin v6 wpn_vehicle_collision). Bipeds: the living, unseated actors (an AI biped's pill is a sphere,
 * bipeds.c biped_get_physics_pill: height 0) and the player on foot (standing pill). DREAMCAST ADAPTATIONS: once a frame after the vehicle ticks (OpenCE: every
 * physics tick), the hull is the coll's pathfinding spheres (vehicle_runover), the actor is moved by its mover (collision_fix_pill), the player is not pushed
 * (his walk owns his position) but takes the damage; the 90 tick grace is the player's alone (the actors' last vehicle is not tracked); `vehicle killed unit
 * damage` (zero in the data) is not applied back to the vehicle. */
static void vehicle_runover_frame(void) {
    float amount[3];
    if (!vehicle_ready || !wpn_vehicle_collision(amount)) return;
    const float damage = 0.5f * (amount[1] + amount[2]);   /* damage.c:1471 with scale 1: random(lo, hi); the data has lo == hi */
    for (int vi = 0; vi < VEHICLE_MAX; vi++) {
        const vehicle_t *v = &vehicles.v[vi];
        if (!v->created || v->at_rest || v->parent || v->type >= vehicle_defs.type_count || !vehicle_type_simulated(&vehicle_defs.types[v->type])) continue;
        for (int slot = 0; slot < GP_MAX_ACTORS; slot++) {
            gameplay_actor_t *a = &gameplay.actors[slot];
            if (!a->occupied || a->state == GP_DEAD || (a->ai_flags & GP_AI_SEATED)) continue;
            const float base[3] = { a->pos[0], a->pos[1], a->pos[2] + a->radius };
            vehicle_runover_t r;
            if (!vehicle_runover(&vehicles, &vehicle_defs, vi, base, 0.0f, a->radius, a->vel, &r)) continue;
            actor_move_slot(NULL, slot, a->pos, r.move);
            if (r.damage) gameplay_damage_actor(&gameplay, slot, damage, &combat_world);
        }
        if (player_vehicle < 0 && !gameplay.player.dead && campaign_mode) {
            const float width = GP_PLAYER_RADIUS, height = 2.0f * COLL_RADIUS + (gameplay.player.crouched ? COLL_CROUCH_HEAD : COLL_HEAD) - 2.0f * GP_PLAYER_RADIUS;
            const float base[3] = { gameplay.player_pos[0], gameplay.player_pos[1], gameplay.player_pos[2] + width };
            vehicle_runover_t r;
            if (!vehicle_runover(&vehicles, &vehicle_defs, vi, base, height > 0.0f ? height : 0.0f, width, gameplay.player_vel, &r)) continue;
            const int grace = vehicles.last_exit_vehicle == vi && vehicles.tick <= vehicles.last_exit_tick + VEHICLE_RUNOVER_GRACE;
            if (r.damage && !grace) gameplay_damage_player(&gameplay, damage, &combat_world);
        }
    }
}

/* After the vehicles ran: every seated actor is held at its seat marker (the vehicle's pose, units.c object_attach_to_marker); one whose vehicle went away, or who
 * died or was erased, is let go. The seated unit stands in its idle pose: the port has no seat clips for the marines (phase C bakes them). */
/* object_delete of a vehicle deletes the units seated in it (objects.c object_delete_recursive): the marines that rode a Pelican away are gone, not left standing where it flew. The
 * unit is erased like an ai_erase of one unit (no death, no body, no weapon drop) and its slot is freed. */
static void vehicle_lost_riders(void) {
    vehicle_lost_t lost;
    while (vehicle_pop_lost(&vehicles, &lost)) {
        int id = lost.spawn ? (int)lost.spawn - 1 : -1;
        if (id < 0 && lost.slot > 0 && lost.slot <= GP_MAX_ACTORS && gameplay.actors[lost.slot - 1].occupied) id = (int)gameplay.actors[lost.slot - 1].id;
        if (id < 0 || (uint32_t)id >= campaign.spawn_count) continue;
        campaign_erase_spawn(&campaign, (uint32_t)id);
        gameplay_forget_actor(&gameplay, (uint32_t)id);
        ai_set_boarding(&ai_state, (uint32_t)id, 0);
    }
}

static void vehicle_riders_frame(void) {
    memset(actor_vehicle, 0, sizeof(actor_vehicle));   /* rebuilt below: the vehicle each seated AI rider is in (OBJECT DISTANCE: the crew follows its vehicle's reach) */
    vehicle_lost_riders();
    for (int k; (k = vehicle_pop_pilot_kill(&vehicles)) >= 0;) vehicle_pilot_die(k);   /* P-C4: a flight that ended with `die` */
    vehicle_ride_bind(&vehicles, vehicle_ride_slot, NULL);   /* P-C3: the reserved dropship seats find their actors (or lose a dead unit) */
    for (int vi = 0; vi < VEHICLE_MAX; vi++)
        for (int s = 0; s < VEHICLE_MAX_SEATS; s++) {
            const vehicle_t *v = &vehicles.v[vi];
            if (v->created && v->rider[s] == 2 && v->rider_spawn[s] && v->rider_actor[s]) gameplay.actors[v->rider_actor[s] - 1].ai_flags |= GP_AI_SEATED;
        }
    for (int slot = 0; slot < GP_MAX_ACTORS; slot++) {
        gameplay_actor_t *a = &gameplay.actors[slot];
        if (!(a->ai_flags & GP_AI_SEATED)) continue;
        int vi = -1, seat = -1;
        for (int i = 0; i < VEHICLE_MAX && seat < 0; i++) if ((seat = vehicle_actor_seat(&vehicles.v[i], slot)) >= 0) vi = i;
        if (seat < 0 || !a->occupied || a->state == GP_DEAD) {
            if (seat >= 0) vehicle_exit_actor(&vehicles, vi, seat);
            a->ai_flags &= (uint16_t)~GP_AI_SEATED;
            continue;
        }
        const vehicle_t *v = &vehicles.v[vi];
        actor_vehicle[slot] = (uint8_t)(vi + 1);
        if (v->type >= VEHICLE_TYPES_MAX) continue;
        const vehicle_marker_t *mk = &vehicle_seat_marker[v->type][seat];
        float seat_w[3];
        vehicle_model_to_world(&vehicle_defs, v, mk->ok ? mk->pos : (const float[3]){ 0, 0, 0 }, seat_w);
        a->pos[0] = seat_w[0]; a->pos[1] = seat_w[1]; a->pos[2] = seat_w[2] - VEHICLE_ACTOR_SEAT_DROP;
        a->yaw = shz_atan2f(v->forward[1], v->forward[0]);
    }
}

/* the press of the action button on a seated player (biped_update -> unit_try_and_exit_seat), or the script's unit_exit_vehicle (player0): the exit clip starts */
static void vehicle_player_request_exit(void) {
    if (player_vehicle < 0) return;
    const vehicle_t *v = &vehicles.v[player_vehicle];
    int clip = player_seat < VEHICLE_SEATS_DRAWN && vehicle_seat_draw[v->type][player_seat].ok ? vehicle_seat_draw[v->type][player_seat].exit : -1;
    vehicle_exit_request(&vehicles, player_vehicle, vehicle_clip_ticks(clip));
}

/* CAMP_VEHICLE (src/campaign.h): aux = op | name << 8 */
static void vehicle_script_event(const campaign_event_t *e) {
    if (!vehicle_ready) return;
    const unsigned op = e->aux & 255u, name = e->aux >> 8;
    vehicles_reconcile();   /* an object_create acked a moment ago in the same budget: the vehicle exists now, not at the next frame */
    int vi = name == CAMP_VEH_ANY ? -1 : vehicle_slot_of_name(name);
    if (op == CAMP_VEH_ENTERABLE) { vehicle_set_enterable(&vehicles, vi, e->arg != 0); return; }
    if (op == CAMP_VEH_CAMERA) { script_camera_set_relative(e->arg, name); return; }   /* camera_set_relative (P-C5) */
    if (op == CAMP_VEH_FIRST_PERSON) { script_camera_set_first_person(name, e->arg); return; }   /* camera_set_first_person of a unit seated in an invisible seat (A2) */
    if (op == CAMP_VEH_AIM) { script_camera_aim_recording(name, e->arg); return; }               /* recording_play of that unit: its aim (A2) */
    if (op == CAMP_VEH_DOOR) { vehicle_door(&vehicles, vi, e->arg != 0); return; }   /* unit_open / unit_close (work item F): the door clip of the ship starts */
    if (op == CAMP_VEH_COLLIDEABLE) { vehicle_set_collideable(&vehicles, vi, e->arg != 0); return; }   /* object_set_collideable (work item F) */
    if (op == CAMP_VEH_TELEPORT) {
        if (vi < 0 || e->arg >= campaign.point_count) return;
        const campaign_point_t *flag = &campaign.points[e->arg];
        vehicle_teleport(&vehicles, vi, flag->pos, flag->yaw, flag->pitch);   /* a seated player rides along: vehicle_player_frame follows the seat */
        return;
    }
    if (op == CAMP_VEH_FREE_RIDERS) {   /* ai_scripting_free_units over vehicle_riders: the actors seated in it leave AI control (the player is no actor) */
        if (vi < 0 || !ai_data.storage) return;
        const vehicle_t *v = &vehicles.v[vi];
        for (int s = 0; s < VEHICLE_MAX_SEATS; s++) {
            if (v->rider[s] != 2 || v->rider_actor[s] == 0) continue;
            const gameplay_actor_t *a = &gameplay.actors[v->rider_actor[s] - 1];
            if (a->occupied && a->id < CAMPAIGN_MAX_SPAWNS) ai_state.unit[a->id].flags |= AI_U_FREE;
        }
        return;
    }
    if (op == CAMP_VEH_HOVER) { vehicle_set_hover(&vehicles, vi, e->arg != 0); return; }   /* hs vehicle_hover */
    if (op == CAMP_VEH_GO_TO) {   /* ai_scripting_go_to_vehicle(_override) (ai_script.c :2903 / :2930 -> :4500): the units of the reference walk to the free seats of the mask */
        if (vi < 0 || !ai_data.storage) return;
        vehicle_board_cand_t cands[64];
        int n = 0;
        const vehicle_t *vv = &vehicles.v[vi];
        for (int k = 0; k < GP_MAX_ACTORS && n < 64; k++) {   /* ai_index_actor_iterator: the living actors of the reference; only resident units are in the port (a unit far from the player is not made, docs/VEHICLES.md) */
            const gameplay_actor_t *a = &gameplay.actors[k];
            if (!a->occupied || a->state == GP_DEAD || a->id >= campaign.spawn_count || a->id >= CAMPAIGN_MAX_SPAWNS || !campaign_spawn_alive(&campaign, a->id) ||
                !ai_member(&ai_state, a->id, e->arg) || (a->ai_flags & GP_AI_SEATED)) continue;
            const float dx = vv->com[0] - a->pos[0], dy = vv->com[1] - a->pos[1], dz = vv->com[2] - a->pos[2];
            cands[n].spawn = (uint16_t)a->id; cands[n].dist2 = dy * dy + (dx * dx + dz * dz); n++;   /* the same sum order as :4546 */
        }
        vehicle_board_order(&vehicles, &vehicle_defs, vi, (unsigned)e->value & 0xffffu, cands, n, ((unsigned)e->value & 0x10000u) != 0);
        for (int k = 0; k < n; k++) if (vehicle_board_find(&vehicles, cands[k].spawn) >= 0) ai_set_boarding(&ai_state, cands[k].spawn, 1);
        return;
    }
    if (op == CAMP_VEH_LOAD_SQUAD) {   /* vehicle_scripting_load_magic of an ai_actors list: the living, placed units of the reference take the free seats of the mask, at once */
        if (vi < 0) return;
        uint16_t list[64];
        int n = 0;
        for (uint32_t i = 0; i < campaign.spawn_count && n < 64; i++) {
            const campaign_spawn_t *s = &campaign.spawns[i];
            if (s->bsp == (unsigned)loading_bsp && campaign_spawn_matches(s, e->arg) && campaign_spawn_alive(&campaign, s->id)) list[n++] = (uint16_t)s->id;
        }
        vehicle_ride_load(&vehicles, &vehicle_defs, vi, (unsigned)e->value, list, n);   /* the units are bound to the seats by vehicle_riders_frame once resident */
        {   /* Dreamcast adaptation (no gravity for actors, vehicle.h vehicle_ride_overflow): a unit the flying carrier has no seat for starts in the air of the ship's start. In OpenCE it falls to
             * the ground and fights; the port's actor_move snaps 0.4 wu, so it would hang there alive for ai_living_count, out of the player's reach, and mission_first waits on
             * `(> 3 (ai_living_count first_wave))` with no timeout. It is erased like the units of a deleted ship (no death, no body). Remaining difference: that unit is not in the
             * fight. a30 loses none of wave 2 since OPENCE_ZERO_COUNT; 3 of the 12 ships still carry one unit more than their 8 seats. */
            uint16_t left[64];
            const int left_count = vehicle_ride_overflow(&vehicles, &vehicle_defs, vi, list, n, left, 64);
            for (int k = 0; k < left_count; k++) {
                campaign_erase_spawn(&campaign, left[k]);
                gameplay_forget_actor(&gameplay, left[k]);
                ai_set_boarding(&ai_state, left[k], 0);
            }
        }
        return;
    }
    if (op == CAMP_VEH_UNLOAD) {   /* vehicle_scripting_unload: the riders of those seats leave (unit_try_and_exit_seat -> unit_exit_seat_end) */
        if (vi < 0) return;
        vehicle_unloaded_t out[VEHICLE_MAX_SEATS];
        int n = vehicle_ride_unload(&vehicles, vi, (unsigned)e->value, out, VEHICLE_MAX_SEATS);
        for (int k = 0; k < n && k < VEHICLE_MAX_SEATS; k++) {
            int slot = out[k].slot;
            if (slot < 0 && out[k].spawn >= 0) slot = vehicle_ride_slot(NULL, (unsigned)out[k].spawn);   /* not bound yet: the unit is resident if populate_actors ran */
            if (slot < 0 || !gameplay.actors[slot].occupied) continue;   /* a unit that is not resident simply stands at its start */
            vehicle_actor_place_at_seat(vi, out[k].seat, &gameplay.actors[slot], 1);
            gameplay.actors[slot].ai_flags &= (uint16_t)~GP_AI_SEATED;
        }
        return;
    }
    if (op == CAMP_VEH_RECORDING) {   /* recording_play_and_hover / _and_delete: the baked path of (this object, recording) starts now */
        if (vi >= 0 && !vehicle_record_play(&vehicles, &vehicle_defs, vi, (int)e->arg, (int)e->value)) printf("Vehicle: no baked path for recording %u of object %u\n", (unsigned)e->arg, (unsigned)name);
        return;
    }
    if (op == CAMP_VEH_CARGO) {   /* unit_scripting_enter_vehicle of a VEHICLE: aux names the carrier, arg the cargo */
        int cargo = vehicle_slot_of_name(e->arg);
        if (vi >= 0 && cargo >= 0 && vehicle_cargo_load(&vehicles, &vehicle_defs, vi, cargo, (unsigned)e->value & 0xffffu) < 0)
            printf("Vehicle: cargo %u did not board object %u\n", (unsigned)e->arg, (unsigned)name);
        return;
    }
    if (op == CAMP_VEH_LOAD_MAGIC) {   /* units.c vehicle_scripting_load_magic of the player: a free seat of that label takes him at once; the seat he already holds is not free, so nothing moves */
        if (vi < 0 || gameplay.player.dead) return;
        int seat = vehicle_script_seat(&vehicle_defs, &vehicles.v[vi], (unsigned)e->value & 0xffffu, 1);
        if (seat < 0) return;
        if (player_vehicle >= 0) vehicle_player_leave();
        vehicle_enter_instant = 1;
        vehicle_player_enter(vi, seat);
        vehicle_enter_instant = 0;
        return;
    }
    const unsigned count = (unsigned)e->value >> 16, hash = (unsigned)e->value & 0xffffu;
    if (op == CAMP_VEH_ENTER) {   /* unit_scripting_enter_vehicle: a dead unit does not board; a seated one gets out first (unit_exit_seat_end) and boards if still free */
        if (vi < 0) return;
        if (e->arg == CAMP_VEH_UNIT_PLAYER) {
            if (gameplay.player.dead) return;
            if (player_vehicle >= 0) vehicle_player_leave();
            int seat = vehicle_script_seat(&vehicle_defs, &vehicles.v[vi], hash, 1);
            if (seat >= 0) vehicle_player_enter(vi, seat);
        } else if ((e->arg >> 16) == (CAMP_AI_NAMED >> 16)) {   /* a named biped (work item E, a30 gunner): its seat is reserved by spawn at once, the unit is bound to it once it is resident */
            const int id = campaign_named_spawn(&campaign, e->arg & 0xffffu);
            if (id < 0 || !campaign_spawn_alive(&campaign, (uint32_t)id)) return;   /* a unit that is not made, or dead, does not board */
            vehicle_ride_reserve(&vehicles, &vehicle_defs, vi, hash, (unsigned)id);
        } else {
            int slot = vehicle_script_actor(e->arg, count);
            if (slot < 0) return;
            if (gameplay.actors[slot].ai_flags & GP_AI_SEATED) vehicle_actor_leave(slot);
            int seat = vehicle_script_seat(&vehicle_defs, &vehicles.v[vi], hash, 0);
            if (seat >= 0 && vehicle_enter_actor(&vehicles, &vehicle_defs, vi, seat, slot)) gameplay.actors[slot].ai_flags |= GP_AI_SEATED;
        }
        return;
    }
    if (op == CAMP_VEH_EXIT) {   /* unit_scripting_exit_vehicle: only a unit that has a parent AND a seat does anything (unit_try_and_exit_seat) */
        if (e->arg == CAMP_VEH_UNIT_PLAYER) vehicle_player_request_exit();
        else if (e->arg == CAMP_VEH_UNIT_SELF) {
            if (vi >= 0) vehicle_cargo_unload(&vehicles, vi);   /* a vehicle in a carrier's cargo seat: unit_exit_seat_end (P-C2) */
        } else {
            int slot = vehicle_script_actor(e->arg, count);
            if (slot >= 0 && (gameplay.actors[slot].ai_flags & GP_AI_SEATED)) vehicle_actor_leave(slot);
        }
    }
}

static void campaign_voice_poll(void) {
    PROFILE_JOB(FP_AUDIO, dialogue_poll());
    uint32_t music_done=dialogue_music_take_finished();   /* a "not a loop" looping sound played out: checkpoints and zone changes must not start it again */
    if(music_done!=0xFFFFFFFFu && music_done==campaign_music) { campaign_music=CAMPAIGN_NONE;campaign_music_alt=0; }
    if(voice_read==voice_write) return;
    if(voice_started && !dialogue_busy()) { voice_read++;voice_started=0; }
    if(voice_read!=voice_write && !voice_started && !dialogue_busy()) {
        unsigned slot=voice_read%32;
        if(!dialogue_duration_ms(voice_queue[slot].tag)) {
            sfx_play(voice_queue[slot].tag,voice_queue[slot].volume,128);voice_read++;
        } else if(dialogue_play(voice_queue[slot].tag,voice_queue[slot].volume)<0) voice_read++;
        else voice_started=1;
    }
}

/* The AI units' speech (src/aivox.c): runs the 30 Hz ticks gameplay did since the last frame. While a scripted line plays (the stream
 * voice or a queued line: sound_scripted_dialog_is_playing) the units' sighted and chatter speech is dropped, pain and death are not. */
static float voice_trace(void *user,const float from[3],const float to[3]) { return world_trace(user,from,to,0.0f); }
static void voice_frame(void) {
    if(!aivox.loaded) return;
    aivox_set_scripted(&aivox,voice_started || voice_read!=voice_write || dialogue_busy());
    aivox_listener_t ears;
    memcpy(ears.eye,cam,12);memcpy(ears.right,right_axis,12);memcpy(ears.forward,fwd_axis,12);
    aivox_world_t world={voice_trace,NULL};
    aivox_update(&aivox,gameplay.tick,&gameplay,&ears,&world);
}

/* Where every spawn's unit is, for the script predicates over ai_actors (CAMP_P_ACTORS_VOLUME): a unit that is not resident is where
 * it last was (its persistent record) or where it starts. Then the campaign runs. */
static float campaign_spawn_pos[CAMPAIGN_MAX_SPAWNS][3];
static void campaign_step(float dt,const float player[3]) {
    for(uint32_t i=0;i<campaign.spawn_count && i<CAMPAIGN_MAX_SPAWNS;i++) campaign_spawn_start_pos(&campaign,i,campaign_spawn_pos[i]);
    for(unsigned k=0;k<gameplay.persistent_count;k++)
        if(gameplay.persistent[k].id<campaign.spawn_count) memcpy(campaign_spawn_pos[gameplay.persistent[k].id],gameplay.persistent[k].pos,12);
    for(int k=0;k<GP_MAX_ACTORS;k++)
        if(gameplay.actors[k].occupied && gameplay.actors[k].id<campaign.spawn_count) memcpy(campaign_spawn_pos[gameplay.actors[k].id],gameplay.actors[k].pos,12);
    campaign.spawn_pos=(const float (*)[3])campaign_spawn_pos;
    memcpy(campaign.view_eye,cam,12); memcpy(campaign.view_dir,fwd_axis,12);
    campaign.player_grenades=(float)(gameplay.player.grenades+gameplay.player.plasma_grenades);
    campaign.player_shield=gameplay.player.shield*0.01f;   /* gameplay.c shield is 0..100 */
    /* players.c:815 player_died sets unit_index NONE and hs_players (hs_library_external.c:184-203) lists only players with a unit: a dead
     * player is inside no volume and sees nothing, so the frozen death eye (cam) must not trip a switch volume or a script volume test. */
    campaign.player_absent=gameplay.player.dead;
    campaign.look_inverted=look_inverted_now;campaign.joystick_normal=joystick_normal_now;
    campaign.busy=gameplay_enemies_endanger_player(&gameplay) || gameplay_danger_near_player(&gameplay);   /* !game_all_quiet (game.c:518) */
    /* game_safe_to_save (game.c:533) is the test autosave_frame applies to a checkpoint request: nothing endangers the player or flies, nothing is dying,
     * the player is on the ground and alive, and no vehicle moves near an on-foot player (P-B5). Not in the port yet: dangerous items and effects near the player (no data).
     * game_safe_to_speak (game.c:590): a projectile near the player, or the player dead. */
    campaign.unsafe_save=campaign.busy || !player_grounded || gameplay.player.dead || vehicle_moving_near_player();
    campaign.vehicle_query=vehicle_campaign_query;campaign.vehicle_user=NULL;   /* CAMP_P_VEH_SEAT_TEST, CAMP_P_VEH_IN_VOLUME (P-B5) */
    campaign.unsafe_speak=gameplay_projectiles_near_player(&gameplay) || gameplay.player.dead;
    campaign.game_ticks=gameplay.tick;   /* game_time */
    /* unit_has_weapon_readied (unit_scripting_commands.c:274) and units.c:2432 unit_solo_player_integrated_night_vision_is_active: a zoomed unit whose current weapon has the
     * integrated night vision flag (_weapon_enables_unit_integrated_night_vision_bit, the sniper rifle alone in the campaign); the port's zoom_level >= 0 is current_zoom_level != NONE */
    campaign.player_weapon=(campaign_armed && !gameplay.player.dead) ? (int)weapon.kind+1 : 0;
    campaign.night_vision=campaign.player_weapon && zoom_level>=0 && weapon.kind==WPN_SNIPER;
    campaign.camera_ticks=scam.timer>0.0f ? scam.timer*30.0f : 0.0f;   /* camera_time: the scripted camera transition's ticks left (script_camera_set / script_camera_update) */
    for(uint32_t k=0;k<campaign.group_count && k<CAMPAIGN_MAX_GROUPS && k<devices.group_count;k++) campaign.group_value[k]=devices_group_get(&devices,k);   /* device_group_get */
    campaign_update(&campaign,dt,player);
}

/* units_set_current_vitality on an actor (unit_scripting_commands.c:93): the absolute value over the UNSCALED maximum (the variant's
 * vitality, damage.c:414), capped at 1, as a fraction of the object; gameplay.c keeps health as an absolute amount of the SCALED
 * maximum (variant x enemy/friend row, damage.c:449), so the result is min(value, unscaled) x row. An actor whose variant the bin
 * does not list keeps the plain value. */
static float scripted_actor_health(const campaign_spawn_t *s,float value) {
    int index=weapon_defs_loaded() ? gameplay_variant_index(s->variant_tag) : -1;
    const wpn_ai_fire_t *f=index>=0 ? wpn_ai_fire_at((unsigned)index) : NULL;
    if(!f) return value;
    float body=f->body_vitality;
    const wpn_body_t *b=wpn_body_at(f->body);
    if(!(body>0.0f) && !(f->shield_vitality>0.0f) && b) body=b->max_body;   /* gameplay_set_actor_variant: the collision model's maximum */
    if(!(body>0.0f)) return 0.0f;
    int enemy=faction_hostile_to_player(s->faction);   /* game_difficulty_get_team_value (game_globals.c:203): the enemy rows unless the team is not an enemy of the player; gameplay.c hostile(faction, GP_HUMAN) */
    return (value<body ? value : body)*wpn_difficulty_team(WPN_DIFF_ENEMY_VITALITY,(int)gameplay.difficulty,enemy);
}

/* CAMP_ACTOR on the actors that exist now (live slots and persistent records); a unit not created yet picks the flags and health up
 * in populate_actors. units_set_current_vitality sets the body health to the absolute value and the shield to zero. */
static void apply_actor_op(const campaign_event_t *e) {
    for(int i=0;i<GP_MAX_ACTORS;i++) {
        gameplay_actor_t *a=&gameplay.actors[i];
        if(!a->occupied || a->id>=campaign.spawn_count || !campaign_spawn_matches(&campaign.spawns[a->id],e->arg)) continue;
        a->flags=(campaign.state.spawn_flags[a->id]&CAMPAIGN_SPAWN_F_INVULNERABLE) ? GP_ACTOR_INVULNERABLE : 0;
        if(e->aux==CAMP_ACTOR_HEALTH && a->state!=GP_DEAD) { a->health=scripted_actor_health(&campaign.spawns[a->id],e->value); a->shield=0; campaign.state.spawn_flags[a->id]&=(uint8_t)~CAMPAIGN_SPAWN_F_HEALTH; }
    }
    if(e->aux!=CAMP_ACTOR_HEALTH) return;
    for(unsigned k=0;k<gameplay.persistent_count;k++) {
        gameplay_persistent_t *p=&gameplay.persistent[k];
        if(p->id>=campaign.spawn_count || p->dead || !campaign_spawn_matches(&campaign.spawns[p->id],e->arg)) continue;
        p->health=scripted_actor_health(&campaign.spawns[p->id],e->value); p->shield=0; campaign.state.spawn_flags[p->id]&=(uint8_t)~CAMPAIGN_SPAWN_F_HEALTH;
    }
}

/* hs effect_new at a cutscene flag (hs_library_external.c:717): one fireball of the effect's damage radius and the effect's sound,
 * louder and panned by where the flag lies from the camera. The effect's shock wave, decals, debris and damage are not played:
 * the a10 scripts kill the staged crew themselves (ai_kill) and the port has no decal or debris system (docs/CAMPAIGN_RUNTIME.md). */
static void scripted_effect(const float pos[3],uint32_t sound,float radius) {
    if(radius>0.0f) fx_explosion(&fx_pool,pos,radius);
    if(sound==CAMPAIGN_NONE) return;
    float dx=pos[0]-cam[0],dy=pos[1]-cam[1],dz=pos[2]-cam[2];
    float dist=sqrtf(dx*dx+dy*dy+dz*dz);
    float near=1.0f-dist*(1.0f/40.0f);
    near=near<0.2f ? 0.2f : near>1.0f ? 1.0f : near;
    float side=dist>1e-3f ? (dx*right_axis[0]+dy*right_axis[1]+dz*right_axis[2])/dist : 0.0f;
    sfx_play(sound,(int)(120.0f*near),128+(int)(side*90.0f));
}

/* Return to the outer owner for asset transitions. Keep pending event unacked
 * until its new assets/scene have completed successfully. */
static int campaign_events(float dt) {
    for(int budget=0;budget<24;budget++) {
        const campaign_event_t *event=campaign_event(&campaign);
        if(!event) return 0;
        campaign_event_t e=*event;
        /* A dead player's world keeps running (game.c:330-403) but the 92 tick wait ends in game_state_revert (main.c:2169), never in a BSP
         * switch, cutscene or mission end that the corpse tripped. These stay pending (unacked) until the revert replaces the state
         * (a script's own switch_bsp/cutscene/win can stall its track for those <= 92 ticks: the only departure). */
        if(gameplay.player.dead && (e.type==CAMP_MOVIE || e.type==CAMP_BSP || e.type==CAMP_WIN || e.type==CAMP_TELEPORT)) return 0;
        if(e.type==CAMP_MOVIE) return 3;
        if(e.type==CAMP_BSP) return 2;
        if(e.type==CAMP_WIN) { campaign_ack(&campaign,e.id);return 4; }
        if(e.type==CAMP_TELEPORT) {
            if(e.arg>=campaign.point_count) return -1;
            const campaign_point_t *p=&campaign.points[e.arg];
            if(p->bsp!=CAMPAIGN_NONE && p->bsp!=(unsigned)loading_bsp) return 2;
            memcpy(cam,p->pos,12);cam[2]+=COLL_RADIUS+coll_eye_offset(player_head);yaw=p->yaw;pitch=p->pitch;
            player_fall=0;player_grounded=0;
            cryo_choreo_stop_exits();
        } else if(e.type==CAMP_CHOREO) {
            cryo_choreo_event(e.arg,e.aux);
        } else if(e.type==CAMP_DOOR) {
            if(e.aux==CAMP_DOOR_POWER) devices_set_power(&devices,e.arg,e.value);
            else if(e.aux==CAMP_DOOR_AUTOMATIC) devices_set_automatic(&devices,e.arg,e.value!=0);
            else if(e.aux==CAMP_DOOR_POSITION_IMMEDIATE) devices_set_actual_position(&devices,e.arg,e.value);
            else if(e.aux==CAMP_DOOR_GROUP) devices_group_set(&devices,e.arg,e.value);
            else if(e.aux==CAMP_DOOR_GROUP_IMMEDIATE) devices_group_set_immediate(&devices,e.arg,e.value);
            else devices_set_desired_position(&devices,e.arg,e.value);
        } else if(e.type==CAMP_EQUIPMENT) {
            campaign_armed=1;
            weapon_give(&weapon,WPN_PISTOL,60);
            gameplay.player.grenades=2;
        } else if(e.type==CAMP_SCREEN) {
            int now=(int)(timer_ms_gettime64()*30/1000);
            if(e.aux==CAMP_SCREEN_FADE_OUT) cryo_choreo_stop_exits();
            if(e.aux==CAMP_SCREEN_HUD) { if(e.arg) hud_hide&=(uint8_t)~HUD_PIECE_ALL; else hud_hide|=HUD_PIECE_ALL; }   /* show_hud (hud.c:299) */
            else hud_game_screen((int)e.aux,(int)e.arg,(uint32_t)e.value,now);
        } else if(e.type==CAMP_CONVERSATION) {
            if(e.aux==0 && ai_data.storage && e.arg<CAMPAIGN_MAX_CONVERSATIONS)
                campaign.state.conv_status[e.arg]=(uint8_t)ai_conversation_begin(&ai_state,&ai_data,&campaign,e.arg);
        } else if(e.type==CAMP_HELP) {
            if(e.aux==CAMP_HELP_SCREEN) scenario_help_pending=(int)e.arg;
        } else if(e.type==CAMP_EFFECT) {
            if(e.arg>=campaign.point_count) return -1;
            scripted_effect(campaign.points[e.arg].pos,e.aux,e.value);
        } else if(e.type==CAMP_PLAYER) {
            apply_player_event(&e);
        } else if(e.type==CAMP_CAMERA) {
            if(e.aux==CAMP_CAMERA_CINEMATIC) {   /* cinematics.c:188 / :242: input off or on, the letterbox, no HUD */
                cinematic_on=(int)e.arg;player_input_off=cinematic_on;
                if(!e.arg) { cryo_choreo_stop_exits(); world_near_z=near_z=NEAR_Z_WORLD; }   /* cinematics.c:257 cinematic_stop: rasterizer_set_near_clip_distance(0) */
                hud_game_screen(CAMP_SCREEN_LETTERBOX,(int)e.arg,0,(int)(timer_ms_gettime64()*30/1000));
            } else if(e.aux==CAMP_CAMERA_CONTROL) scam.on=e.arg!=0;
            else if(e.aux==CAMP_CAMERA_SKIP) { skip_window=(uint8_t)(e.arg!=0);skip_saved=0;campaign.reverted=0; }   /* cinematic_skip_start_internal / _stop_internal: game_reverted is only true right after a revert */
            else if(e.aux==CAMP_CAMERA_NEAR_CLIP) {   /* cinematic_set_near_clip_distance (rasterizer_cinematics.c:474-497): 0 = the default; floor NEAR_Z_CINEMATIC_MIN as the baked cutscenes */
                world_near_z=e.value>0.0f ? (e.value<NEAR_Z_CINEMATIC_MIN ? NEAR_Z_CINEMATIC_MIN : e.value) : NEAR_Z_WORLD;
                near_z=world_near_z;
            }
            else script_camera_set(e.arg,e.value);
        } else if(e.type==CAMP_SHAKE) {
            if(e.arg+2u>=campaign.global_count) return -1;
            const float *g=campaign.state.globals+e.arg;
            if(e.aux==0) { shake_translation[0]=g[0]; shake_translation[1]=g[1]; shake_translation[2]=g[2]; }
            else for(int k=0;k<3;k++) shake_rotation[k]=g[k]*(3.14159265f/180.0f);   /* scripted_player_effect_set_rotation: DEGREES_TO_RADIANS */
        } else if(e.type==CAMP_RUMBLE_SET) {
            if(e.arg>=campaign.global_count || e.aux>=campaign.global_count) return -1;
            rumble_scripted_values(campaign.state.globals[e.arg],campaign.state.globals[e.aux]);
        } else if(e.type==CAMP_RUMBLE_START) {
            if(e.arg>=campaign.global_count || e.aux>=campaign.global_count) return -1;
            rumble_scripted_start(campaign.state.globals[e.arg],campaign.state.globals[e.aux]);
        } else if(e.type==CAMP_RUMBLE_STOP) {
            if(e.arg>=campaign.global_count) return -1;
            rumble_scripted_stop(campaign.state.globals[e.arg]);
        } else if(e.type==CAMP_DIALOGUE) {
            /* OpenCE game_sound.c:scripted_sound_new stops an earlier impulse
             * of this sound definition before restarting it. Conversation
             * lines (aux 0) remain ordered; the port serializes one voice. */
            if(e.aux==2) { dialogue_stop();voice_read=voice_write=0;voice_started=0; }   /* ai_conversation_stop */
            else if(e.aux==3) {   /* sound_impulse_stop: the impulse stops and a line waiting for the voice is dropped */
                if(voice_started && voice_read!=voice_write && voice_queue[voice_read%32].tag==e.arg) { dialogue_stop();voice_read++;voice_started=0; }
                unsigned write=voice_read;
                for(unsigned read=voice_read;read<voice_write;read++) {
                    if(voice_queue[read%32].tag==e.arg) continue;
                    voice_queue[write%32]=voice_queue[read%32];
                    write++;
                }
                voice_write=write;
            } else {
            if(e.aux==1 && dialogue_duration_ms(e.arg)) {
                if(voice_started && voice_read!=voice_write && voice_queue[voice_read%32].tag==e.arg) {
                    dialogue_stop();voice_read++;voice_started=0;
                }
                unsigned write=voice_read;
                for(unsigned read=voice_read;read<voice_write;read++) {
                    if(voice_queue[read%32].tag==e.arg) continue;
                    voice_queue[write%32]=voice_queue[read%32];
                    write++;
                }
                voice_write=write;
            }
            if(voice_write-voice_read>=32) return 0;
            voice_queue[voice_write%32].tag=e.arg;voice_queue[voice_write%32].volume=(int)(e.value*255);voice_write++;
            }
        } else if(e.type==CAMP_MUSIC) {
            if(e.aux==2) { campaign_music_alt=(int)e.value;dialogue_music_set_alternate(e.arg,campaign_music_alt); }
            else if(e.aux) { dialogue_music_stop();campaign_music=CAMPAIGN_NONE;campaign_music_alt=0; }
            else {
                campaign_music=e.arg;campaign_music_volume=(int)(e.value*255);campaign_music_alt=0;
                dialogue_music_start(campaign_music,campaign_music_volume);
            }
        }
        uint8_t placed_fresh[CAMPAIGN_MAX_SPAWNS/8];
        memset(placed_fresh,0,sizeof(placed_fresh));
        /* object_destroy (list_get (ai_actors ref) n) (hs_library_external.c:474 hs_object_destroy -> object_delete; list_get :596): the unit
         * is chosen before the ack, which marks it gone, and freed after it. The a30 cont_*_kill scripts delete a leftover wave unit the player
         * cannot see so it stops holding one of the GP_MAX_ACTORS slots. No death, no body and no weapon drop (OpenCE deletes the unit and
         * its weapon with it). */
        int destroy_id=(e.type==CAMP_ACTOR && e.aux==CAMP_ACTOR_DESTROY) ? campaign_nth_living_spawn(&campaign,e.arg,(uint32_t)e.value) : -1;
        if(e.type==CAMP_SPAWN) {
            /* ai_place creates a fresh actor after erase/death. A live actor
             * in a repeated place keeps its current combat state. The dead unit's body (corpse_pool, M4) is its own object and stays:
             * forgetting the actor only frees its slot (a re-placed unit that dies again replaces the body of that id in place,
             * corpse_add; corpse_find_by_actor is what sync_actor_models asks, so a still-dying slot is not drawn twice). */
            for(uint32_t id=0;id<campaign.spawn_count;id++)
                if(campaign_spawn_matches(&campaign.spawns[id],e.arg) && !campaign_spawn_alive(&campaign,id)) {
                    gameplay_forget_actor(&gameplay,id);
                    if(id<CAMPAIGN_MAX_SPAWNS) placed_fresh[id>>3]|=(uint8_t)(1u<<(id&7));
                }
        }
        if(campaign_ack(&campaign,e.id)<0) return -1;
        if(e.type==CAMP_SPAWN && ai_data.storage)
            for(uint32_t id=0;id<campaign.spawn_count && id<CAMPAIGN_MAX_SPAWNS;id++)
                if((placed_fresh[id>>3]>>(id&7))&1u && campaign_spawn_alive(&campaign,id)) ai_place_unit(&ai_state,&ai_data,&campaign,id);
        if(e.type==CAMP_OBJECTIVE) {
            objective_banner_index=(int)e.arg;
            objective_banner_until=(int)(timer_ms_gettime64()*30/1000)+OBJECTIVE_BANNER_TICKS;
        }
        if(destroy_id>=0) gameplay_forget_actor(&gameplay,(uint32_t)destroy_id);
        else if(e.type==CAMP_ACTOR && e.aux!=CAMP_ACTOR_DESTROY) apply_actor_op(&e);
        if(e.type==CAMP_AI && ai_data.storage) {
            if((int)e.value==AI_OP_LAND) ai_land(&ai_state,&campaign,&gameplay,e.arg,e.aux);   /* the dropship interim (P-A5) */
            else ai_op(&ai_state,&ai_data,&campaign,&gameplay,(int)e.value,e.arg,e.aux,e.aux);
        }
        if(e.type==CAMP_VEHICLE) vehicle_script_event(&e);
        if(e.type==CAMP_ALLEGIANCE) script_allegiance(e.arg,e.aux,e.value!=0.0f);
        if(e.type==CAMP_OBJECT) {
            apply_scripted_objects();
            if(e.aux==CAMP_OBJECT_DESTROY && e.arg<CAMPAIGN_MAX_OBJECTS) {
                cryo_hatch_open[e.arg]=0;
                cryo_exit_active[e.arg]=0;
                cryo_seated[e.arg]=0;
            }
        }
        if(e.type==CAMP_ERASE) {
            for(uint32_t id=0;id<campaign.spawn_count;id++)
                if(campaign_spawn_matches(&campaign.spawns[id],e.arg)) gameplay_forget_actor(&gameplay,id);
        }
        if(e.type==CAMP_KILL) {
            for(int i=0;i<GP_MAX_ACTORS;i++) if(gameplay.actors[i].occupied && gameplay.actors[i].id<campaign.spawn_count &&
                campaign_spawn_matches(&campaign.spawns[gameplay.actors[i].id],e.arg)) {
                gameplay.actors[i].flags&=(uint8_t)~GP_ACTOR_INVULNERABLE;   /* ai_kill is not damage (OpenCE kills the unit directly) */
                /* ai_kill -> unit_kill (units.c) is the real death: unit_died runs the corpse, the death clip and the weapon drop. The combat
                 * world carries GP_EVENT_ACTOR_DEAD to combat_event (scripted context: SCRIPTED hit, BACK, no facing snap, units.c:7115). */
                gameplay_damage_actor(&gameplay,i,10000,&combat_world);
            }
        }
        if(e.type==CAMP_CHECKPOINT) {   /* a request: the save waits for a safe moment (autosave_frame) */
            if(e.aux==3) autosave_cancel(&autosave); else autosave_request(&autosave,(int)e.aux);
        }
        /* Evaluate following zero-time work next frame; no event manufactured. */
        campaign_step(0,cam);
        (void)dt;
    }
    return 0;
}

static float deadzone(int v) {
    float f = v / 128.0f;
    return fabsf(f) < 0.15f ? 0 : f;
}

/* Level select (campaign.c sections): the start point is the middle of the section's first trigger volume, which can be a wall or a void
 * (the tunnel's). Once the BSP's collision is loaded, put the feet on the floor nearest the middle with the body clear and the eye inside the
 * volume, so that trigger fires on arrival. Not in OpenCE, whose only mid-mission entry is a saved game (game_state_revert); the smallest
 * change that makes the developer entry land on its segment's first trigger. */
static const campaign_volume_t *section_volume;

static void settle_in_volume(const campaign_volume_t *v) {
    const float step=.4f, eye=COLL_RADIUS+coll_eye_offset(COLL_HEAD);
    const int nx=(int)(v->extent[0]/step), ny=(int)(v->extent[1]/step), reach=(nx>ny ? nx : ny)/2+1;
    for(int ring=0;ring<=reach;ring++)
        for(int iy=-ring;iy<=ring;iy++)
            for(int ix=-ring;ix<=ring;ix++) {
                if((ix<0 ? -ix : ix)!=ring && (iy<0 ? -iy : iy)!=ring) continue;   /* the cells of this ring only: nearest the middle first */
                float local[3]={v->extent[0]*.5f+ix*step,v->extent[1]*.5f+iy*step,.45f};
                if(local[0]<=.05f || local[0]>=v->extent[0]-.05f || local[1]<=.05f || local[1]>=v->extent[1]-.05f) continue;
                float body[3];
                for(int k=0;k<3;k++) body[k]=v->origin[k]+v->basis[k]*local[0]+v->basis[3+k]*local[1]+v->basis[6+k]*local[2];   /* the basis is an orthonormal inverse: its transpose maps back */
                coll_trace_t t;
                float up[3]={body[0],body[1],body[2]+.01f};
                if(coll_trace_body(body,up,&t) || !coll_ground(body,1.0f)) continue;   /* inside solid, or no floor under it */
                float seen[3]={body[0],body[1],body[2]-COLL_RADIUS+eye};
                if(!campaign_contains(v,seen)) continue;
                cam[0]=seen[0];cam[1]=seen[1];cam[2]=seen[2];
                return;
            }
}

int level_view(const char *name, const controls_t *controls, const video_t *video, int resume) {
    static float saved_cam[3], saved_yaw, saved_pitch;
    int paused = 0;
    float fall_speed=campaign_mode?player_fall:0;
    int grounded=campaign_mode?player_grounded:0;
    static controls_t default_controls;
    static int default_controls_ready;
    if(!default_controls_ready) {   /* the debug viewer without a menu: the classic scheme at default speed */
        default_controls.scheme=SCHEME_CLASSIC;default_controls.look_sens=5;
        for(int k=0;k<CONTROLS_SCHEMES;k++) controls_scheme_defaults(&default_controls.maps[k],k);
        default_controls_ready=1;
    }
    const controls_t *ctl = controls ? controls : &default_controls;
    controls_state_t cstate;
    controls_state_reset(&cstate);
    int previous_start=1;
    float look_scale = 0.4f + 0.12f * ctl->look_sens, pitch_sign = ctl->invert_y ? -1.0f : 1.0f;
    level_pvr_start(video);
    stats_previous_end=0;stats_valid=0;
    {
        pvr_poly_cxt_t c;
        pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
        c.gen.culling = PVR_CULLING_NONE;
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
        pvr_poly_compile(&flat_header, &c);
    }
    video_setup(video);   /* before load_assets: the render target takes its VRAM first, textures page into the rest */
    memset(&tex_cap_stats, 0, sizeof(tex_cap_stats));
    hud_init();
    zoom_level=-1;aim_has=0;aim_tracker_reset(&aim_track);aim_yaw_accel=aim_pitch_held=aim_yaw_held=aim_autolevel_held=0;aim_mouse_last=0;hud_game_reset();flashlight_reset(&flash);flash_last_ms=flash_aim_next_ms=0;flash_aim.hit=0;last_hit_serial=gameplay.player.hit_serial;
    if (load_assets(name) < 0) {
        unload_assets();
        hud_shutdown();
        menu_pvr_start();
        return -1;
    }
    if (tex_cap_on)
        printf("TEXCAP: performance cap, %lu textures halved (%lu KB saved), %lu over 128 px kept (no mip chain)\n", (unsigned long)tex_cap_stats.capped,
               (unsigned long)(tex_cap_stats.saved_bytes / 1024), (unsigned long)tex_cap_stats.kept_no_mips);
    vmu_screens_show(pause_menu ? pause_menu->vmu_screen : NULL, NULL);   /* the logo now; the live screens from the first frame */
    loading_show("Loading HUD","tags.pak");
    hud_game_ready();aim_tags_load();   /* the HUD and aim tags read here, not on the first frame */
    rumble_init();
    if(campaign_mode) {
        const campaign_event_t *event=campaign_event(&campaign);
        if(event && event->type==CAMP_BSP) campaign_ack(&campaign,event->id);
        if(!coll_loaded()) { paused=-1;goto cleanup; }
        if(section_volume) { settle_in_volume(section_volume);section_volume=NULL; }   /* level select: only the first view of the new game */
        loading_error=0;
        PROFILE_JOB(FP_ACTORS, populate_actors());PROFILE_JOB(FP_ACTORS, populate_pickups());PROFILE_JOB(FP_ACTORS, sync_actor_models());
        if(loading_error) { paused=-1;goto cleanup; }
        if(gameplay.player.dead) {
            /* Entered with a dead player (no transition can leave a death any more: campaign_events defers them to the revert, and the pause
             * menu restarts or quits the campaign): the unload dropped the body, dead camera and the clock (player_death_reset). Start the
             * death again from the frozen eye, so the 92 ticks run and the view is not a bodyless first person eye. */
            float feet[3]={cam[0],cam[1],cam[2]-(COLL_RADIUS+coll_eye_offset(player_head))};
            player_died(feet);
        }
    } else if (resume) {
        memcpy(cam, saved_cam, sizeof(cam)); yaw = saved_yaw; pitch = saved_pitch;
    } else {
        cam[0] = start_pos[0]; cam[1] = start_pos[1]; cam[2] = start_pos[2];
        yaw = start_pos[3]; pitch = 0;
    }
    loading_show("Loading sound index","sfx_index.bin");
    if (sfx_init() == 0) {  /* missing sfx files just mean silence */
        loading_show("Selecting level sounds",name);
        sfx_enter_area(name);
        /* These are the effects gameplay can emit. Load their short clips before
         * the first frame so firing/reloading never seeks the CD mid-combat. */
        for (unsigned k=0;k<WPN_TYPES;k++) {   /* every weapon's firing / empty / reload sounds (actors fire the plasma ones) */
            const wpn_def_t *d=weapon_def(k);
            for (unsigned t=0;t<d->trigger_count;t++) for (unsigned e=0;e<2;e++) {
                const wpn_effect_t *x=&weapon_trigger(k,t)->effects[e];
                if (x->fire_sound!=WPN_NONE) preload_sound(x->fire_sound);
                if (x->empty_sound!=WPN_NONE) preload_sound(x->empty_sound);
            }
            for (unsigned s=WFP_RELOAD_EMPTY;s<=WFP_RELOAD_FULL;s++) if (d->fp_sound[s]!=WPN_NONE) preload_sound(d->fp_sound[s]);
            if (campaign_mode && d->tag!=WPN_NONE && k<WPN_TYPES) {   /* the player's melee: the swing's sound and the damage effect's (units.c:8821) */
                const wpn_melee_t *mel=weapon_melee(k);
                if (mel->fp_ticks) {
                    if (mel->anim_sound!=WPN_NONE) preload_sound(mel->anim_sound);
                    if (mel->damage_sound!=WPN_NONE && mel->damage_sound!=mel->anim_sound) preload_sound(mel->damage_sound);
                }
            }
        }
        {   /* Everything else gameplay emits as GP_EVENT_SOUND, which sfx_play only plays when resident: the actors' own weapons (a hunter's
             * fuel rod, an elite's needler: wpn_variant_t.ai_trigger, weapons.c weapon_trigger_fire), every projectile's detonation and
             * detonation-started sounds and its material responses' bounce / detonation sounds (projectiles.c:1435, :1608, :1747), and the
             * grenades' explosion, throw and pickup sounds (units.c:4575, equipment.c:64). A sound many rows share loads once. */
            static uint32_t seen[192]; unsigned nseen=0;
            #define PRELOAD_ONCE(t_) do { uint32_t t__=(t_); if (t__!=WPN_NONE) { unsigned k__=0; while (k__<nseen && seen[k__]!=t__) k__++; \
                if (k__==nseen) { if (nseen<sizeof(seen)/sizeof(seen[0])) seen[nseen++]=t__; preload_sound(t__); } } } while (0)
            for (unsigned v=0;v<wpn_variant_count();v++) {
                const wpn_variant_t *va=wpn_variant_at(v);
                const wpn_trigger_def_t *tr=va ? weapon_trigger_at(va->ai_trigger) : NULL;
                if (tr) for (unsigned e=0;e<2;e++) { PRELOAD_ONCE(tr->effects[e].fire_sound); PRELOAD_ONCE(tr->effects[e].empty_sound); }
            }
            const wpn_projectile_def_t *pd; const wpn_response_t *rs; unsigned pn=0, rn=0;
            weapon_projectile_tables(&pd,&pn,&rs,&rn);
            for (unsigned i=0;i<pn;i++) { PRELOAD_ONCE(pd[i].detonation_sound); PRELOAD_ONCE(pd[i].started_sound); PRELOAD_ONCE(wpn_projectile_super_sound(&pd[i])); }   /* v6: + the needle's super detonation (projectiles.c:1410) */
            for (unsigned k=0;k<WPN_TYPES;k++) PRELOAD_ONCE(weapon_charge_sound(k));   /* v6: the plasma pistol's charge start (its lsnd attachment, weapon_charge_sound) */
            for (unsigned k=WPN_TYPES;k<WPN_TYPES+wpn_vehicle_weapon_count();k++) {   /* v6: the vehicle weapons' fire sounds (vehicle_guns_frame) */
                const wpn_def_t *vd=weapon_def_any(k);
                for (unsigned t=0;vd && t<vd->trigger_count;t++) { const wpn_trigger_def_t *tr=weapon_trigger_any(k,t); if (tr) PRELOAD_ONCE(tr->effects[0].fire_sound); }
            }
            for (unsigned i=0;i<rn;i++) { PRELOAD_ONCE(rs[i].default_sound); PRELOAD_ONCE(rs[i].potential_sound); PRELOAD_ONCE(rs[i].detonation_sound); }
            for (unsigned g=0;g<2;g++) {   /* frag, plasma (weapon_grenade) */
                const wpn_grenade_def_t *gd=weapon_grenade(g);
                if (gd) { PRELOAD_ONCE(gd->explosion_sound); PRELOAD_ONCE(gd->throw_sound); PRELOAD_ONCE(gd->pickup_sound); }
            }
            #undef PRELOAD_ONCE
        }
        if (campaign_mode)   /* the materials' melee hit sounds (unit_melee_sound); a sound many materials share loads once */
            for (unsigned t=0;t<WPN_MAT_COUNT;t++) {
                uint32_t hit=weapon_melee_hit_sound(t);
                unsigned earlier=0;
                for (unsigned u=0;u<t;u++) if (weapon_melee_hit_sound(u)==hit) earlier=1;
                if (hit!=WPN_NONE && !earlier) preload_sound(hit);
            }
        if (campaign_mode)   /* shield hit / charge / low / depleted and the low-health heartbeat (hud_game.c) */
            for (unsigned i=0;i<5;i++) preload_sound(hud_game_sound_tags[i]);
        if (campaign_mode) {
            for (uint32_t i=0;i<campaign.instruction_count;i++) {
                const campaign_instruction_t *in=&campaign.instructions[i];
                if (in->op==CAMP_OP_EVENT && in->a==CAMP_DIALOGUE && !dialogue_duration_ms(in->b) &&
                    (map_has_dialogue(map_current()) || sfx_duration_ms(in->b)))   /* a map without a dialogue index (an Alpha map): only the lines that are sound effects */
                    preload_sound(in->b);
            }
        }
        /* enemy and ally voices (docs/AUDIO.md, Vocals): the DCAV table, then this BSP's voice blocks, one sequential read each. No table
         * (an Alpha map, or sfx/aivox.bin not built) = silent units. */
        if (campaign_mode) {
            loading_show("Loading voices","aivox.bin");
            if (aivox_load(&aivox, map_file("sfx/aivox.bin")) == 0) aivox_prepare(&aivox);
        }
        /* footsteps (docs/AUDIO.md): the table, then the map's "footsteps" sound block in one sequential read, after the weapons so a
         * map that overfills the sound budget loses its footsteps rather than its gunfire */
        footstep_reset();
        if (footstep_load(map_file("sfx/footsteps.bin")) == 0 && footstep_preload() < 0)
            printf("footsteps: the sound block does not fit the AICA budget, feet stay silent\n");
        /* material effects (docs/CAMPAIGN_PRESENTATION.md): the effect half of the foot and tyre tables; no file = no splashes */
        matfx_reset();
        if (matfx_load(map_file("sfx/matfx.bin")) != 0) printf("matfx: no sfx/matfx.bin, no material effects\n");
        matfx_set_visible_fn(matfx_pvs);
        /* ambient sound (docs/AUDIO.md, Ambient): the bank table, then the BSP's loop and detail blocks (sfx_preload_block). Last: a map that
         * overfills the sound budget loses ambience before gunfire and footsteps. No bank = silence. */
        loading_show("Loading ambient sound","ambient.bin");
        ambient_init(name, map_file("sfx/ambient.bin"), cluster_at);
        /* vehicle sound (docs/AUDIO.md "Vehicle sound"): the lsnd attachments of the gameplay vehicles; the loop clips of this BSP's vehicles in one read
         * each. After ambient: a map that overfills the sound budget loses vehicle sound before gunfire, footsteps and ambience. No table = silent ships. */
        if (vehicle_ready) {
            loading_show("Loading vehicle sound","vehsfx.bin");
            vehsound_load(map_file("sfx/vehsfx.bin"), vehicle_sound_marker, NULL);
        }
    }
    uint64_t last = timer_ms_gettime64();
    unsigned previous = ~0u;
    int code_progress = 0;
    walk_mode = 1;
    uint32_t debug_rng = 7;
    if(!campaign_mode && !resume) weapon_init(&weapon);
    viewmodel_init();
    fx_init(&fx_pool);
    fx_set_cap(&fx_pool, particle_cap);   /* fx_init restores the whole pool */
    fx_set_decal_quality(&fx_pool, decal_quality);
    float fps_acc = 0;
    int fps_frames = 0;
    for (;;) {
        static cont_state_t blank_pad;
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? maple_dev_status(dev) : NULL;
        uint64_t now = timer_ms_gettime64();
        float dt = (now - last) * 0.001f;
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        fps_acc += dt; fps_frames++;
        if (fps_acc >= 0.5f) { fps_acc = 0; fps_frames = 0; }
        controls_input_t cin;
        hud_controls=&ctl->maps[ctl->scheme];
        controls_dc_poll(&cin, dt);
        controller_missing=!(cin.have_pad || cin.have_keyboard);   /* the keyboard plays too: it is a pause and move device */
        controls_out_t co;
        controls_eval(&ctl->maps[ctl->scheme],ctl->scheme==SCHEME_KEY_MOUSE?controls_key_mouse_pad_map():NULL,&cin,&cstate,dt,&co);
        const controls_out_t raw=co;   /* what the player did: the scripts' action tests see it even while input is off (player_control.c:1805) */
        if(campaign_mode && player_input_off) {   /* players.c:4856: player_enable_input false - the player can still free-look, but nothing else */
            const uint32_t keep=(1u<<ACT_LOOK_UP)|(1u<<ACT_LOOK_DOWN)|(1u<<ACT_LOOK_LEFT)|(1u<<ACT_LOOK_RIGHT);
            co.held&=keep;co.pressed&=keep;co.released&=keep;
            for(int a=0;a<ACT_COUNT;a++) if(!((keep>>a)&1u)) co.value[a]=0.0f;
        }
        pitch_sign=(look_invert_script>=0 ? look_invert_script : ctl->invert_y) ? -1.0f : 1.0f;
        look_inverted_now=pitch_sign<0.0f;
        joystick_normal_now=ctl->scheme==SCHEME_DUAL_STICK || ctl->scheme==SCHEME_KEY_MOUSE;
        script_camera_update(dt);
        if(!st) st=&blank_pad;   /* the fly mode and debug codes read the pad's raw buttons; no pad reads as nothing pressed */
        if(walk_mode && !cinema_mode) {   /* weapon_get_field_of_view: the field of view divided by the zoom magnification */
            const aim_weapon_t *aw=zoom_level>=0 && aim_tags_load()==0?aim_tags_weapon(weapon.kind):NULL;
            float half=aw?aim_field_of_view(aw,BASE_HALF_FOV*2.0f,zoom_level)*.5f:BASE_HALF_FOV;
            shz_sincos_t sc=shz_sincosf(half);focal=320.0f*sc.cos*shz_invf(sc.sin);
        }
        if(campaign_mode && controller_missing) { ambient_set_paused(1);vehsound_set_paused(1);PROFILE_JOB(FP_AUDIO, dialogue_poll());render();continue; }
        ambient_set_paused(0);vehsound_set_paused(0);
        if (!controller_missing) {
            unsigned pressed = st->buttons & ~previous;
            if (pressed && !campaign_mode) {   /* viewer-only fly code; campaign progression uses normal movement */
                static const unsigned code[] = { CONT_DPAD_UP, CONT_DPAD_UP, CONT_DPAD_DOWN, CONT_DPAD_DOWN, CONT_DPAD_LEFT,
                                                 CONT_DPAD_RIGHT, CONT_DPAD_LEFT, CONT_DPAD_RIGHT, CONT_B, CONT_A, CONT_START };
                const int code_len = (int)(sizeof(code) / sizeof(code[0]));
                int hit = 0;
                if (walk_mode) {
                    if (pressed == code[code_progress]) { code_progress++; hit = 1; }
                    else code_progress = pressed == code[0] ? 1 : 0;
                }
                if (hit && code_progress == code_len) {
                    code_progress = 0;
                    walk_mode = 0;
                } else if ((pressed & CONT_START) && !walk_mode) {
                    walk_mode = 1;   /* START in fly mode drops back to the normal game */
                }
            }
            if(scenario_help_pending>=0 && pause_menu && pause_draw && walk_mode) {
                int index=scenario_help_pending;scenario_help_pending=-1;
                resident_help_screen(index);
                last=timer_ms_gettime64();previous=~0u;previous_start=1;
                controls_state_reset(&cstate);aim_pitch_held=aim_yaw_held=0;
                skip_accept_prev=1;   /* the help screen's accept may still be held */
                fps_acc=0;fps_frames=0;
                continue;
            }
            if(campaign_mode) {   /* player_control.c:1804 player_control_action_test_check_reset_input_blob: accept while the cinematic can be skipped is main_skip_cinematic. Accept is the pad's A or Enter / Space, the menus' accept (controls_dc.c); an edge, so a button held through the opening does not skip it */
                const int accept=(int)((cin.pad>>PAD_A)&1u)|(int)((cin.keys[KEY_ENTER>>3]>>(KEY_ENTER&7))&1u)|(int)((cin.keys[KEY_SPACE>>3]>>(KEY_SPACE&7))&1u);
                const int accept_edge=accept && !skip_accept_prev;
                skip_accept_prev=(uint8_t)accept;
                if(accept_edge && skip_window && skip_saved && checkpoint_valid && !gameplay.player.dead) { paused=5;break; }
            }
            int start_edge = cin.start && !previous_start;
            previous_start = cin.start;
            if (start_edge && walk_mode && code_progress != 10) {
                if(pause_menu && pause_draw) {
                    int action=resident_pause();
                    if(action==3) { paused=5;break; }
                    if(action==4) { paused=6;break; }
                    look_scale=0.4f+0.12f*ctl->look_sens;
                    last=timer_ms_gettime64();previous=~0u;previous_start=1;
                    controls_state_reset(&cstate);aim_pitch_held=aim_yaw_held=0;
                    skip_accept_prev=1;   /* the pause menu's accept may still be held: not a fresh press for the opening's skip */
                    fps_acc=0;fps_frames=0;
                    continue;
                }
                paused=1;break; /* Standalone viewer without frontend binding. */
            }
            if(campaign_mode && gameplay.player.dead) { zoom_level=-1;aim_has=0;weapon.melee_ticks=0;crouch_latched=0;previous=st->buttons;goto after_input; }
            if(campaign_mode && player_vehicle<0) {
                /* shared crouch/swap button (controls.c): tap crouches (toggle), hold swaps. Dedicated crouch also toggles. */
                if(((co.pressed>>ACT_SWITCH_WEAPON)&1) && campaign_armed && weapon_switch(&weapon)) { viewmodel_init();zoom_level=-1; }
                if((co.pressed>>ACT_CROUCH)&1) crouch_latched=(uint8_t)!crouch_latched;
                /* OpenCE bipeds.c ~3925: crouch moves toward its target by runtime_crouch_transition_velocity, the pill height and
                 * camera height following it (a10 cyborg: 0.2 s). A body that cannot stand stays crouched: on the OpenCE mover that is the exact standing pill against the features
                 * (bipeds.c:3044 BIPMOVE_OUT_CANNOT_STAND, which sets animation->crouching :4038, so the blend turns back down); the fallback mover keeps its head sphere trace. */
                int want_crouch=crouch_latched;
                float eye=coll_eye_offset(player_head),feet_z=cam[2]-eye;
                if(!want_crouch && player_head<COLL_HEAD && amove_on()) {
                    float base[3]={cam[0],cam[1],feet_z};
                    if(amove_player_cannot_stand(base)) want_crouch=1;
                }
                float target=want_crouch?COLL_CROUCH_HEAD:COLL_HEAD,step=(COLL_HEAD-COLL_CROUCH_HEAD)*dt*(1.0f/COLL_CROUCH_TIME);
                float desired=player_head<target?fminf(player_head+step,target):fmaxf(player_head-step,target);
                if(desired>player_head && !amove_on()) {
                    float from[3]={cam[0],cam[1],feet_z+player_head},end[3]={cam[0],cam[1],feet_z+desired};
                    if(world_trace(NULL,from,end,COLL_RADIUS)<1) desired=player_head;
                }
                player_head=desired;cam[2]=feet_z+coll_eye_offset(player_head);
                gameplay.player.crouched=player_head<COLL_HEAD;
            }
            if(campaign_mode && campaign_armed && player_vehicle<0) {
                /* Melee, grenade and zoom are actions of the control scheme (controls.c): by default a melee tap, the melee button
                 * with L for a grenade, and L alone for the OpenCE zoom control (_button_scope_zoom). */
                /* bipeds.c:4355: the swing starts when none is under way, the weapon allows it and the unit is not zoomed; the first
                 * person weapon plays its melee animation and the blow lands at the animation's key frame (player_melee_blow) */
                if(((co.pressed>>ACT_MELEE)&1) && weapon_melee_begin(&weapon,zoom_level>=0) && fp_ready) fp_message(&fp,FP_MSG_MELEE);
                if((co.pressed>>ACT_GRENADE)&1) {
                    set_camera();
                    unsigned thrown_type=gameplay.player.grenade_type&1u;
                    if(gameplay_throw_grenade(&gameplay,cam,fwd_axis)) {
                        zoom_level=-1;
                        const wpn_grenade_def_t *gd=weapon_grenade(thrown_type);
                        if(gd && gd->throw_sound!=WPN_NONE) sfx_play(gd->throw_sound,200,128);   /* units.c:4575 unit_throw_grenade_begin: the matg throwing effect at the thrower */
                    }
                }
                if((co.pressed>>ACT_SWITCH_GRENADE)&1) gameplay_switch_grenade(&gameplay);   /* units.c grenade type switch: the next type the player has */
                if((co.pressed>>ACT_ZOOM)&1) {
                    const aim_weapon_t *aw=aim_tags_load()==0?aim_tags_weapon(weapon.kind):NULL;
                    if(aw && aw->zoom_levels>0) zoom_level=aim_zoom_rotate(aw,zoom_level,weapon.reload_t>0);
                }
                hud_throw=(co.held>>ACT_GRENADE)&1;
            }
            if(campaign_mode) {   /* player_control_action_test_note (player_control.c:1740): what the scripts' action tests latch, armed or not */
                uint32_t bits=0;
                if((raw.held>>ACT_FIRE)&1) bits|=CAMP_ACT_PRIMARY;
                if((raw.pressed>>ACT_GRENADE)&1) bits|=CAMP_ACT_GRENADE;
                if((raw.pressed>>ACT_JUMP)&1) bits|=CAMP_ACT_JUMP;
                if((raw.pressed>>ACT_RELOAD)&1) bits|=CAMP_ACT_ACTION;
                if((raw.pressed>>ACT_ZOOM)&1) bits|=CAMP_ACT_ZOOM;
                if(raw.value[ACT_LOOK_LEFT]>.2f) bits|=CAMP_ACT_LOOK_LEFT;
                if(raw.value[ACT_LOOK_RIGHT]>.2f) bits|=CAMP_ACT_LOOK_RIGHT;
                if(raw.value[ACT_LOOK_UP]>.2f) bits|=CAMP_ACT_LOOK_UP;
                if(raw.value[ACT_LOOK_DOWN]>.2f) bits|=CAMP_ACT_LOOK_DOWN;
                if(pressed&CONT_A) bits|=CAMP_ACT_ACCEPT;   /* the pad's A and B are the UI's accept and back (player_control.c:1816) */
                if(pressed&CONT_B) bits|=CAMP_ACT_BACK;
                campaign_note_actions(&campaign,bits);
            }
            if(!((co.held>>ACT_RELOAD)&1)) control_latch=0;
            if(campaign_mode && campaign_armed && player_vehicle<0 && !gameplay.player.dead && control_offer>=0 && ((co.pressed>>ACT_RELOAD)&1)) control_player_touch();   /* players.c player_handle_action: touch_device */
            int entered_now=0;
            if(campaign_mode && player_vehicle<0 && !gameplay.player.dead && control_offer<0 && vehicle_offer.result==VEH_ACT_ENTER_VEHICLE && ((co.pressed>>ACT_RELOAD)&1)) {
                vehicle_player_enter(vehicle_offer.object,vehicle_offer.seat);   /* players.c player_handle_action: enter_vehicle -> unit_enter_seat */
                entered_now=player_vehicle>=0;
            }
            if(campaign_mode && player_vehicle<0 && !gameplay.player.dead && control_offer<0 && vehicle_offer.result==VEH_ACT_FLIP_VEHICLE && ((co.pressed>>ACT_RELOAD)&1))
                vehicle_flip(&vehicles,&vehicle_defs,vehicle_offer.object,(const float[3]){cam[0],cam[1],cam[2]-coll_eye_offset(player_head)});   /* CE fidelity G / V2: players.c player_handle_action :1962 flip_vehicle (the player's origin: his feet) */
            if(campaign_mode && player_vehicle>=0) {   /* seated (vehicles spec D8, D10): no walking, no weapon; the look turns the facing, the sticks drive */
                vehicle_seated_input(&co,dt,look_scale,pitch_sign,entered_now);
                previous=st->buttons;
                goto after_input;
            }
            if ((st->buttons & CONT_X) && !(previous & CONT_X) && !walk_mode)
                use_lighting ^= 1;
            int debug = !walk_mode && st->rtrig > 64;
            if (debug) {   /* fly mode, right trigger + D-pad: up/down brightness, left toggles the stats box, A plays a random effect */
                if ((st->buttons & CONT_A) && !(previous & CONT_A) && sfx_entry_count()) {
                    debug_rng = debug_rng * 1664525u + 1013904223u;
                    sfx_play_entry((debug_rng >> 8) % sfx_entry_count(), 200, 128);
                }
                if (st->buttons & CONT_DPAD_UP) brightness += 0.6f * dt;
                if (st->buttons & CONT_DPAD_DOWN) brightness -= 0.6f * dt;
                if (brightness < 0.3f) brightness = 0.3f;
                if (brightness > 3.0f) brightness = 3.0f;
                if ((st->buttons & CONT_DPAD_LEFT) && !(previous & CONT_DPAD_LEFT)) show_stats = (show_stats + 1) % 4;
            }
            /* world units / s: 1 wu is ~3 m. Walking is the Chief's run, about 1.6 wu/s (4.9 m/s). */
            float speed = (walk_mode ? 1.6f : st->ltrig > 64 ? 12.0f : 3.0f) * dt;
            if(campaign_mode && gameplay.player.crouched) speed*=.55f;
            float move_f = co.value[ACT_FORWARD] - co.value[ACT_BACK], move_s = co.value[ACT_STRAFE_RIGHT] - co.value[ACT_STRAFE_LEFT];
            if (walk_mode && aim_tags_load() == 0) {
                /* OpenCE player_control.c:1131-1361: the look input goes through the matg look function (fine near the centre, up to
                 * 120/60 degrees a second, yaw accelerating while it is pegged), is slowed by the zoom, bent by the target's
                 * magnetism and eased back to level by the autocenter. A look bound to a button or key (the D-pad, W A S D) gives
                 * a full-scale input that ramps up while held (aim_pitch_input); a look bound to a stick gives the stick's own
                 * value. The mouse is direct: radians per pixel, no curve and no magnetism, as OpenCE's. */
                const aim_control_t *ac = aim_tags_control();
                const aim_weapon_t *aw = aim_tags_weapon(weapon.kind);
                float yin = co.value[ACT_LOOK_RIGHT] - co.value[ACT_LOOK_LEFT], pin = co.value[ACT_LOOK_UP] - co.value[ACT_LOOK_DOWN];
                if (yin != 0 && ((co.digital >> ACT_LOOK_LEFT) & 1u || (co.digital >> ACT_LOOK_RIGHT) & 1u)) { aim_yaw_held += dt; yin = (yin > 0 ? 1.0f : -1.0f) * aim_pitch_input(aim_yaw_held); }
                else aim_yaw_held = 0.0f;
                if (pin != 0 && ((co.digital >> ACT_LOOK_UP) & 1u || (co.digital >> ACT_LOOK_DOWN) & 1u)) { aim_pitch_held += dt; pin = (pin > 0 ? 1.0f : -1.0f) * aim_pitch_input(aim_pitch_held); }
                else aim_pitch_held = 0.0f;
                pin *= pitch_sign;
                pin = pin > 1.0f ? 1.0f : pin < -1.0f ? -1.0f : pin;
                float zoom_k = zoom_level >= 0 && aw ? 1.0f / aim_zoom_magnification(aw, zoom_level) : 1.0f;
                float look[2] = { aim_look_rate(ac, 0, -yin, &aim_yaw_accel, dt) * look_scale * zoom_k, aim_look_rate(ac, 1, pin, NULL, dt) * look_scale * zoom_k };
                float mouse[2] = { -co.mouse_look[0] * MOUSE_RADIANS_PER_PIXEL * look_scale * zoom_k,
                                   -co.mouse_look[1] * MOUSE_RADIANS_PER_PIXEL * look_scale * zoom_k * pitch_sign };
                /* halo_linux_mouse_aiming (xinput_sdl.c:238-257) is sticky: true once the mouse moved after the look stick last was
                 * deflected (STICK_AIMING_DEFLECTION 8000/32767 = 0.25), and it stays true while the mouse is still. Keys and the D-pad
                 * are not the stick. OpenCE's input.mouse_aim_assist (default off) has no counterpart here. */
                int stick_look = 0;
                for (int a = ACT_LOOK_UP; a <= ACT_LOOK_RIGHT; a++)
                    if (!((co.digital >> a) & 1u) && co.value[a] >= 0.25f) stick_look = 1;
                if (stick_look) aim_mouse_last = 0;
                else if (co.mouse_look[0] != 0 || co.mouse_look[1] != 0) aim_mouse_last = 1;
                aim_has = 0;
                if (campaign_mode && campaign_armed && !gameplay.player.dead) {
                    aim_params_t ap;
                    set_camera();
                    if (aw && aim_parameters(aw, zoom_level, &ap)) aim_has = aim_find_c(&gameplay, ac, &ap, cam, fwd_axis, &combat_world, &aim_cur);
                    float moved[2] = { look[0], look[1] };
                    aim_magnetism(ac, &aim_track, aim_has ? &aim_cur : NULL, cam, moved, dt);
                    if (aim_has && !aim_mouse_last && (yin != 0 || pin != 0 || move_f != 0 || move_s != 0)) { look[0] = moved[0]; look[1] = moved[1]; }
                }
                yaw += look[0] * dt * 30.0f + mouse[0];
                pitch += look[1] * dt * 30.0f + mouse[1];
                pitch = aim_autolevel(ac, &aim_autolevel_held, pitch, move_f, pin != 0 || mouse[1] != 0, aim_has && !aim_mouse_last ? aim_cur.magnetism : 0.0f,   /* player_control.c:1289: mouse aim zeroes magnetism_level */
                                      1.6f / 30.0f * fabsf(move_f), dt);
            } else if (walk_mode) {   /* no aim tags: plain rates */
                yaw -= (co.value[ACT_LOOK_RIGHT] - co.value[ACT_LOOK_LEFT]) * 1.8f * look_scale * dt + co.mouse_look[0] * MOUSE_RADIANS_PER_PIXEL * look_scale;
                pitch += ((co.value[ACT_LOOK_UP] - co.value[ACT_LOOK_DOWN]) * 1.2f * look_scale * dt - co.mouse_look[1] * MOUSE_RADIANS_PER_PIXEL * look_scale) * pitch_sign;
            } else {
                /* fly mode (debug, hidden): the stick turns or, with the second stick, looks; the D-pad looks all round */
                if (ctl->scheme == SCHEME_DUAL_STICK) {
                    yaw -= deadzone(st->joy2x) * 2.4f * look_scale * dt;
                    pitch -= deadzone(st->joy2y) * 1.6f * look_scale * pitch_sign * dt;
                } else {
                    yaw -= deadzone(st->joyx) * 1.8f * look_scale * dt;
                }
                if (!debug) {
                    if (st->buttons & CONT_DPAD_LEFT) yaw += 1.8f * look_scale * dt;
                    if (st->buttons & CONT_DPAD_RIGHT) yaw -= 1.8f * look_scale * dt;
                    if (st->buttons & CONT_DPAD_UP) pitch += 1.2f * look_scale * pitch_sign * dt;
                    if (st->buttons & CONT_DPAD_DOWN) pitch -= 1.2f * look_scale * pitch_sign * dt;
                }
            }
            if (pitch > 1.4f) pitch = 1.4f;
            if (pitch < -1.4f) pitch = -1.4f;
            float fwd = walk_mode ? move_f * speed : -deadzone(st->joyy) * speed;   /* fly mode keeps the raw stick */
            float strafe = walk_mode ? move_s * speed : (ctl->scheme == SCHEME_DUAL_STICK ? deadzone(st->joyx) * speed : 0);
            if (strafe > speed) strafe = speed;
            if (strafe < -speed) strafe = -speed;
            throttle_forward = walk_mode ? move_f : 0.0f;   /* the fp weapon sways with the walk: forward / left in -1..1 */
            throttle_left = walk_mode && speed > 0 ? -strafe / speed : 0.0f;
            float lift = debug ? 0 : ((st->buttons & CONT_A) ? 1 : 0) - ((st->buttons & CONT_B) ? 1 : 0);
            set_camera();
            if (walk_mode && coll_loaded()) {
                /* body = two spheres (feet at pos, head COLL_HEAD above; the eye is OpenCE's camera height, coll_eye_offset); walls and ceilings
                 * come from the collision BSP, gravity 3.2 wu/s^2 (9.8 m/s^2) */
                float head=campaign_mode?player_head:COLL_HEAD,eye=coll_eye_offset(head);
                float feet[3] = { cam[0], cam[1], cam[2] - eye };
                float flat2 = shz_vec2_magnitude_sqr(shz_vec2_init(fwd_axis[0], fwd_axis[1]));
                int bip = amove_on();   /* the player walks on OpenCE's mover (src/actor_mover.c) when this BSP's .dcm loaded; else the old trace mover below */
                if (!bip && flat2 > 0.0001f && (fwd != 0 || strafe != 0)) {
                    float inv_flat = shz_inv_sqrtf(flat2);
                    float move[3] = { fwd_axis[0] * inv_flat * fwd + right_axis[0] * strafe, fwd_axis[1] * inv_flat * fwd + right_axis[1] * strafe, 0 };
                    PERF_ADD(trace_player);PROFILE_JOB(FP_PHYSICS, move_body(feet, move,head));
                }
                int was_grounded = grounded;   /* footsteps: a landing is the frame that turns this on again */
                if (((co.pressed >> ACT_JUMP) & 1u) && grounded) {   /* jump: ~0.3 wu (0.9 m) high */
                    fall_speed = -1.4f;
                    grounded = 0;
                    if (!cinema_mode) {   /* bipeds.c biped_jump: the jump event on both feet, at the floor under them */
                        float floor_feet[3] = { feet[0], feet[1], feet[2] - COLL_RADIUS };
                        footstep_player_jump(floor_feet);
                    }
                    rumble_impulse(1.0f,0.3f,3,0.0f,0.0f,0);   /* OpenCE bipeds.c jump impulse */
                }
                if (bip) {   /* one mover call: the same velocity model (speed, jump, crouch, gravity 3.2), the position, support and airborne answer are OpenCE's */
                    float move[3] = { 0, 0, 0 }, heading[2] = { 1, 0 }, impact;
                    if (flat2 > 0.0001f) {
                        float inv_flat = shz_inv_sqrtf(flat2);
                        heading[0] = fwd_axis[0] * inv_flat; heading[1] = fwd_axis[1] * inv_flat;
                        move[0] = heading[0] * fwd + right_axis[0] * strafe; move[1] = heading[1] * fwd + right_axis[1] * strafe;
                    }
                    PERF_ADD(trace_player);PROFILE_JOB(FP_PHYSICS, player_walk_bip(feet, move, heading, dt, head, &fall_speed, &grounded, &impact));
                    if (!was_grounded && grounded && !cinema_mode) {
                        float floor_feet[3] = { feet[0], feet[1], feet[2] - COLL_RADIUS };
                        footstep_player_land(impact, floor_feet);
                    }
                } else {
                fall_speed += 3.2f * dt;
                float end[3] = { feet[0], feet[1], feet[2] - (fall_speed * dt + (grounded ? COLL_STEP : 0.0f)) };
                coll_trace_t t;
                PERF_ADD(trace_player);PROFILE_JOB(FP_PHYSICS, coll_trace_body_height(feet, end,head, &t));
                body_devices_clip(feet, end, head, &t);   /* a machine under the feet is a floor (the extended a30 bridge); one overhead stops a jump */
                feet[2] += (end[2] - feet[2]) * t.fraction;
                grounded = t.fraction < 1.0f && t.normal[2] >= 0.7f;
                float impact = fall_speed;   /* wu/s downwards on touching the floor: bipeds.c landing_velocity */
                if (t.fraction < 1.0f)
                    fall_speed = 0;
                if (!was_grounded && grounded && !cinema_mode) {
                    float floor_feet[3] = { feet[0], feet[1], feet[2] - COLL_RADIUS };
                    footstep_player_land(impact, floor_feet);
                }
                }
                cam[0] = feet[0]; cam[1] = feet[1]; cam[2] = feet[2] + eye;
            } else if (walk_mode) {
                /* no collision file: eye 0.55 wu (~1.7 m) above the highest floor under the camera */
                float flat2 = shz_vec2_magnitude_sqr(shz_vec2_init(fwd_axis[0], fwd_axis[1]));
                if (flat2 > 0.0001f) {
                    float inv_flat = shz_inv_sqrtf(flat2);
                    cam[0] += fwd_axis[0] * inv_flat * fwd + right_axis[0] * strafe;
                    cam[1] += fwd_axis[1] * inv_flat * fwd + right_axis[1] * strafe;
                }
                float floor_z = floor_below(cam[0], cam[1], cam[2] + 0.3f);
                if (floor_z > -1e29f) {
                    float target = floor_z + 0.55f;
                    fall_speed = cam[2] > target + 0.02f ? fall_speed + 3.2f * dt : 0;
                    cam[2] -= fall_speed * dt;
                    if (cam[2] < target) cam[2] = target;   /* also steps up stairs and ramps */
                }
            } else {
                for (int k = 0; k < 3; k++)
                    cam[k] += fwd_axis[k] * fwd + right_axis[k] * strafe;
                cam[2] += lift * speed;
                fall_speed = 0;
                grounded = 0;
            }
            previous = st->buttons;
        }
after_input:
        static int was_walking;
        set_camera();
        update_placement_anims(dt);
        if (walk_mode && player_vehicle<0 && (!campaign_mode || (campaign_armed && !gameplay.player.dead))) {
            if(campaign_mode && campaign_armed) {
                float peek_feet[3]={cam[0],cam[1],cam[2]-coll_eye_offset(player_head)-COLL_RADIUS};
                gameplay_collected_t kit;
                wall_kit=gameplay_wall_kit(&gameplay,peek_feet,0,&kit,&combat_world);
            } else wall_kit=0;
            int mag_before = weapon.mag;
            int fire_held = (co.held >> ACT_FIRE) & 1u;
            hud_trigger = fire_held;
            /* player_aim_projectile (aim_assist.c:542): the shot bends toward the autoaim target, within the deviation cone */
            float fire_dir[3] = { fwd_axis[0], fwd_axis[1], fwd_axis[2] };
            if (campaign_mode && fire_held && weapon.cooldown <= 0 && (weapon.mag > 0 || weapon_mag_capacity(&weapon) == 0) && weapon.reload_t <= 0 && aim_tags_load() == 0) {
                const aim_weapon_t *aw = aim_tags_weapon(weapon.kind);
                aim_params_t ap;
                if (aw && aim_parameters(aw, zoom_level, &ap)) {
                    aim_has = aim_find_c(&gameplay, aim_tags_control(), &ap, cam, fwd_axis, &combat_world, &aim_cur);
                    if (aim_has) {
                        float end[3] = { cam[0] + fwd_axis[0] * 128.0f, cam[1] + fwd_axis[1] * 128.0f, cam[2] + fwd_axis[2] * 128.0f };
                        float frac = world_trace(NULL, cam, end, 0.0f), hit[3];
                        for (int k = 0; k < 3; k++) hit[k] = cam[k] + (end[k] - cam[k]) * frac;
                        aim_projectile(&ap, &aim_cur, cam, fwd_axis, hit, fire_dir);
                    }
                }
            }
            if(campaign_mode && god_mode) {
                gameplay.player.health=gameplay.player.shield=100.0f;
                gameplay.player.dead=0;
                weapon_refill(&weapon);   /* every carried weapon full (the player holds two); god mode no longer adds a rifle */
            }
            int ev = weapon_update(&weapon, dt, fire_held, reload_command(((co.held >> ACT_RELOAD) & 1) && vehicle_offer.result<VEH_ACT_ENTER_VEHICLE && control_offer<0 && !control_latch && !wall_kit, dt), cam, fire_dir);
            int melee_ev = weapon_melee_update(&weapon, dt);
            if (melee_ev & WPN_MELEE_SOUND) { uint32_t swing = weapon_melee(weapon.kind)->anim_sound; if (swing != WPN_NONE) sfx_play(swing, 200, 128); }
            if (melee_ev & WPN_MELEE_HIT) player_melee_blow();
            if (ev & (WPN_EV_FIRE | WPN_EV_FIRE2)) {
                if (weapon_fire_sound(&weapon)!=WPN_NONE) sfx_play(weapon_fire_sound(&weapon),220,128);
                float muzzle[3];   /* barrel tip of the first-person gun */
                for (int k = 0; k < 3; k++)
                    muzzle[k] = cam[k] + fwd_axis[k] * 0.5f + right_axis[k] * 0.10f - up_axis[k] * 0.06f;
                fx_muzzle(&fx_pool, muzzle, !weapon_hitscan(&weapon));
                if(campaign_mode) fire_player_shot(fire_dir);
                else if (ev & WPN_EV_HIT) {
                    const wpn_impact *im = &weapon.impacts[(weapon.next_impact + WPN_IMPACTS - 1) % WPN_IMPACTS];
                    fx_impact(&fx_pool, im->pos, im->normal);
                }
            }
            /* player_control_unzoom (players.c:4338): a reload, a hit on the player, a grenade throw, a pickup or swap and a weapon
             * switch end the zoom (the last three where they happen) */
            static uint32_t zoom_serial;
            if ((ev & WPN_EV_RELOAD) || gameplay.player.hit_serial != zoom_serial) zoom_level = -1;
            zoom_serial = gameplay.player.hit_serial;
            if ((ev & WPN_EV_DRY) && weapon_empty_sound(&weapon)!=WPN_NONE) sfx_play(weapon_empty_sound(&weapon), 200, 128);   /* the trigger's empty effect */
            if ((ev & WPN_EV_CHARGING) && weapon_charge_sound(weapon.kind)!=WPN_NONE) sfx_play(weapon_charge_sound(weapon.kind), 200, 128);   /* v6: the charge begins (the plasma pistol's charging lsnd start; its loop needs a loop voice: not played, docs/WEAPON_AUDIT.md) */
            if ((ev & WPN_EV_RELOAD) && weapon_reload_sound(&weapon)!=WPN_NONE) sfx_play(weapon_reload_sound(&weapon),200,128);
            PROFILE_JOB(FP_ANIMATION, viewmodel_update(dt, ev, mag_before, !was_walking));
        }
        PROFILE_JOB(FP_FX, FX_TIMED(4, att_update(dt)));   /* attachment emitters (CE fidelity plan B1): new particles, then the pool moves */
        PROFILE_JOB(FP_FX, FX_TIMED(0, fx_update(&fx_pool, dt)));
        update_tracers(dt);
        rumble_update(dt);
        was_walking = walk_mode;
        airborne = walk_mode && !grounded;
        air_time = airborne ? air_time + dt : 0.0f;
        if(!cinema_mode) {   /* footsteps (docs/AUDIO.md): the listener, the live clips' clock and the player's 30 Hz foot clock; none in a cutscene */
            footstep_player_t foot;
            memset(&foot,0,sizeof(foot));
            foot.feet[0]=cam[0];foot.feet[1]=cam[1];foot.feet[2]=cam[2]-coll_eye_offset(campaign_mode ? player_head : COLL_HEAD)-COLL_RADIUS;
            foot.throttle[0]=throttle_forward;foot.throttle[1]=throttle_left;
            foot.grounded=walk_mode && grounded && player_vehicle<0;   /* a seated Chief has no footsteps */
            foot.crouched=campaign_mode && gameplay.player.crouched;
            foot.armed=!campaign_mode || campaign_armed;
            foot.dead=campaign_mode && gameplay.player.dead;
            footstep_frame(dt,cam,fwd_axis,right_axis);
            footstep_player_update(dt,&foot);
        }
        if(campaign_mode) {
            player_fall=fall_speed;player_grounded=grounded;
            float feet[3]={cam[0],cam[1],cam[2]-coll_eye_offset(player_head)-COLL_RADIUS};
            {   /* OpenCE order: devices tick, then the pose follows (collision sees this frame's panels), then script state reads them */
                device_biped_t list[1+GP_MAX_ACTORS];unsigned listed=0;
                memcpy(list[0].centre,feet,12);list[0].radius=DEVICE_BIPED_RADIUS;list[0].enemy=0;listed++;
                for(int i=0;i<GP_MAX_ACTORS;i++) {
                    const gameplay_actor_t *a=&gameplay.actors[i];
                    if(!a->occupied || a->state==GP_DEAD) continue;
                    memcpy(list[listed].centre,a->pos,12);list[listed].radius=DEVICE_BIPED_RADIUS;
                    list[listed].enemy=(uint8_t)faction_hostile_to_player(a->faction);listed++;   /* device_machines.c:259 !game_team_is_enemy(_game_team_player, unit owner team) */
                }
                PROFILE_JOB(FP_PHYSICS, devices_update(&devices,dt,list,listed));
                devices_refresh_poses(0);
                for(unsigned i=0;i<DEVICE_NAMES;i++) if(devices.dev[i].valid) {
                    campaign.state.door_position[i]=devices.dev[i].position;campaign.state.door_power[i]=devices.dev[i].power;
                }
            }
            gameplay.player.invulnerable=god_mode || !campaign_armed;
            gameplay.player.god_mode=(uint8_t)god_mode;
            PROFILE_JOB(FP_PHYSICS, vehicles_frame(dt,feet));   /* P-B3, vehicles spec D11: after the devices, before gameplay_update */
            PROFILE_JOB(FP_AI, ai_frame(dt));
            PROFILE_JOB(FP_AI, gameplay_update(&gameplay,dt,feet,&combat_world));
            PROFILE_JOB(FP_AI, carrier_burst_flush());   /* the infection forms of the carriers that burst in this update */
            PROFILE_JOB(FP_PHYSICS, actor_settle());   /* the actors in the air that did not walk: gravity (OpenCE steps every biped's physics every tick) */
            for(int i=0;i<GP_MAX_PROJECTILES;i++) {   /* a rocket leaves a smoke trail: one puff every other tick (the exhaust contrail, W7) */
                const gameplay_projectile_t *pr=&gameplay.projectiles[i];const wpn_projectile_def_t *pd=pr->active ? weapon_projectile(pr->def) : NULL;
                if(pd && pd->render_class==WPN_RENDER_MODEL && pd->area_cutoff>0 && !(pr->flags&GP_PF_ATTACHED) && (gameplay.tick+i)%2==0) fx_trail(&fx_pool,pr->pos);
            }
            /* OpenCE ai_scripting_strength reads encounter body vitality, not
             * just living count. Keep the script ledger current before its
             * next predicate evaluation; suspended actors retain last value. */
            for(int i=0;i<GP_MAX_ACTORS;i++) {
                const gameplay_actor_t *a=&gameplay.actors[i];
                if(a->occupied && a->id<campaign.spawn_count)
                    campaign_set_body_vitality(&campaign,a->id,gameplay_actor_body_vitality(a));
            }
            gameplay_collected_t pickup;
            gameplay_inventory_room_t room;
            for(unsigned k=0;k<WPN_TYPES;k++) {
                room.ammo[k]=weapon_ammo_room(&weapon,k);room.weapon[k]=weapon_can_autopick(&weapon,k) ? weapon_pickup_room(&weapon,k) : 0;
                room.carried[k]=(uint8_t)weapon_has(&weapon,k);
            }
            if(campaign_armed && player_vehicle<0 && gameplay_collect_inventory(&gameplay,feet,&room,&pickup,&combat_world)) {
                {   /* hud_add_item_message: hud_item_messages strings of the picked up item */
                    int ticks=(int)(timer_ms_gettime64()*30/1000),amount=(int)pickup.amount;
                    /* the item's hud_message_index (weapons.bin): weapons their own, ammo its weapon's + 1 (hud.c:757). Health 36,
                     * over shield 38, frag 2 / plasma 40 (+1 for several) are the a10 equipment tags' indices. */
                    unsigned k=pickup.kind;
                    if(k>=GP_PICKUP_GRENADE && k<GP_PICKUP_WEAPON) {
                        gameplay.player.grenade_type=(uint8_t)(k-GP_PICKUP_GRENADE);
                        const wpn_grenade_def_t *gd=weapon_grenade(k-GP_PICKUP_GRENADE);
                        if(gd && gd->pickup_sound!=WPN_NONE) sfx_play(gd->pickup_sound,220,128);   /* equipment.c:64 equipment_handle_pickup: unspatialized, volume 1 */
                    }   /* unit_add_grenade_type_to_inventory selects the picked type */
                    if(k>=GP_PICKUP_AMMO) hud_game_item(weapon_def(k-GP_PICKUP_AMMO)->pickup_message+1,amount,ticks);
                    else if(k>=GP_PICKUP_WEAPON) hud_game_item(weapon_def(k-GP_PICKUP_WEAPON)->pickup_message,0,ticks);
                    else if(k>=GP_PICKUP_GRENADE) hud_game_item((k==GP_PICKUP_GRENADE?2:40)+(amount>1),amount,ticks);
                    else hud_game_item(k==GP_PICKUP_HEALTH?36:38,0,ticks);
                }
                if(pickup.kind>=GP_PICKUP_AMMO) weapon_add_ammo(&weapon,pickup.kind-GP_PICKUP_AMMO,pickup.amount);
                else if(pickup.kind>=GP_PICKUP_WEAPON) take_weapon_pickup(&pickup);
            }
            vehicle_offer_update(dt,feet);   /* players.c player_examine_nearby_objects: the seat on offer first, it outranks the weapon actions */
            control_offer_update();          /* ... and a control (touch_device) outranks the seat */
            update_weapon_swap(feet);
            wall_kit=0;
            if(vehicle_offer.result<VEH_ACT_ENTER_VEHICLE && control_offer<0 && swap_slot<0 && campaign_armed && player_vehicle<0) {
                gameplay_collected_t kit;
                if(gameplay_wall_kit(&gameplay,feet,0,&kit,&combat_world)) {
                    wall_kit=1;
                    hud_game_swap_prompt(kit.kind==GP_PICKUP_HEALTH?36:38);   /* Press/hold action: OpenCE X / _button_action_reload */
                    if((co.pressed>>ACT_RELOAD)&1) {
                        if(gameplay_wall_kit(&gameplay,feet,1,&kit,&combat_world)) {
                            int ticks=(int)(timer_ms_gettime64()*30/1000);
                            hud_game_item(kit.kind==GP_PICKUP_HEALTH?36:38,0,ticks);
                        }
                    }
                }
            }
            /* main.c:2169 main_lost_map_private / main_death_timer_expired: 92 GAME ticks after the death (gameplay.tick, started by player_died
             * on the death tick, never real seconds) the game state reverts: status 5 restores the checkpoint, or resets the map when none
             * was saved (level_campaign), never a no-op. A pause extends it (advance 0; the modal pause never ticks the game anyway). */
            if(gameplay.player.dead) {
                death_timer_start(&death_clock,gameplay.tick);   /* no-op once player_died started it */
                if(death_timer_expired(&death_clock,gameplay.tick,!pause_active)) { paused=5;break; }
            }
            /* OpenCE keeps the world running while the player is dead (game.c:330-403 game_tick has no death gate): scripts, encounters and
             * the AI go on. The old port skipped them (a departure, removed). Autosave stays blocked: game_safe_to_save is false while any
             * player is dead (game.c:533, players.c:965 any_player_is_dead). */
            PROFILE_JOB(FP_SCRIPT, campaign_step(dt,cam));
            int transition;PROFILE_JOB(FP_SCRIPT, transition=campaign_events(dt));
            if(!gameplay.player.dead) autosave_frame(dt);
            fall_speed=player_fall;grounded=player_grounded;
            if(transition) { paused=transition;break; }
            if(campaign.state.status==CAMP_FAILED) { paused=-1;break; }
            /* every 8th tick: the test used to be (tick&7)==0 once per frame, which skips the multiple when a slow frame steps 2-3 ticks and
             * runs twice when a fast frame stays on it. Run once per 8-tick block instead (a tick that went backwards, a restart, runs at once). */
            static uint32_t populate_last=0xFFFFFFF8u;
            if(gameplay.tick-populate_last>=8u) { populate_last=gameplay.tick&~7u;PROFILE_JOB(FP_ACTORS, populate_actors());PROFILE_JOB(FP_ACTORS, populate_pickups()); }
            PROFILE_JOB(FP_ACTORS, sync_actor_models());
            if(!cinema_mode) PROFILE_JOB(FP_AUDIO, actor_footsteps());
            if(loading_error) { paused=-1;break; }
            PROFILE_JOB(FP_AUDIO, campaign_voice_poll());
            PROFILE_JOB(FP_AUDIO, voice_frame());
        } else PROFILE_JOB(FP_AUDIO, audio_poll());
        PROFILE_JOB(FP_AUDIO, ambient_frame(dt));
        PROFILE_JOB(FP_AUDIO, vehicle_sound_frame(dt));
        PROFILE_JOB(FP_FX, matfx_frame_update(dt));   /* material effects: this frame's foot and tyre slip events into the fx pool */
        if(campaign_mode) dead_camera_frame(dt);   /* M4: after the body's pose this frame (sync_actor_models), real seconds; render() draws from it */
        if(campaign_mode) chase_camera_frame(dt);  /* P-B4: the chase view and its ease to and from the first person view, real seconds; render() draws from it */
        render();
    }
    memcpy(saved_cam, cam, sizeof(cam)); saved_yaw = yaw; saved_pitch = pitch;
cleanup:
    player_death_reset();   /* M4: the level is left (a revert, a BSP change, the menu): no dead camera or revert clock carries over */
    rumble_clear();
    rumble_shutdown();
    render_drain();
    vmu_screens_clear();
    aivox_shutdown(&aivox);   /* before sfx_shutdown: the voices it started play out of clips that unload */
    footstep_free();   /* before sfx_shutdown: the clips it started are gone with it */
    matfx_free();
    ambient_shutdown();   /* its loops hold channels snd_sfx_stop_all skips and play out of the clips sfx_shutdown unloads */
    vehsound_shutdown();  /* so do the vehicles' */
    sfx_shutdown();
    if(campaign_mode && paused!=1) gameplay_clear_actors(&gameplay);
    unload_assets();
    hud_shutdown();
    menu_pvr_start();
    return paused;
}

/* Lazily fetch scene-created actors at script boundaries. No gameplay frame
 * loads models; a cinematic loading boundary may deliberately pause its clock. */
/* OpenCE objects.c object_attach_to_marker / object_compute_node_matrices_recursive:
 * parent world node * marker alignment. Resolve parents first, even after actor
 * destroy/swap reorders the timeline array. Parent animation remains live. */
static int cinematic_mount(const cinematic_frame_t *frame,unsigned i,uint8_t state[]) {
    if(state[i]==2) return 0;
    if(state[i]==1) return -1;
    state[i]=1;
    const cinematic_actor_t *a=&frame->actors[i];
    if(a->parent_object!=UINT32_MAX) {
        unsigned j=0;
        while(j<frame->actor_count && frame->actors[j].object_index!=a->parent_object) j++;
        if(j<frame->actor_count) {
            if(cinematic_mount(frame,j,state)<0) return -1;
            placement_t *p=&placements[static_placement_count+i];
            const placement_t *parent=&placements[static_placement_count+j];
            const model_t *m=&models[parent->model];
            int node=(int)a->attachment[7];
            anim_mat_t place,local,node_world,aligned,result;
            /* placement r is row-major, anim_mat_t is column-major: transpose the layout, then scale */
            shz_mat3x3_t *place_axes=(shz_mat3x3_t *)place.elem;
            shz_mat3x3_transpose((const shz_mat3x3_t *)parent->r,place_axes);
            shz_mat3x3_scale(place_axes,place_axes,parent->scale);
            memcpy(place.elem+9,parent->pos,12);
            anim_mat_identity(&node_world);
            if(node>=0) {
                if(node>=m->nodes) return -1;
                anim_mat_t bind[ANIM_MAX_NODES];
                for(unsigned k=0;k<m->nodes;k++) {
                    const uint8_t *n=m->data+m->off[0]+44*k;
                    int16_t ancestor;memcpy(&ancestor,n,2);
                    float q[4],t[3];memcpy(t,n+8,12);memcpy(q,n+20,16);
                    anim_mat_from(q,t,&local);
                    if(ancestor>=0 && ancestor<(int)k) anim_mat_mul(&bind[ancestor],&local,&bind[k]);
                    else bind[k]=local;
                }
                node_world=bind[node];
                if(parent->anim.anim>=0 && (parent->cinema_anim?m->cinema_rig!=NULL:m->rig && m->graph)) {
                    anim_mat_t skin[ANIM_MAX_NODES];
                    PROFILE_JOB(FP_ANIMATION, pose_placement(m,&parent->anim,parent->cinema_anim,parent->mouth_aperture,skin));
                    anim_mat_mul(&skin[node],&bind[node],&node_world);
                }
            }
            anim_mat_from(a->attachment+3,a->attachment,&local);
            anim_mat_mul(&node_world,&local,&aligned);
            anim_mat_mul(&place,&aligned,&result);
            memcpy(p->pos,result.elem+9,12);
            float scale=parent->scale;
            if(scale<=0) scale=1;
            shz_mat3x3_transpose((const shz_mat3x3_t *)result.elem,(shz_mat3x3_t *)p->r);
            shz_mat3x3_scale((shz_mat3x3_t *)p->r,(const shz_mat3x3_t *)p->r,shz_invf(scale));
            p->scale*=parent->scale;
            float pitch=shz_asinf(fmaxf(-1,fminf(1,-p->r[6])));
            float yaw=shz_atan2f(p->r[3],p->r[0]),roll=shz_atan2f(p->r[7],p->r[8]);
            cinematic_actor_pose(a->object_index,p->pos,yaw,pitch,roll);
        }
    }
    state[i]=2;
    return 0;
}

/* The idle of a biped's own stand weapon class (units.c:8151 unit_set_or_test_seat_and_weapon_label with unit_get_current_weapon_label :10163):
 * the class of the weapon it holds (the actor CINEMATIC_HELD_BASE + its index, build_cinematics.py attach_held_weapons), "unarmed" without one.
 * A model whose graph has no such row (anims.pak DCWC) keeps its default idle, which prefers the pistol class. */
static int cinematic_stance_idle(const cinematic_frame_t *frame,const cinematic_actor_t *a,const model_t *m) {
    if(a->kind!=1 || !m->graph) return m->idle;
    unsigned k=WPN_TYPES;
    for(uint32_t j=0;j<frame->actor_count;j++) {
        if(frame->actors[j].object_index!=CINEMATIC_HELD_BASE+a->object_index) continue;
        for(unsigned w=0;w<WPN_TYPES;w++) {
            const wpn_def_t *d=weapon_def(w);
            if(d->tag!=WPN_NONE && d->model_tag==frame->actors[j].model_tag) { k=w;break; }
        }
        break;
    }
    return m->stance_idle[k]>=0 ? m->stance_idle[k] : m->idle;
}

#define CINEMATIC_FLOOR_RISE 1.0f   /* wu above and below a path actor that the floor snap looks */
#define CINEMATIC_FLOOR_DROP 1.0f
static int cinematic_models(const cinematic_frame_t *frame) {
    if(!models || !placements || !placement_order) return -1;
    placement_count=static_placement_count;
    for(uint32_t i=0;i<frame->actor_count;i++) {
        const cinematic_actor_t *a=&frame->actors[i];unsigned model=model_count;
        for(unsigned j=0;j<model_count;j++) if(models[j].tag==a->model_tag) { model=j;break; }
        if(model==model_count || placement_count>=placement_capacity) return -1;
        placement_t *p=&placements[placement_count++];memset(p,0,sizeof(*p));
        p->model=(uint16_t)model;p->device=p->actor=-1;p->scale=a->scale;
        p->kind=(uint8_t)a->kind;p->variant=a->variant;p->movie_star=a->movie_star;
        p->non_speaking=a->non_speaking;p->lod=a->lod;   /* OP_LOD: the dce-map-editor per-actor LOD */
        p->hidden=a->hidden;   /* OP_HIDE: posed and mounted (it may carry children), never drawn */
        p->mouth_aperture=a->mouth_aperture;
        /* a card request the model could not satisfy was degraded to its mesh at load (resolve_card_requests) */
        p->representation=(uint8_t)impostor_card_representation(a->representation,models[model].card_degraded?IMPOSTOR_CARD_DEGRADE:IMPOSTOR_CARD_OK);
        memcpy(p->pos,a->position,12);rotation(a->yaw+a->offset[3],a->pitch,a->roll,p->r);   /* OP_OFFSET yaw: Rz about world up, outermost */
        if(a->path>=0 && coll_loaded()) {   /* a baked path has no height (x, y, yaw only): the unit follows the floor, as a biped under recorded control does */
            float top[3]={p->pos[0],p->pos[1],p->pos[2]+CINEMATIC_FLOOR_RISE},bottom[3]={p->pos[0],p->pos[1],p->pos[2]-CINEMATIC_FLOOR_DROP};
            coll_trace_t ft;
            if(coll_trace(top,bottom,0.0f,&ft) && ft.fraction<1.0f && ft.normal[2]>=0.7f)
                p->pos[2]=top[2]-(CINEMATIC_FLOOR_RISE+CINEMATIC_FLOOR_DROP)*ft.fraction;
        }
        int locomotion = a->animation_index < 0 && a->locomotion_clip && models[model].graph ? anim_find(&models[model].graph->set, a->locomotion_clip) : -1;
        if (locomotion >= 0) {   /* a biped under a recorded unit control: its own walk, run or turn clip at the baked frame */
            p->anim.anim = locomotion;
            int frames = anim_frame_count(&models[model].graph->set, locomotion);
            p->anim.t = a->locomotion_frame < (float)(frames - 1) ? a->locomotion_frame : (float)(frames > 0 ? frames - 1 : 0);
            p->anim.looping = 0;
        } else if (a->animation_index >= 0 && models[model].cinema_rig &&
            a->animation_index < models[model].cinema_set.anim_count) {
            p->cinema_anim = 1;
            p->anim.anim = a->animation_index;
            p->anim.t = (frame->elapsed - a->animation_start) * ANIM_FPS;
            if (p->anim.t < 0) p->anim.t = 0;
            int frames = anim_frame_count(&models[model].cinema_set, p->anim.anim);
            if (frames > 0 && p->anim.t > frames - 1) p->anim.t = (float)(frames - 1);
        } else {
            p->anim.anim = cinematic_stance_idle(frame,a,&models[model]);
        }
        if(p->anim.anim>=0 && !p->cinema_anim && locomotion<0) {
            int frames=anim_frame_count(&models[model].graph->set,p->anim.anim);
            p->anim.looping=1;p->anim.t=frames>0?(float)(((unsigned)(frame->elapsed*30))%(unsigned)frames):0;
        }
        /* Cinematic draw_models bypasses cluster reach; do not rebuild unused masks. */
        p->cluster=-1;
        for(unsigned j=0;j<static_placement_count;j++) if(placements[j].model==model) {
            float dx=placements[j].pos[0]-p->pos[0],dy=placements[j].pos[1]-p->pos[1],dz=placements[j].pos[2]-p->pos[2];
            if(dx*dx+dy*dy+dz*dz<.01f) placements[j].hidden=1;
        }
        /* dce-map-editor OP_OFFSET (Dreamcast departure): after the floor snap and the static-prop match above, both of which
         * compare the unmoved position; cinematic_mount below carries every child of this actor with the offset pose */
        p->pos[0]+=a->offset[0];p->pos[1]+=a->offset[1];p->pos[2]+=a->offset[2];
    }
    uint8_t state[CINEMATIC_MAX_ACTORS]={0};
    for(unsigned i=0;i<frame->actor_count;i++) if(cinematic_mount(frame,i,state)<0) return -1;
    return 0;
}

/* Preload only this scene's original animation clips before its music starts.
 * The pack groups graph blobs by scene; later BSP changes only bind a model
 * to bytes already in RAM, with no extra GD-ROM open or read mid-cutscene. */
static uint8_t *scene_anim_data;
static uint32_t *scene_anim_index, scene_anim_count, scene_anim_base, scene_anim_bytes;

static void close_scene_animations(void) {
    free(scene_anim_data); free(scene_anim_index);
    scene_anim_data = NULL; scene_anim_index = NULL;
    scene_anim_count = scene_anim_base = scene_anim_bytes = 0;
}

static void open_scene_animations(unsigned scene) {
    close_scene_animations();
    loading_show("Opening cutscene animation index", "cinematic_anims.pak");
    FILE *f = fopen(map_file("campaign/cinematic_anims.pak"), "rb");
    uint32_t head[2], *table = NULL;
    if (!f) return;
    if (!read_at(f, 0, head, sizeof(head)) || memcmp(head, "DCAP", 4) ||
        head[1] > 128 || !(table = malloc((size_t)head[1] * 12 + 4)) ||
        !read_at(f, 8, table, (size_t)head[1] * 12)) goto done;
    uint32_t first = UINT32_MAX, end = 0;
    if (fseek(f, 0, SEEK_END)) goto done;
    long length = ftell(f);
    if (length < 0) goto done;
    for (uint32_t j = 0; j < head[1]; j++) {
        uint32_t key = table[j * 3], off = table[j * 3 + 1], size = table[j * 3 + 2];
        if (key >> 16 != scene) continue;
        if (size < 64 || size > 512 * 1024 || off > (uint32_t)length ||
            size > (uint32_t)length - off) goto done;
        if (off < first) first = off;
        if (off + size > end) end = off + size;
    }
    if (first == UINT32_MAX || end <= first) goto done;
    uint32_t bytes = end - first;
    scene_anim_data = memalign(32, (bytes + 31) & ~31u);
    if (!scene_anim_data) goto done;
    loading_show("Preloading cutscene animation", "cinematic_anims.pak");
    if (!loading_read(f, first, scene_anim_data, bytes)) {
        free(scene_anim_data); scene_anim_data = NULL;
        goto done;
    }
    scene_anim_index = table; table = NULL;
    scene_anim_count = head[1]; scene_anim_base = first; scene_anim_bytes = bytes;
done:
    free(table);
    fclose(f);
}

static void preload_scene_animations(unsigned scene) {
    if (!scene_anim_data || !scene_anim_index) return;
    for (uint32_t i = 0; i < model_count; i++) {
        model_t *m = &models[i];
        if (m->cinema_blob || m->nodes > ANIM_MAX_NODES) continue;
        uint32_t key = (scene << 16) | m->tag;
        for (uint32_t j = 0; j < scene_anim_count; j++) {
            if (scene_anim_index[j * 3] != key) continue;
            uint32_t offset = scene_anim_index[j * 3 + 1], size = scene_anim_index[j * 3 + 2];
            if (offset < scene_anim_base || offset - scene_anim_base > scene_anim_bytes ||
                size > scene_anim_bytes - (offset - scene_anim_base)) break;
            uint8_t *blob = scene_anim_data + offset - scene_anim_base;
            rig_t *rig = malloc(sizeof(*rig));
            if (rig && anim_set_init(&m->cinema_set, blob, size) == 0 &&
                m->cinema_set.node_count == m->nodes &&
                rig_init(rig, m->data + m->off[0], m->nodes, NULL) == 0) {
                m->cinema_blob = blob;
                m->cinema_crc = impostor_crc32(blob, size);
                m->cinema_rig = rig;
            } else {
                free(rig);
                memset(&m->cinema_set, 0, sizeof(m->cinema_set));
                printf("Cinematic animation unavailable for model %lu\n", (unsigned long)m->tag);
            }
            break;
        }
    }
}

static int preload_scene_model_data(unsigned scene,unsigned bsp) {
    uint32_t tags[CINEMATIC_MAX_ACTORS];
    size_t count=cinematic_model_tags(scene,bsp,tags,CINEMATIC_MAX_ACTORS);
    if(!count) return 0;
    if (!model_pak || !model_index) return -1;
    const uint32_t *table = model_index;
    uint32_t mcount = model_index_count;
    int failed=0;
    for(size_t i=0;i<count;i++) {
        unsigned j=0;
        for(;j<model_count;j++) if(models[j].tag==tags[i]) break;
        if(j<model_count) continue;
        for(j=0;j<mcount && table[j*3]!=tags[i];j++);
        if(j==mcount) { failed=1;break; }
        char fallback[32];
        const char *name=asset_tag_name(tags[i]);
        if(!name) { snprintf(fallback,sizeof(fallback),"model tag %lu",(unsigned long)tags[i]);name=fallback; }
        loading_show("Loading scene actor",name);
        if(!load_slot(model_pak,table,j,tags[i])) { failed=1;break; }
    }
    if(failed) return -1;
    preload_scene_animations(scene);
    return 0;
}

/* Mesh textures may stay unloaded only when the model's card is resident (static atlas and every clip) and no other
 * actor of the model draws its mesh. Residency and the mixed card + mesh case are impostor_card_mesh_skippable. */
static int cinematic_card_complete(const model_t *m) {
    if (!cinema_mode) return 0;
    impostor_card_state_t state = model_card_state(m);
    return impostor_card_mesh_skippable(&state);
}

static void preload_model_textures(int heroes_only) {
    for(uint32_t i=0;i<model_count;i++) {
      if (cinema_mode && models[i].cinema_invisible) continue;   /* every actor and .pl row of it is hidden in this cutscene BSP */
      /* a weapon only actors hold is drawn as its card: no mesh textures unless a pickup of it lies in this BSP */
      if (!cinema_mode && models[i].held_card && !models[i].placement_mesh && !models[i].placement_card) continue;
      if (heroes_only && (!(models[i].character || models[i].hero || models[i].movie_star_model ||
                            model_mesh_requested(&models[i])) ||
                          (model_card_requested(&models[i]) && !model_mesh_requested(&models[i])))) continue;
      if (!heroes_only && cinema_mode && !models[i].hero && !models[i].movie_star_model && !models[i].card_degraded &&
          !model_mesh_requested(&models[i]) && models[i].card_only) continue;
      if (!heroes_only && cinematic_card_complete(&models[i])) continue;
      for(unsigned slot=0;slot<3u*models[i].shaders;slot++) {   /* base textures, then the DCMD v2 detail layers, then the reflection sphere maps (the levels env_resident_level draws) */
        unsigned shader=slot%models[i].shaders;
        int entry=slot<models[i].shaders ? models[i].tex[shader] :
                  slot<2u*models[i].shaders ? (models[i].detail ? models[i].detail[shader].tex : -1) :
                  models[i].env ? env_texture(&models[i].env[shader], env_resident_level()) : -1;
        if(entry<0 || textures[entry].tried) continue;
        char fallback[32];
        const char *name=asset_tag_name(entries[entry].tag);
        if(!name) { snprintf(fallback,sizeof(fallback),"texture tag %lu",(unsigned long)entries[entry].tag);name=fallback; }
        loading_show("Loading actor texture",name);
        texture_for_scope(entry, models[i].character && slot<models[i].shaders ? TEXCAP_SCOPE_ACTOR : TEXCAP_SCOPE_NONE);
        if(slot<models[i].shaders) textures[entry].shrink_ok=1;
      }
    }
}

static int preload_scene_models(unsigned scene,unsigned bsp) {
    if (preload_scene_model_data(scene, bsp) < 0) return -1;
    if(max_part_vertices>max_chunk_vertices) {
        free(xf);free(xf_out);free(xf_argb);free(xf_scr);max_chunk_vertices=max_part_vertices;
        xf=memalign(32,(size_t)max_chunk_vertices*XF_STRIDE*sizeof(float));xf_out=malloc(max_chunk_vertices);
        xf_argb=memalign(32,(size_t)max_chunk_vertices*sizeof(uint32_t));
        xf_scr=memalign(32,(size_t)max_chunk_vertices*4*sizeof(float));
        if(!xf || !xf_out || !xf_argb || !xf_scr) return -1;
    }
    loading_textures=1;
    if (cinema_mode) {
        uint32_t actor_tags[CINEMATIC_MAX_ACTORS];
        size_t actor_count=cinematic_model_tags(scene,bsp,actor_tags,CINEMATIC_MAX_ACTORS);
        cinematic_model_use_t uses[CINEMATIC_MAX_ACTORS];
        size_t use_count=cinematic_model_uses(scene,bsp,uses,CINEMATIC_MAX_ACTORS);
        uint32_t stars[CINEMATIC_MAX_ACTORS];
        size_t star_count=cinematic_movie_star_models(scene,stars,CINEMATIC_MAX_ACTORS);
        for (uint32_t i=0;i<model_count;i++) {
            models[i].cinematic_card_requested=0;
            models[i].cinematic_mesh_requested=0;
            models[i].card_degraded=0;
            models[i].cinema_invisible=0;
        }
        /* cinema_invisible: bit 0 some hidden actor or .pl row of the model, bit 1 some drawn one; only bit 0 alone stays set */
        for (uint32_t k=0;k<static_placement_count;k++)
            models[placements[k].model].cinema_invisible|=placements[k].hidden?1u:2u;
        for (size_t j=0;j<use_count;j++)
            for (uint32_t i=0;i<model_count;i++)
                if (models[i].tag==uses[j].tag)
                    models[i].cinema_invisible|=(uses[j].flags&(CINEMATIC_USE_CARD|CINEMATIC_USE_MESH))?2u:
                                                (uses[j].flags&CINEMATIC_USE_HIDDEN)?1u:0u;
        for (uint32_t i=0;i<model_count;i++) models[i].cinema_invisible=models[i].cinema_invisible==1;
        for (uint32_t i=0;i<model_count;i++) {
            for(size_t j=0;j<actor_count;j++)
                if(models[i].tag==actor_tags[j]) models[i].scene_actor_model=1;
            for(size_t j=0;j<star_count;j++)
                if(models[i].tag==stars[j]) models[i].movie_star_model=1;
            for(size_t j=0;j<use_count;j++) {
                if(models[i].tag!=uses[j].tag) continue;
                if(uses[j].flags&CINEMATIC_USE_CARD) models[i].cinematic_card_requested=1;
                if(uses[j].flags&CINEMATIC_USE_MESH) models[i].cinematic_mesh_requested=1;
            }
        }
        /* Mesh actors (every actor without a card request) get their
         * textures VRAM before card-only uploads. */
        preload_model_textures(1);
        /* Earlier shots may have lacked free VRAM. Retry misses after the BSP texture sweep. */
        for (uint32_t i = 0; i < model_count; i++) {
            if (!models[i].card_mem) models[i].card_tried = 0;
            models[i].motion_tried = 0;
        }
        load_cards();
        resolve_card_requests();
        printf("Cinematic cards: %lu KB atlas, %lu KB VRAM free\n",
               (unsigned long)(card_vram / 1024), (unsigned long)(pvr_mem_available() / 1024));
    }
    preload_model_textures(0);
    if (!cinema_mode) { load_cards(); resolve_card_requests(); }
    loading_textures=0;
    return 0;
}

static int play_campaign_scene(unsigned scene,const video_t *video) {
    static const char *const names[]={"a10a","a10b","a10c","a10d","a10e","a10f","a10g","a10_space","x10hangar"};
    if(cinematic_start(scene)<0) return -1;
    open_scene_animations(scene);
    float saved[3],saved_yaw=yaw,saved_pitch=pitch;memcpy(saved,cam,12);
    stats_scene=scene;stats_previous_end=0;stats_valid=0;
    memset(&frame_profile,0,sizeof(frame_profile));
    cinema_mode=1;unsigned current=CAMPAIGN_NONE,previous=~0u;uint32_t mouth_speaker=UINT32_MAX;int result=0,loaded=0,sfx_checked=0,sfx_loaded=0,loaded_once=0;
    uint64_t last=timer_ms_gettime64();
    for(;;) {
        uint64_t now=timer_ms_gettime64();float dt=(now-last)*.001f;last=now;
        maple_device_t *pad=maple_enum_type(0,MAPLE_FUNC_CONTROLLER);
        cont_state_t *st=pad?maple_dev_status(pad):NULL;
        if(st && (st->buttons&~previous&CONT_START)) break;
        previous=st?st->buttons:0;
        int playing;PROFILE_JOB(FP_SCRIPT, playing=cinematic_update(dt));
        if(playing<0) { result=-1;break; }
        if(!playing) break;
        const cinematic_frame_t *frame=cinematic_frame();
        if(!frame || frame->bsp>=9) { result=-1;break; }
        int first_frame = frame->bsp != current;
        if(frame->bsp!=current) {
            /* OpenCE scenario_switch_structure_bsp unloads the old structure
             * before loading the next. On Dreamcast the actor/card textures
             * must go too: keeping every earlier shot's atlases exhausts
             * the PVR's 8 MB before the bridge/hangar transition. The scene
             * animation preload and audio live outside unload_assets. */
            if(loaded) { render_drain();unload_assets(); }
            else { level_pvr_start(video);video_setup(video);hud_init(); }
            stats_previous_end=0;stats_valid=0;
            pvr_poly_cxt_t ctx;pvr_poly_cxt_col(&ctx,PVR_LIST_TR_POLY);ctx.gen.culling=PVR_CULLING_NONE;
            ctx.depth.write=PVR_DEPTHWRITE_DISABLE;pvr_poly_compile(&flat_header,&ctx);
            loading_bsp=(int)frame->bsp;loaded=1;
            if(load_assets(names[frame->bsp])<0) {
                snprintf(campaign_error,sizeof(campaign_error),"Cutscene %s assets failed",names[frame->bsp]);
                result=-1;break;
            }
            loading_show("Preparing cutscene actors", names[frame->bsp]);
            if(preload_scene_models(scene,frame->bsp)<0) {
                if(!campaign_error[0])
                    snprintf(campaign_error,sizeof(campaign_error),"Cutscene %s actor load failed",names[frame->bsp]);
                result=-1;break;
            }
            apply_scripted_objects();   /* OpenCE objects.c object_new_from_scenario: a not automatic placement does not exist until a script creates it (the scene's own events do, or x10_post later) */
            if(!sfx_checked) {
                uint32_t tags[32];
                size_t count=cinematic_scene_sfx_tags(scene,tags,32);
                if(count) {
                    loading_show("Loading scene sound index","sfx_index.bin");
                    if(sfx_init()==0) {
                        sfx_loaded=1;
                        for(size_t i=0;i<count;i++) preload_sound(tags[i]);
                    } else {
                        /* Effects are optional; a bad index must never abort
                         * the cutscene or its skip-to-gameplay path. */
                        ambient_shutdown();
                        sfx_shutdown();
                        printf("Cinematic: sound effects unavailable\n");
                    }
                }
                sfx_checked=1;
            }
            if(current==CAMPAIGN_NONE) diag_cut_late_total=0;
            current=frame->bsp;
        }
        if(first_frame) loading_show("Preparing scene models",names[frame->bsp]);
        cinematic_event_t event;
        while(cinematic_pop_event(&event)) {
            if(event.type==CINEMATIC_SOUND) {
                /* Halo uses zero-volume impulses for timing. Starting each
                 * one was cutting off real audio and sounding like a loop. */
                if(event.volume>0) {
                    dialogue_stop();
                    PROFILE_JOB(FP_AUDIO, dialogue_play(event.tag,event.volume));
                    mouth_speaker=event.source_object;
                }
            }
            /* mouth_speaker stays: a stop also comes from a zero-volume timing impulse while another line speaks, and the aperture is 0 once the voice ends */
            else if(event.type==CINEMATIC_SOUND_STOP) dialogue_stop_tag(event.tag);
            else if(event.type==CINEMATIC_MUSIC) {
                if(first_frame) {
                    char label[32];
                    snprintf(label,sizeof(label),"music tag %lu",(unsigned long)event.tag);
                    loading_show("Starting cutscene music",label);
                }
                PROFILE_JOB(FP_AUDIO, dialogue_music_start(event.tag,event.volume));
            }
            else if(event.type==CINEMATIC_MUSIC_STOP) dialogue_music_stop();
            else if(event.type==CINEMATIC_SFX && event.volume>0) PROFILE_JOB(FP_AUDIO, sfx_play(event.tag,event.volume,128));
        }
        cinematic_set_mouth_aperture(mouth_speaker, dialogue_mouth_aperture());
        int model_result;PROFILE_JOB(FP_ACTORS, model_result=cinematic_models(frame));
        if(model_result<0) { result=-1;break; }
        /* The scene clock holds through EVERY BSP load (docs/CAMPAIGN_PRESENTATION.md "Scene clock across a BSP load"): OpenCE's
         * switch_bsp loads inside one game tick (scenario_switch_structure_bsp), game time does not run on during it, so the shot that
         * starts on the switch tick (x10 hangar: baton_1 -> baton_2 over 120 ticks at 3382) plays from its start once the load is done.
         * Released after the switch tick's music has started, so that cue and the pictures begin together. The first load restarts
         * the clock (audio has not started); a later one shifts the SYNC wall clock by the held time. No a10 dialogue line crosses a
         * switch (x10 1305 / 3382 / 5854, x30 483); a music loop already playing runs on through the load. */
        if(first_frame) {
            uint64_t resumed=timer_ms_gettime64();
            printf("Cinematic BSP %s load: %lu ms, scene clock held at tick %lu\n",names[frame->bsp],
                   (unsigned long)(resumed-last),(unsigned long)(frame->elapsed*30.0f));
            if(!loaded_once) diag_cut_start_ms=resumed-(uint64_t)(frame->elapsed*1000);
            else diag_cut_start_ms+=resumed-last;
            last=resumed;
        }
        loaded_once=1;
        /* cinematic_set_near_clip_distance of this frame (0: the default), clamped to NEAR_Z_CINEMATIC_MIN; draw_viewmodel restores to it */
        world_near_z=frame->near_clip>0 ? (frame->near_clip<NEAR_Z_CINEMATIC_MIN ? NEAR_Z_CINEMATIC_MIN : frame->near_clip) : NEAR_Z_WORLD;
        near_z=world_near_z;
        memcpy(cam,frame->eye,12);yaw=frame->yaw;pitch=frame->pitch;camera_roll=frame->roll;
        float fov=frame->fov;if(fov<.2f || fov>2.8f) fov=1.22173048f;
        focal=cutscene_focal(fov);   /* OpenCE's 0.85 adjusted field of view tangent (render_cameras.c:298) */
        if(first_frame) loading_show("Drawing first scene frame",names[frame->bsp]);
        PROFILE_JOB(FP_AUDIO, dialogue_poll());render();
    }
    if(loaded) { render_drain();unload_assets();hud_shutdown(); }
    close_scene_animations();
    if(sfx_loaded) { ambient_shutdown();sfx_shutdown(); }
    menu_pvr_start();
    cinematic_stop();dialogue_stop();dialogue_music_kill();
    world_near_z=near_z=NEAR_Z_WORLD;   /* cinematics.c:257 cinematic_stop: rasterizer_set_near_clip_distance(0) */
    cinema_mode=0;camera_roll=0;focal=320.0f/.70020753821f;
    memcpy(cam,saved,12);yaw=saved_yaw;pitch=saved_pitch;
    return result;
}

static void campaign_thanks(const char *title) {
    char line[48];snprintf(line,sizeof(line),"%s COMPLETE",title ? title : "DEMO");
    hud_init();unsigned previous=~0u;
    /* a50's title is 37 characters with COMPLETE: centred, shrunk to fit 600 px and never cut at 32 columns */
    float line_scale=1.0f,line_w=hud_text_width(line,1.0f);
    if(line_w>600.0f) { line_scale=600.0f/line_w;line_w=600.0f; }
    float line_x=(640.0f-line_w)*.5f;
    uint64_t start=timer_ms_gettime64();
    while(timer_ms_gettime64()-start<15000) {
        maple_device_t *pad=maple_enum_type(0,MAPLE_FUNC_CONTROLLER);cont_state_t *st=pad?maple_dev_status(pad):NULL;
        unsigned buttons=st?st->buttons:0;
        if(timer_ms_gettime64()-start>500 && (buttons&~previous&(CONT_A|CONT_START|CONT_B))) break;
        previous=buttons;
        pvr_wait_ready();pvr_scene_begin();pvr_list_begin(PVR_LIST_TR_POLY);
        hud_text(205,180,"THANK YOU",1.5f,24,0xffd8ecff);
        hud_text(line_x,250,line,line_scale,(unsigned)sizeof(line),0xffa0c8e8);
        hud_text(200,330,"A / START: TITLE",.85f,32,0xffa0c8e8);
        pvr_list_finish();pvr_scene_finish();PROFILE_JOB(FP_AUDIO, dialogue_poll());
    }
    pvr_wait_ready();hud_shutdown();
}

int level_campaign_active(void) { return campaign_valid; }
void level_set_god_mode(int enabled) {
    god_mode = enabled != 0;
    gameplay.player.god_mode = (uint8_t)god_mode;
    gameplay.player.invulnerable = (uint8_t)god_mode;
    if (god_mode && campaign_mode) {
        gameplay.player.health = gameplay.player.shield = 100.0f;
        gameplay.player.dead = 0;
        player_death_reset();   /* M4: a revived player ends the dead camera, the revert clock and the body */
        weapon_refill(&weapon);
    }
}
const char *level_campaign_error(void) { return campaign_error; }

/* OpenCE game_state_revert calls main_reset_map when no valid save exists.
 * Reinitialize the loaded mission in place so repeated early deaths cannot
 * grow the stack or return the player to the title. */
static int start_section;   /* level select: a10's CAMPAIGN_SECTIONS index, an Alpha map's start BSP (map_start_count) */
void level_set_start_section(int section) {
    start_section = section < 0 || section >= (int)map_start_count(map_current()) ? 0 : section;
}

/* Level select: the map a new campaign loads (map.h). Another map than the current one drops every per-map table (tag index,
 * weapons.bin, HUD and aim tags, rumble, sound index, models and animations) and any game in progress: OpenCE
 * main_new_map / game_dispose_from_old_map tear the old map down before the next one loads. */
void level_set_map(unsigned map) {
    if (!map_select(map)) return;
    unload_models();
    objcoll_free();   /* the old map's objcoll.pak */
    scripted_objects_free();
    placed_bodies_free();
    controls_load(NULL);
    vehicle_defs_free();
    ai_free(&ai_data);
    hud_game_release();
    rumble_shutdown();
    ambient_shutdown();
    vehsound_shutdown();
    sfx_shutdown();
    asset_tagindex_close();
    weapon_defs_reset();
    gameplay_set_projectile_defs(NULL,0,NULL,0);
    aim_tags_reset();
    campaign_free(&campaign);
    campaign_valid = checkpoint_valid = 0;
}

/* game/players.c:1491-1510: a single player spawns with the scenario's starting profile 0 (map.bin). Weapons the port cannot
 * use yet (docs/MAPS.md) are skipped. */
static void give_starting_profile(void) {
    const map_data_t *d = map_data();
    int first = -1;
    weapon.slots[WPN_PISTOL].owned = 0;   /* weapon_init's a10 pistol */
    weapon.mag = weapon.reserve = 0;
    const struct { uint32_t tag; int loaded, reserved; } slot[2] = {
        { d->primary, d->primary_loaded, d->primary_reserved }, { d->secondary, d->secondary_loaded, d->secondary_reserved } };
    for (int i = 0; i < 2; i++) {
        int k = slot[i].tag == WPN_NONE ? -1 : weapon_kind_for_tag(slot[i].tag);
        if (k < 0) continue;
        if (first < 0) { first = k; weapon.kind = (unsigned)k; }
        weapon_give(&weapon, (unsigned)k, (unsigned)(slot[i].loaded + slot[i].reserved));
    }
    if (first < 0) { weapon.kind = WPN_PISTOL; weapon_give(&weapon, WPN_PISTOL, WPN_MAG + WPN_RESERVE); }
    gameplay.player.grenades = d->frag > GP_GRENADE_MAX ? GP_GRENADE_MAX : d->frag;
    gameplay.player.plasma_grenades = d->plasma > GP_GRENADE_MAX ? GP_GRENADE_MAX : d->plasma;
}

static int campaign_begin_state(unsigned difficulty) {
    campaign_start(&campaign,difficulty);
    autosave_init(&autosave);campaign.saving=0;   /* main_reset_map clears saving_map (main.c:957); a new map starts with no request */
    amove_reset_all();
    gameplay_init(&gameplay,difficulty,7);gameplay_set_ping_clip_query(level_ping_clip,NULL);devices_init(&devices);devices_load_scenario(&devices,campaign.doors,campaign.door_count,campaign.groups,campaign.group_count);weapon_init(&weapon);
    gameplay.player.god_mode=(uint8_t)god_mode;
    gameplay.player.invulnerable=(uint8_t)god_mode;
    checkpoint_valid=0;skip_window=skip_saved=0;
    vehicles_init(&vehicles);vehicle_accum=0;vehicle_retry_tick=0;vehicle_player_clear();   /* P-B3: a new game or a map reset has no vehicles; they are created from the campaign state */
    actor_death_reset(0);   /* M4: a new game or a map reset has no bodies; gameplay_init zeroed the tick the animators count from */
    campaign_armed=0;weapon.melee_ticks=0;air_time=0;
    player_death_reset();   /* M4: a new game or a map reset: no revert clock, no dead camera */
    hud_hide=hud_blink=0;
    player_input_off=cinematic_on=0;world_near_z=near_z=NEAR_Z_WORLD;look_invert_script=-1;player_max_body=player_max_shield=75.0f;gameplay_set_player_max(&gameplay,-1.0f,-1.0f);memset(&scam,0,sizeof(scam));
    hud_game_screen_reset();
    player_head=COLL_HEAD;player_fall=0;player_grounded=0;
    voice_read=voice_write=0;voice_started=0;
    campaign_music=CAMPAIGN_NONE;campaign_music_volume=255;
    ai_reset(&ai_state,&campaign,&ai_data);
    if(map_info(map_current())->alpha) {   /* an Alpha map: no script, armed from the start, START POINT picks the BSP */
        const campaign_point_t *p=campaign_start_point(&campaign,(unsigned)start_section);
        if(!p) p=campaign_start_point(&campaign,0);
        if(!p || p->bsp==CAMPAIGN_NONE) return -1;
        campaign.state.bsp=p->bsp;
        campaign_armed=1;
        give_starting_profile();
        memcpy(cam,p->pos,12);cam[2]+=COLL_RADIUS+coll_eye_offset(COLL_HEAD);
        yaw=p->yaw;pitch=p->pitch;
        return 0;
    }
    const campaign_point_t *p=campaign_start_point(&campaign,0);
    if(!p) return -1;
    if(start_section>0 && map_current()!=MAP_A10) {   /* level select on a compiled map: the BSP's own start point, a developer teleport like an Alpha map's (docs/MAPS.md); its scripts run from their beginning */
        const campaign_point_t *q=campaign_start_point(&campaign,map_start_bsp(map_current(),(unsigned)start_section));
        if(q && q->bsp!=CAMPAIGN_NONE) { p=q; campaign.state.bsp=q->bsp; }
    }
    if(map_data()->primary!=WPN_NONE || map_data()->secondary!=WPN_NONE) {
        /* players.c:1491 player_add_equipment: a single player spawns with the scenario's starting profile. a10's is empty (its pistol comes from the
         * cryo script, CAMP_EQUIPMENT); a30's is the assault rifle and the pistol, and no a30 script hands out weapons, so the player starts armed. */
        campaign_armed=1;
        give_starting_profile();
    }
    const campaign_point_t *section=campaign_begin_at(&campaign,(unsigned)start_section);
    section_volume=section ? campaign_section_volume(&campaign,(unsigned)start_section) : NULL;
    if(section) {   /* level select: arrive armed, tutorial done, HUD complete, the earlier mission scripts finished */
        p=section;
        campaign_armed=1;
        weapon_give(&weapon,WPN_PISTOL,60);
        if(start_section>=2) weapon_give(&weapon,WPN_RIFLE,240);
        gameplay.player.grenades=2;
    }
    memcpy(cam,p->pos,12);cam[2]+=COLL_RADIUS+coll_eye_offset(COLL_HEAD);
    yaw=p->yaw;pitch=p->pitch;
    return 0;
}

int level_campaign(int action,unsigned difficulty,const controls_t *controls,const video_t *video,int music_volume) {
    campaign_error[0]=0;
    loading_error=0;
    if(action==4) { save_write(0);campaign_free(&campaign);campaign_valid=checkpoint_valid=0;return 0; }
    campaign_mode=1;int result=-1;
    save_t *loaded=NULL;
    if(action==5) {   /* CONTINUE: the VMU file decides the map and the difficulty */
        size_t size=0;
        uint8_t *blob=save_vmu_read(&size);
        loaded=blob ? calloc(1,sizeof(*loaded)) : NULL;
        if(!loaded || save_unpack(loaded,blob,size)!=SAVE_OK) { free(blob);free(loaded);snprintf(campaign_error,sizeof(campaign_error),"The saved game cannot be read");loaded=NULL;goto done; }
        free(blob);
        difficulty=loaded->difficulty;
        if(loaded->won) {   /* a won map: Continue begins the next one at the same difficulty (a map on the other disc says so when it loads). main.c main_won_map_private
                             * saves the level completed and ui_set_next_level(level+1) starts it; past the last level it rolls the credits, so no Continue exists there.
                             * Dreamcast adaptation: an Alpha map is no campaign level yet (no script, AI or cutscenes), so after the last compiled map (a50 now) Continue
                             * begins that map again instead of dropping the player into an Alpha map. */
            const map_info_t *after=map_info(loaded->map+1u);
            level_set_map(after && !after->alpha ? loaded->map+1u : loaded->map);
            free(loaded);loaded=NULL;action=1;
        } else level_set_map(loaded->map);
    }
begin_map:
    if(action==1 || action==5 || !campaign_valid) {
        campaign_free(&campaign);campaign_valid=checkpoint_valid=0;
        resource_peak_ram=resource_peak_vram=0;resource_peak_audio=0;
        char package[64];
        snprintf(package,sizeof(package),"campaign/%s.dccp",map_info(map_current())->id);
        loading_show("Loading campaign",package);
        if(!map_data()->loaded && map_data_load()<0) {   /* not on this disc (release discs: a10-b40 / c10-d40) */
            const map_info_t *mi=map_info(map_current());
            snprintf(campaign_error,sizeof(campaign_error),"%s is on disc %u",mi->title,(unsigned)mi->disc);
            goto done;
        }
        if(campaign_load(&campaign,map_file(package))<0) goto done;
        campaign_dynamic_enable(&campaign);   /* a package with a carrier and an infection form: spare rows for the forms a carrier bursts into */
        door_collision_load(map_file("campaign/doorcoll.pak"));   /* missing: doors fall back to their whole bounds */
        if(objcoll_load(map_file("campaign/objcoll.pak"))==0) objcoll_load_features(map_file("campaign/objfeat.pak"));   /* objcoll.pak missing: scenery is walk-through, as before. objfeat.pak (the parts' OpenCE collision features, the OpenCE mover's props) missing or stale: the mover is declined at the BSP load (the old mover and objcoll_trace keep the props) */
        scripted_objects_load(map_file("campaign/objects.bin"));
        placed_bodies_load(map_file("campaign/bodies.bin"));   /* missing: the map places no body dead (a10, the Alpha maps) */
        controls_load(map_file("campaign/controls.bin"));   /* missing: the map has no control */
        vehicle_defs_load(map_file("vehicles.bin"),map_file("vehicle_preview.flag"),map_file("vehpaths.bin"));   /* missing: no gameplay vehicles (a10, every map without VEHICLES) */
        camera_points_load(map_file("campaign/cameras.bin"));
        ai_free(&ai_data);
        ai_load(&ai_data,map_file("campaign/ai.bin"));   /* missing: the actors only do what gameplay.c does */
        if(campaign_begin_state(difficulty)<0) goto done;
        campaign_valid=1;
        if(loaded) {   /* the saved checkpoint replaces the beginning */
            if(save_apply(loaded)<0 || restore_checkpoint()<0) {
                snprintf(campaign_error,sizeof(campaign_error),"The saved game belongs to another version");
                campaign_free(&campaign);campaign_valid=checkpoint_valid=0;
                goto done;
            }
            for(uint32_t id=0;id<campaign.spawn_count && ai_data.storage;id++)
                if(campaign_spawn_alive(&campaign,id)) ai_place_unit(&ai_state,&ai_data,&campaign,id);
            if(checkpoint.vehicles_valid)   /* the marines that were walking to a seat go on walking (the placement above reset their flags; vehicle_board_step ends a row whose unit is gone) */
                for(int r=0;r<VEHICLE_BOARD_MAX;r++)
                    if(checkpoint.vehicles.board[r].spawn) ai_set_boarding(&ai_state,(uint32_t)checkpoint.vehicles.board[r].spawn-1u,1);
        }
    } else if(action==3 && restore_checkpoint()<0) {
        if(campaign_begin_state(campaign.state.difficulty)<0) goto done;
    }
    int alpha=map_info(map_current())->alpha;
    loading_set_banner(alpha ? "ALPHA: MAP ONLY - NO AI, SCRIPTS, VEHICLES OR CUTSCENES YET" : NULL);
    if(!alpha) {   /* an Alpha map has no dialogue, music or cutscenes yet (docs/MAPS.md); a30 streams its dialogue and music (F4) but has no cinematics yet (vehicles spec adaptation 15) */
        if(map_has_dialogue(map_current())) {
            loading_show("Loading dialogue and music","dialogue_index.bin");
            if(dialogue_init(NULL)<0) goto done;
            loading_set_tick(dialogue_poll);
        } else dialogue_shutdown();   /* no index: every scripted line is dropped by the voice queue (duration 0), music never starts */
        if(map_has_cinematics(map_current())) {
            loading_show("Loading in-engine cutscenes","cinematics.bin");
            if(cinematic_load(NULL)<0) goto done;
        } else cinematic_unload();
    }
    dialogue_set_volumes(255,music_volume);
    voice_started=0;
    if(campaign_music!=CAMPAIGN_NONE) { dialogue_music_start(campaign_music,campaign_music_volume);if(campaign_music_alt) dialogue_music_set_alternate(campaign_music,1); }
    for(;;) {
        campaign_step(0,cam);
        const campaign_event_t *event=campaign_event(&campaign);
        if(event && event->type==CAMP_MOVIE) {
            unsigned scene=event->arg;uint32_t event_id=event->id;
            voice_read=voice_write=0;voice_started=0;dialogue_stop();
            if(play_campaign_scene(scene,video)<0) goto done;
            if(scene==1) { campaign_armed=1;weapon_give(&weapon,WPN_PISTOL,60); }
            if(campaign_ack(&campaign,event_id)<0) goto done;
            continue;
        }
        loading_bsp=(int)campaign.state.bsp;
        if(event && event->type==CAMP_BSP) loading_bsp=(int)event->arg;
        if(event && event->type==CAMP_TELEPORT && event->arg<campaign.point_count && campaign.points[event->arg].bsp!=CAMPAIGN_NONE)
            loading_bsp=(int)campaign.points[event->arg].bsp;
        const char *name=map_bsp_name((unsigned)loading_bsp);if(!name) goto done;
        int status=level_view(name,controls,video,1);
        if(status==6) { save_write(0);campaign_free(&campaign);campaign_valid=checkpoint_valid=0;result=0;break; }
        if(status==1) { result=1;break; }
        if(status==2 || status==3) continue;
        /* status 5: the checkpoint comes back, after a death, a retry or a cinematic skip; game_reverted is then true for the script that resumes (CAMP_P_REVERTED) */
        if(status==5) {
            unsigned retry_difficulty=campaign.state.difficulty;
            skip_window=skip_saved=0;
            if(restore_checkpoint()<0) {
                dialogue_stop();dialogue_music_kill();
                if(campaign_begin_state(retry_difficulty)<0) goto done;
            } else {
                campaign.reverted=1;
                if(campaign_music!=CAMPAIGN_NONE) {
                    dialogue_music_start(campaign_music,campaign_music_volume);
                    if(campaign_music_alt) dialogue_music_set_alternate(campaign_music,1);
                }
            }
            continue;
        }
        /* status 4: the map is won. main.c main_won_map_private saves the level completed (player_profile_save_level_completed), takes level+1 in
         * scenario_paths order (main.c:712) and ui_set_next_level starts it (main_set_map_name); past the last level it rolls the credits (main_roll_credits).
         * Here the next map in map.h order begins at the same difficulty when it is a compiled campaign (a10 -> a30 -> a50); the last compiled map ends on the
         * thanks screen (Dreamcast adaptation: the maps after it are Alpha maps, map only, no campaign to continue into). */
        const map_info_t *next_map=status==4 ? map_info(map_current()+1u) : NULL;
        if(status==4 && next_map && !next_map->alpha) {
            save_write(1);   /* the won save: Continue after a power-off begins the next map (the CAMPAIGN page shows its result) */
            difficulty=campaign.state.difficulty;
            free(loaded);loaded=NULL;
            dialogue_stop();dialogue_music_kill();
            campaign_free(&campaign);campaign_valid=checkpoint_valid=0;
            loading_set_tick(NULL);cinematic_unload();dialogue_shutdown();
            level_set_map(map_current()+1u);start_section=0;
            action=1;goto begin_map;
        }
        if(status==4) { campaign_thanks(map_info(map_current())->title);save_write(1);campaign_free(&campaign);campaign_valid=checkpoint_valid=0;result=0;break; }
        goto done;
    }
done:
    free(loaded);
    loading_set_tick(NULL);
    loading_set_banner(NULL);
    cinematic_unload();dialogue_shutdown();campaign_mode=0;
    if(result<0) {
        if (!campaign_error[0])
            snprintf(campaign_error,sizeof(campaign_error),"%s",campaign.error[0]?campaign.error:loading_error?"Actor model unavailable":"Campaign assets unavailable");
        printf("Campaign: %s\n",campaign_error);
        /* A failed map/scene load cannot leave a resumable game behind. OpenCE
         * main_new_map reports game_load failure; map replacement tears down
         * the previous game through game_dispose_from_old_map/game_unload. */
        campaign_free(&campaign);
        campaign_valid=checkpoint_valid=0;
    }
    return result;
}

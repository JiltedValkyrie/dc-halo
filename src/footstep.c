#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "footstep.h"
#include "matfx.h"
#include "collision.h"
#include "sfx.h"
#include "spatial.h"
#include "dce_mem.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

/* footsteps.bin ('DCFS', tools/assets/export_footsteps.py): 112 byte header, feet (u16 snd[6][32]), bipeds, sounds. */
#define HEADER_BYTES 112u
#define FOOT_BYTES (FOOT_EVENTS * FOOT_MATERIALS * 2u)
#define BIPD_BYTES 8u
#define SND_BYTES 8u
#define NO_FOOT 255
#define TICK (1.0f / 30.0f)
#define MOVING_MAGNITUDE2 0.25f       /* bipeds.c:2017 magnitude_squared3d(throttle) > 0.25 */
#define STATE_MAGNITUDE2 0.01f        /* bipeds.c:4293 a throttle under 0.1 is zeroed: the unit is not in a move state */
#define STOP_TICKS 3                  /* bipeds.c:2063 ++stop_ticks > 3 */
#define DEFAULT_CLIP_MS 400u          /* a clip whose length the sound index does not know */

typedef struct {
    uint8_t *buf;
    unsigned foot_count, bipd_count, snd_count;
    int player_foot, vehicle_foot;   /* vehicle_foot: -1 none */
    int vehicle_ready;               /* bit 0: the "vehfoot" block is resident, bit 1: "vehdirt" (footstep_preload) */
    float landing[5];             /* minimum soft / hard / maximum hard landing velocity (wu/s), soft / hard landing time (s) */
    uint8_t clips[16][4];         /* frames, loop frame, left foot, right foot */
    const uint8_t *feet, *bipds, *snds;
} tables_t;

static tables_t T;
static footstep_stats_t stats;
static unsigned stats_frames;   /* F123: the FOOT row once per map, after 64 foot events or 900 frames (30 s) of play, whichever first */
/* F129 (b16 a30_b: no steps of her own on foot): the player's own counts and the FOOT PLAYER row (after 32 player events, or after 300 frames of stick input without one) */
static struct { uint32_t events, played, dropped, silent, no_floor, stick_frames, vol_sum; uint8_t reported; } pstats;   /* vol_sum: the volumes handed to sfx_play (#258) */
static float eye[3], forward_axis[3], right_axis[3];
static uint32_t now_ms;
static float ms_fraction;

typedef struct { uint32_t tag; int chan; uint32_t start, end; uint8_t player; } live_t;   /* player: the player's own step (b16 a30_b report: the Chief gets priority) */
static live_t live[FOOT_MAX_LIVE];
static unsigned live_count;

static live_t vlive[FOOT_VEHICLE_MAX_LIVE];   /* the vehicle foot's clips, separate from the biped ring so the two caps never fight */
static unsigned vlive_count;

typedef struct { uint32_t id; uint32_t last_tick; uint8_t moving; } actor_t;
static actor_t actors[FOOT_ACTOR_SLOTS];

static struct {
    float seconds;                /* accumulated time not yet replayed as 30 Hz ticks */
    int clip, frame;              /* the move clip of the hidden foot clock (-1 none) and its frame index */
    int stop_ticks;               /* bipeds.c biped.stop_ticks */
    int land_ticks;               /* ticks until the landing sound, 0 none */
    int land_hold;                /* ticks left in the landing state: not a move state, bipeds.c:2160 forces land_soft / land_hard */
    int land_hard;                /* that landing is the hard one (bipeds.c:2172 biped.landing == 1): FIREFIGHT's third person body plays land-hard, else land-soft */
    float land_feet[3];
    footstep_player_t in;
} player = { .clip = -1 };

/* ---- tables ---- */

void footstep_free(void) {
    free(T.buf);
    dce_memset(&T, 0, sizeof(T));
    T.player_foot = -1;
    T.vehicle_foot = -1;
    live_count = 0;
    vlive_count = 0;
}

int footstep_loaded(void) { return T.buf != NULL; }
int footstep_vehicle_ready(void) { return T.buf != NULL && T.vehicle_foot >= 0 && T.vehicle_ready; }

static uint16_t foot_snd(unsigned foot, unsigned event, unsigned material) {
    uint16_t v;
    dce_memcpy(&v, T.feet + foot * FOOT_BYTES + (event * FOOT_MATERIALS + material) * 2u, 2);
    return v;
}

/* Halo: DCE DEPARTURE (F123, b14 report: no footsteps on glass, metal, grass, snow): export_footsteps.py drops the sounds of floor materials under 1% of a map's floor area
 * (sound RAM), so those floors walked silent. OpenCE plays nothing for a NONE sound (material_effects.c material_effect_new :99-139); here the first listed material with a sound
 * of this foot and event plays instead (scholar's table: 9 glass and 31 ice are one marble tag, 5 / 6 one grating, 7 / 2 the hard steps, 0 / 1 / 3 / 29 the soft family). Rubber (8),
 * force field (10), plastic (27) and the body materials stay silent, as in OpenCE. */
#define FOOT_FB_END 0xFFu
static const uint8_t FOOT_FALLBACK[FOOT_MATERIALS][4] = {
    [0] = { 1, 29, 3, 2 }, [1] = { 0, 2, 7, FOOT_FB_END }, [2] = { 7, 1, 0, FOOT_FB_END }, [3] = { 0, 1, 2, FOOT_FB_END }, [4] = { 5, 6, 7, FOOT_FB_END },
    [5] = { 6, 7, FOOT_FB_END, FOOT_FB_END }, [6] = { 5, 7, FOOT_FB_END, FOOT_FB_END }, [7] = { 2, 9, FOOT_FB_END, FOOT_FB_END }, [8] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END },
    [9] = { 31, 7, 2, FOOT_FB_END }, [10] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END },
    [11] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END }, [12] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END }, [13] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END },
    [14] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END }, [15] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END }, [16] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END },
    [17] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END }, [18] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END }, [19] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END },
    [20] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END }, [21] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END }, [22] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END },
    [23] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END }, [24] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END }, [25] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END },
    [26] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END }, [27] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END },
    [28] = { 0, 1, FOOT_FB_END, FOOT_FB_END }, [29] = { 0, 1, FOOT_FB_END, FOOT_FB_END }, [30] = { FOOT_FB_END, FOOT_FB_END, FOOT_FB_END, FOOT_FB_END }, [31] = { 9, 7, 2, FOOT_FB_END },
};

/* The foot's sound for the event on that material, else the first fallback material's (FOOT_FALLBACK); FOOT_NO_SND when none has one. */
static uint16_t foot_snd_or_fallback(unsigned foot, unsigned event, unsigned material) {
    uint16_t snd = foot_snd(foot, event, material);
    for (unsigned k = 0; snd == FOOT_NO_SND && k < 4 && FOOT_FALLBACK[material][k] != FOOT_FB_END; k++) snd = foot_snd(foot, event, FOOT_FALLBACK[material][k]);
    return snd;
}

int footstep_load(const char *path) {
    footstep_free();
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = n >= (long)HEADER_BYTES ? malloc((size_t)n) : NULL;
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(buf); return -1; }
    fclose(f);
    uint16_t version, feet, bipds, snds;
    dce_memcpy(&version, buf + 4, 2); dce_memcpy(&feet, buf + 6, 2); dce_memcpy(&bipds, buf + 8, 2); dce_memcpy(&snds, buf + 10, 2);
    size_t want = HEADER_BYTES + (size_t)feet * FOOT_BYTES + (size_t)bipds * BIPD_BYTES + (size_t)snds * SND_BYTES;
    if (memcmp(buf, "DCFS", 4) || version != 1 || (size_t)n != want || (buf[12] != NO_FOOT && buf[12] >= feet)) { free(buf); return -1; }
    T.buf = buf;
    T.foot_count = feet; T.bipd_count = bipds; T.snd_count = snds;
    T.player_foot = buf[12] == NO_FOOT ? -1 : buf[12];
    T.vehicle_foot = buf[13] == NO_FOOT ? -1 : buf[13];   /* byte 13 was padding: an older file reads as no vehicle foot */
    dce_memcpy(T.landing, buf + 16, sizeof(T.landing));
    dce_memcpy(T.clips, buf + 36, sizeof(T.clips));
    T.feet = buf + HEADER_BYTES;
    T.bipds = T.feet + (size_t)feet * FOOT_BYTES;
    T.snds = T.bipds + (size_t)bipds * BIPD_BYTES;
    for (unsigned i = 0; i < feet; i++)   /* every sound index must exist: the runtime never range checks again */
        for (unsigned e = 0; e < FOOT_EVENTS; e++)
            for (unsigned m = 0; m < FOOT_MATERIALS; m++) {
                uint16_t s = foot_snd(i, e, m);
                if (s != FOOT_NO_SND && s >= snds) { footstep_free(); return -1; }
            }
    for (unsigned i = 0; i < bipds; i++)
        if (T.bipds[i * BIPD_BYTES + 4] >= feet) { footstep_free(); return -1; }
    if (T.vehicle_foot >= feet) { footstep_free(); return -1; }
    return 0;
}

/* the vehicle foot's sounds: its own blocks, only in the BSPs whose floors use its materials. A block that does not fit leaves the
 * vehicle sounds off and never costs the footsteps their sound (the caller's -1 is about the biped block). */
static void preload_vehicle_blocks(void) {
    sfx_block_t b;
    int index = sfx_block_find(FOOT_VEHICLE_BLOCK, &b);
    if (T.vehicle_foot >= 0 && index >= 0 && sfx_block_in_area((uint32_t)index) && sfx_preload_block(b.first, b.count) > 0) T.vehicle_ready |= 1;
    index = sfx_block_find(FOOT_VEHICLE_DIRT_BLOCK, &b);
    if (T.vehicle_foot >= 0 && index >= 0 && sfx_block_in_area((uint32_t)index) && sfx_preload_block(b.first, b.count) > 0) T.vehicle_ready |= 2;
}

int footstep_preload(void) {
    if (!T.buf) return 0;
    T.vehicle_ready = 0;
    sfx_block_t b;
    int result = 0;
    int index = sfx_block_find(FOOT_BLOCK, &b);
    if (index >= 0 && sfx_block_in_area((uint32_t)index)) result = sfx_preload_block(b.first, b.count);
    for (unsigned k = 2; k <= FOOT_BLOCK_SPLITS; k++) {   /* the per-BSP split (export_footsteps.py): "footsteps_2" .. hold the sound sets of other BSPs; the BSP's own is the one in its area */
        char name[16];
        snprintf(name, sizeof(name), "%s_%u", FOOT_BLOCK, k);
        index = sfx_block_find(name, &b);
        if (index >= 0 && sfx_block_in_area((uint32_t)index)) {
            const int loaded = sfx_preload_block(b.first, b.count);
            if (loaded > 0 && result <= 0) result = loaded;
        }
    }
    preload_vehicle_blocks();
    return result;
}

/* Halo: DCE DEPARTURE (FIREFIGHT only): the sounds of the listed floor materials alone, `permutations` of each, not the whole block. A FIREFIGHT floor reads one material
 * (level.c: stone, material 2) and water (28) where the host has water media, so the block of every material the host map's floors use (342 KB on c40, 355 KB on d40) is
 * mostly never played and did not fit, leaving the feet silent. A sound many feet and events share loads once. Returns the tags made resident. */
int footstep_preload_surfaces(uint32_t material_mask, uint32_t permutations) {
    if (!T.buf) return 0;
    T.vehicle_ready = 0;
    uint32_t seen[64];
    unsigned seen_count = 0;
    int loaded = 0;
    for (unsigned foot = 0; foot < T.foot_count; foot++)
        for (unsigned event = 0; event < FOOT_EVENTS; event++)
            for (unsigned material = 0; material < FOOT_MATERIALS; material++) {
                if (!(material_mask >> material & 1u)) continue;
                const uint16_t snd = foot_snd(foot, event, material);
                if (snd == FOOT_NO_SND) continue;
                uint32_t tag;
                dce_memcpy(&tag, T.snds + snd * SND_BYTES, 4);
                unsigned k = 0;
                while (k < seen_count && seen[k] != tag) k++;
                if (k < seen_count) continue;
                if (seen_count < sizeof(seen) / sizeof(seen[0])) seen[seen_count++] = tag;
                if (sfx_preload_n(tag, permutations) > 0) loaded++;
            }
    preload_vehicle_blocks();
    return loaded;
}

int footstep_foot_for_model(uint32_t model_tag) {
    for (unsigned i = 0; i < T.bipd_count; i++) {
        uint32_t tag;
        dce_memcpy(&tag, T.bipds + i * BIPD_BYTES, 4);
        if (tag == model_tag) return T.bipds[i * BIPD_BYTES + 4];
    }
    return -1;
}

void footstep_reset(void) {
    live_count = 0;
    dce_memset(&stats, 0, sizeof(stats));
    stats_frames = 0;
    dce_memset(&pstats, 0, sizeof(pstats));
    dce_memset(actors, 0, sizeof(actors));
    dce_memset(&player, 0, sizeof(player));
    player.clip = -1;
    vlive_count = 0;
    now_ms = 0;
    ms_fraction = 0;
}

const footstep_stats_t *footstep_stats(void) { return &stats; }

/* ---- listener and clock ---- */

void footstep_frame(float dt, const float e[3], const float f[3], const float r[3]) {
    dce_memcpy(eye, e, sizeof(eye)); dce_memcpy(forward_axis, f, sizeof(forward_axis)); dce_memcpy(right_axis, r, sizeof(right_axis));
    if (dt > 0) {
        ms_fraction += dt * 1000.0f;
        uint32_t whole = (uint32_t)ms_fraction;
        now_ms += whole;
        ms_fraction -= (float)whole;
    }
}

/* ---- playing ---- */

/* small and out of line: sh-elf-gcc ices on long chains of shz_vec3 temporaries in one function */
static __attribute__((noinline)) float distance_sqr_to_eye(const float p[3]) {
    return shz_vec3_distance_sqr(shz_vec3_init(eye[0], eye[1], eye[2]), shz_vec3_init(p[0], p[1], p[2]));
}

static void live_remove(unsigned i) { live[i] = live[--live_count]; }

static void live_expire(void) {
    for (unsigned i = 0; i < live_count;)
        if ((int32_t)(live[i].end - now_ms) <= 0) live_remove(i); else i++;
}

/* sound_classes[18]: 4 live per sound definition; a 5th replaces the oldest only when that one started 200 ms or more ago
 * (sound_find_like_channel, preemption time), else it is dropped. FOOT_MAX_LIVE is the Dreamcast channel cap. */
/* The oldest live clip of `tag` (any tag: tag 0 and any_tag 1) that is not the player's, ~0u none. */
static unsigned oldest_other(uint32_t tag, int any_tag) {
    unsigned oldest = ~0u;
    for (unsigned i = 0; i < live_count; i++)
        if ((any_tag || live[i].tag == tag) && !live[i].player && (oldest == ~0u || (int32_t)(live[i].start - live[oldest].start) < 0)) oldest = i;
    return oldest;
}
/* F129 DEPARTURE (the Dreamcast's 6 live footstep clips; OpenCE mixes every foot): the player's own step never waits for the caps: when the tag's 4 or the 6 are taken it cuts the
 * oldest clip of another unit's feet (the Chief gets priority). Another unit's step keeps OpenCE's rule. */
static void start_clip(uint32_t tag, int volume, int pan, int player) {
    live_expire();
    unsigned same = 0, oldest = ~0u;
    for (unsigned i = 0; i < live_count; i++)
        if (live[i].tag == tag) {
            same++;
            if (oldest == ~0u || (int32_t)(live[i].start - live[oldest].start) < 0) oldest = i;
        }
    if (same >= FOOT_MAX_PER_TAG) {
        const unsigned other = player ? oldest_other(tag, 0) : ~0u, cut = other != ~0u ? other : oldest;   /* the player's own clips only: OpenCE's rule */
        if (other == ~0u && now_ms - live[oldest].start < FOOT_PREEMPT_MS) { stats.dropped++; pstats.dropped += player != 0; return; }
        sfx_stop(live[cut].chan);
        live_remove(cut);
        stats.preempted++;
    }
    if (live_count >= FOOT_MAX_LIVE && player) {
        const unsigned cut = oldest_other(0, 1);
        if (cut != ~0u) { sfx_stop(live[cut].chan); live_remove(cut); stats.preempted++; }
    }
    if (live_count >= FOOT_MAX_LIVE) { stats.dropped++; pstats.dropped += player != 0; return; }
    int chan = sfx_play(tag, volume, pan);
    if (chan < 0) { stats.dropped++; pstats.dropped += player != 0; return; }
    uint32_t ms = sfx_duration_ms(tag);
    live[live_count++] = (live_t){ tag, chan, now_ms, now_ms + (ms ? ms : DEFAULT_CLIP_MS), (uint8_t)(player != 0) };
    stats.played++;
    pstats.played += player != 0;
    pstats.vol_sum += player ? (uint32_t)volume : 0u;
}

/* material_effect_visible, then biped_make_footstep -> material_effect_new_from_point -> material_effect_new for one foot: the effect
 * (:114, src/matfx.c, which also decides by the VIDEO PARTICLES tier) and the sound (:131). player: the player's own feet. */
static void emit(int foot, int event, const float pos[3], int player) {
    stats.events++;
    pstats.events += player != 0;
    if (foot < 0 || (unsigned)foot >= T.foot_count) return;
    if (!player && distance_sqr_to_eye(pos) >= FOOT_CULL_DISTANCE * FOOT_CULL_DISTANCE) { stats.culled++; return; }   /* F129: the player's own feet are never culled */
    float a[3] = { pos[0], pos[1], pos[2] + FOOT_PROBE_UP }, b[3] = { pos[0], pos[1], pos[2] + FOOT_PROBE_UP - FOOT_PROBE_LENGTH };
    coll_trace_t t;
    if (!coll_trace(a, b, 0.0f, &t)) { stats.no_floor++; pstats.no_floor += player != 0; return; }
    float hit[3] = { shz_lerpf(a[0], b[0], t.fraction), shz_lerpf(a[1], b[1], t.fraction), shz_lerpf(a[2], b[2], t.fraction) };
    const unsigned material = matfx_foot_material(hit, t.material);   /* material_effects.c :182: under water the material is 28, whatever the floor is */
    if (material >= FOOT_MATERIALS) { stats.silent++; return; }   /* NONE: OpenCE plays nothing */
    float at[3] = { hit[0] + t.normal[0] * 0.01f, hit[1] + t.normal[1] * 0.01f, hit[2] + t.normal[2] * 0.01f };   /* effect and sound sit at the hit point + 0.01 * normal */
    matfx_foot(foot, event, material, at, t.normal, player);
    uint16_t snd = foot_snd_or_fallback((unsigned)foot, (unsigned)event, material);   /* F123: a floor whose sound the export cut takes its fallback's */
    if (snd == FOOT_NO_SND) { stats.silent++; pstats.silent += player != 0; return; }
    uint32_t tag;
    dce_memcpy(&tag, T.snds + snd * SND_BYTES, 4);
    float fade;
    int pan;
    spatial_gains(eye, forward_axis, right_axis, at, FOOT_MIN_DISTANCE, &fade, &pan);   /* spatial.c: DS3D min / d, the pan of the listener frame */
    int volume = (int)((float)T.snds[snd * SND_BYTES + 4] * fade + 0.5f);   /* the scale value (zero gain modifier) x distance fade; the snd!'s gain modifier (cyborg 0.5) is the index entry's, sfx_play_entry (#258) */
    if (volume <= 0) { stats.silent++; pstats.silent += player != 0; return; }
    start_clip(tag, volume, pan, player);
}

static void emit_both(int foot, int event, const float pos[3]) {   /* the player's feet */
    emit(foot, event, pos, 1);   /* contact point 0 and 1: jump, land and shuffle sound on both feet */
    emit(foot, event, pos, 1);
}

/* ---- the vehicle foot ---- */

static void vlive_expire(void) {
    for (unsigned i = 0; i < vlive_count;)
        if ((int32_t)(vlive[i].end - now_ms) <= 0) vlive[i] = vlive[--vlive_count]; else i++;
}

/* sound_classes[15] slow_particle_impacts, as the Dreamcast keeps it: FOOT_VEHICLE_MAX_LIVE clips; a new one replaces the oldest only when that one
 * started FOOT_VEHICLE_PREEMPT_MS ago (sound_find_like_channel), else it is dropped. */
static void vehicle_start_clip(uint32_t tag, int volume, int pan) {
    vlive_expire();
    if (vlive_count >= FOOT_VEHICLE_MAX_LIVE) {
        unsigned oldest = 0;
        for (unsigned i = 1; i < vlive_count; i++)
            if ((int32_t)(vlive[i].start - vlive[oldest].start) < 0) oldest = i;
        if (now_ms - vlive[oldest].start < FOOT_VEHICLE_PREEMPT_MS) { stats.vehicle_dropped++; return; }
        sfx_stop(vlive[oldest].chan);
        vlive[oldest] = vlive[--vlive_count];
        stats.preempted++;
    }
    int chan = sfx_play(tag, volume, pan);
    if (chan < 0) { stats.vehicle_dropped++; return; }
    uint32_t ms = sfx_duration_ms(tag);
    vlive[vlive_count++] = (live_t){ tag, chan, now_ms, now_ms + (ms ? ms : DEFAULT_CLIP_MS), 0 };
    stats.vehicle_played++;
}

void footstep_vehicle(int event, unsigned material, float scale, const float pos[3]) {
    if (!footstep_vehicle_ready()) return;
    stats.vehicle_events++;
    int row = event - FOOT_VEHICLE_FIRST_EVENT;
    if (row < 0 || row > 1 || material >= FOOT_MATERIALS) { stats.vehicle_silent++; return; }
    /* each block is its own BSP set: a sound whose block is not resident here must not be played */
    const int need = material == FOOT_MATERIAL_WATER ? 1 : (material == FOOT_MATERIAL_DIRT || material == FOOT_MATERIAL_SAND) ? 2 : 0;
    if (!(T.vehicle_ready & need)) { stats.vehicle_silent++; return; }
    uint16_t snd = foot_snd((unsigned)T.vehicle_foot, (unsigned)row, material);
    if (snd == FOOT_NO_SND) { stats.vehicle_silent++; return; }
    const uint8_t *r = T.snds + snd * SND_BYTES;
    uint32_t tag;
    dce_memcpy(&tag, r, 4);
    const float near = (float)r[5] * 0.1f, far = (float)r[6] * 0.5f;   /* the snd! tag's minimum / maximum distance */
    if (distance_sqr_to_eye(pos) >= far * far) { stats.vehicle_culled++; return; }
    const float k = shz_clampf(scale, 0.0f, 1.0f);
    const float gain = ((float)r[4] + ((float)r[7] - (float)r[4]) * k) * (1.0f / 255.0f);   /* sound_scale_value: zero modifier to one modifier by the scale */
    float fade;
    int pan;
    spatial_gains(eye, forward_axis, right_axis, pos, near > 0.0f ? near : FOOT_MIN_DISTANCE, &fade, &pan);
    int volume = (int)(255.0f * gain * fade + 0.5f);
    if (volume <= 0) { stats.vehicle_silent++; return; }
    vehicle_start_clip(tag, volume > 255 ? 255 : volume, pan);
}

/* ---- the player ---- */

/* bipeds.c:3614 the move state from the throttle: front/back when |i| >= |j|, else left/right (j is left) */
static int player_clip(const footstep_player_t *in) {
    float f = in->throttle[0], l = in->throttle[1];
    int dir = shz_fabsf(f) >= shz_fabsf(l) ? (f >= 0.0f ? 0 : 1) : (l >= 0.0f ? 2 : 3);
    return ((in->crouched ? 1 : 0) * 2 + (in->armed ? 1 : 0)) * 4 + dir;
}

static void player_tick(void) {
    const footstep_player_t *in = &player.in;
    if (player.land_ticks > 0 && --player.land_ticks == 0 && !in->dead)
        emit_both(T.player_foot, FOOT_LAND, player.land_feet);
    if (in->dead) { player.clip = -1; player.stop_ticks = 0; player.land_ticks = 0; return; }
    if (!in->grounded) { player.clip = -1; player.stop_ticks = 0; player.land_hold = 0; return; }   /* airborne: not a move state, bipeds.c:4336 */
    if (player.land_hold > 0) { player.land_hold--; player.clip = -1; player.stop_ticks = 0; return; }   /* recovering: no steps, no scuff */
    float m2 = shz_vec2_magnitude_sqr(shz_vec2_init(in->throttle[0], in->throttle[1]));
    if (m2 >= STATE_MAGNITUDE2) {
        int clip = player_clip(in);
        if (clip != player.clip) { player.clip = clip; player.frame = 0; }   /* a new animation state starts at its first frame */
        const uint8_t *c = T.clips[clip];
        unsigned frames = c[0], left = c[2], right = c[3];
        if (m2 > MOVING_MAGNITUDE2 && frames && (left || right)) {
            if ((unsigned)player.frame == left || (unsigned)player.frame == right)   /* one foot per frame; both feet share a point here */
                /* the stand seat plays the run event, every other seat the walk event (bipeds.c:2055) */
                emit(T.player_foot, in->crouched ? FOOT_WALK : FOOT_RUN, in->feet, 1);
        }
        if (frames && ++player.frame >= (int)frames) player.frame = c[1];   /* loop_frame_index, 0 when the clip has none */
        player.stop_ticks = 1;
    } else {
        player.clip = -1;
        if (player.stop_ticks > 0 && ++player.stop_ticks > STOP_TICKS) {   /* bipeds.c:2063 the stopping scuff, both feet */
            emit_both(T.player_foot, FOOT_SHUFFLE, in->feet);
            player.stop_ticks = 0;
        }
    }
}

void footstep_player_update(float dt, const footstep_player_t *in) {
    player.in = *in;
    if (stats_frames < 900u && (++stats_frames == 900u || stats.events >= 64u)) {
        stats_frames = 900u;
        printf("FOOT: table %d player foot %d, events %lu played %lu silent %lu no floor %lu culled %lu dropped %lu\n", T.buf != NULL, T.player_foot, (unsigned long)stats.events,
               (unsigned long)stats.played, (unsigned long)stats.silent, (unsigned long)stats.no_floor, (unsigned long)stats.culled, (unsigned long)stats.dropped);
    }
    if (!pstats.reported) {   /* F129: FOOT PLAYER once per map: after 32 own events, or after 300 frames of stick input that raised none (the gates show which one held them) */
        const int stick = shz_vec2_magnitude_sqr(shz_vec2_init(in->throttle[0], in->throttle[1])) > 0.01f;
        pstats.stick_frames += stick && !pstats.events;
        if (pstats.events >= 32u || pstats.stick_frames >= 300u) {
            pstats.reported = 1;
            printf("FOOT PLAYER: table %d foot %d, events %lu played %lu dropped %lu silent %lu no floor %lu vol mean %lu | stick frames %lu, grounded %d crouched %d armed %d dead %d clip %d\n", T.buf != NULL,
                   T.player_foot, (unsigned long)pstats.events, (unsigned long)pstats.played, (unsigned long)pstats.dropped, (unsigned long)pstats.silent, (unsigned long)pstats.no_floor,
                   (unsigned long)(pstats.played ? pstats.vol_sum / pstats.played : 0u),   /* #258: 128 with the doubled gain modifier, 255 at OpenCE's (x the index's 0.5) */
                   (unsigned long)pstats.stick_frames, in->grounded, in->crouched, in->armed, in->dead, player.clip);
        }
    }
    if (!T.buf || T.player_foot < 0) return;
    player.seconds += dt > 0 ? dt : 0;
    int ticks = 0;
    while (player.seconds >= TICK) {
        player.seconds -= TICK;
        if (ticks < FOOT_MAX_TICKS) { player_tick(); ticks++; }   /* a long hitch replays at most FOOT_MAX_TICKS */
    }
}

void footstep_player_jump(const float feet[3]) {
    if (!T.buf || T.player_foot < 0) return;
    emit_both(T.player_foot, FOOT_JUMP, feet);
    player.clip = -1;
    player.stop_ticks = 0;
    player.land_ticks = 0;
    player.land_hold = 0;
    player.land_hard = 0;
}

/* bipeds.c biped_start_landing (:893): below the minimum soft landing velocity nothing happens; a soft landing scales its recovery
 * time by (v - soft minimum) / (hard minimum - soft minimum), a hard one by v / (maximum hard - hard minimum) (OpenCE's own range),
 * both pinned to 0..1; a zero range sets no landing at all. biped_update_landing then raises the land event when the recovery
 * counter reaches 2, or on the first update when the recovery time is under 2 ticks. */
void footstep_player_land(float speed, const float feet[3]) {
    if (!T.buf || T.player_foot < 0 || speed < T.landing[0]) return;
    float velocity, range, time;
    if (speed < T.landing[1]) { velocity = speed - T.landing[0]; range = T.landing[1] - T.landing[0]; time = T.landing[3]; }
    else { velocity = speed; range = T.landing[2] - T.landing[1]; time = T.landing[4]; }
    if (range <= 0.0f) return;
    float k = shz_clampf(velocity * shz_invf(range), 0.0f, 1.0f);
    int recovery = (int)(time * 30.0f * k);
    dce_memcpy(player.land_feet, feet, sizeof(player.land_feet));
    player.land_ticks = recovery < 2 ? 1 : 2;
    player.land_hold = recovery < 1 ? 1 : recovery;   /* biped_update_landing sets the land state for max(recovery time, 1) updates */
    player.land_hard = speed >= T.landing[1];
}

/* The player's landing state now (bipeds.c biped_update_landing :2186-2198): 0 none, 1 land_soft, 2 land_hard; *ticks_left the recovery ticks that remain. The footstep clock replays the ticks, so
 * this is the state of the last tick it ran. */
int footstep_player_landing(int *ticks_left) {
    if (ticks_left) *ticks_left = player.land_hold;
    return player.land_hold > 0 ? (player.land_hard ? 2 : 1) : 0;
}

/* ---- actors ---- */

void footstep_actor_stop(int slot) {
    if (slot >= 0 && slot < FOOT_ACTOR_SLOTS) actors[slot].moving = 0;
}

void footstep_actor_step(int slot, uint32_t id, int foot, const float feet[3], unsigned frames, unsigned left, unsigned right, uint32_t tick) {
    if (slot < 0 || slot >= FOOT_ACTOR_SLOTS) return;
    actor_t *a = &actors[slot];
    if (!T.buf || foot < 0 || !frames || !(left || right)) { a->moving = 0; return; }
    if (!a->moving || a->id != id || tick < a->last_tick) {   /* just started moving, a new actor in the slot, or the clock went back */
        a->moving = 1; a->id = id; a->last_tick = tick;
        return;
    }
    uint32_t n = tick - a->last_tick;
    if (n > FOOT_MAX_TICKS) n = FOOT_MAX_TICKS;
    for (uint32_t k = n; k > 0; k--) {
        unsigned frame = (tick - k + 1) % frames;   /* the frame sync_actor_models poses for that tick */
        if (frame == left || frame == right) emit(foot, FOOT_RUN, feet, 0);
    }
    a->last_tick = tick;
}

void footstep_scene_step(int foot, const float feet[3]) {
    if (T.buf) emit(foot, FOOT_RUN, feet, 0);
}

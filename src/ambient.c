#include "ambient.h"
#include "asset_open.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "sfx.h"
#include "sndmath.h"
#include "loading.h"
#include "dce_mem.h"

/* Ambient sound. What OpenCE does and what is kept (docs/archive/audio/AUDIO.md, "Ambient"):
 *  - game_sound.c game_sound_update :820-870: the camera's cluster names a background sound palette entry (scenario.c
 *    scenario_get_sound_environment :1273-1337: only while the cluster also has a sound environment); the entry's looping sound is
 *    compared by definition, not by palette index: none stops the old one, a different one stops the old and starts the new one with
 *    scale 1.0, the same one does nothing. Kept: the bed follows the lsnd index.
 *  - sound_manager.c sound_refresh_looping :2601-2880: a started track fades in over its fade_in time when the track has the
 *    fade-in-at-start flag, else it is at full gain at once; a stopped one fades out over fade_out (no stop sounds here).
 *    update_channel_for_looping_sound :2882-3080: gain = track gain x snd gain modifier at scale 1 x permutation gain, baked into
 *    the bank's track gain. Departure: a loop two palettes share keeps its voice and its gain ramps from one track to the other
 *    (OpenCE runs two copies at different phases).
 *  - objects.c attachments_new :3272-3370 + game_sound.c :1054-1113, :1183-1300: a sound scenery is an object carrying an lsnd, serviced
 *    only while its cluster is potentially audible: the camera cluster's encoded distance x 256/127 below 256 (cluster PAS table).
 *  - sound_manager.c :3263-3350, :3560-3640: a positioned sound is cut past its snd!'s maximum distance with a 2.0 s fade out and 0.5 s
 *    fade back in (sound_inaudible_fade_out_time :722); gain follows min/d for d > min (DirectSound 3D rolloff; the stereo port path
 *    uses the same law), pan 0.75 x the horizontal direction against the listener's right.
 *  - sound_manager.c :3429-3445: while a dialogue line plays the other sounds duck to 0.7, down 0.03 per tick, up 0.007 per tick.
 *  - sound_manager.c :1440-1500 (first detail one period after the loop starts) and process_looping_sounds :3103-3262 (next detail =
 *    random period x scale + the sound's longest permutation); the details of the bed come from the listener, those of a scenery from it.
 * Departures: 4 bed + 2 scenery voices (OpenCE: no global cap), the nearest scenery by gain, one scenery voice per loop clip; no
 * occlusion or obstruction (no AICA filter), no reverb; fixed volume and pan for detail one-shots. */

#define NONE16 0xFFFFu
#define MAX_BLOCKS 64
#define MAX_CAND 24
#define MAX_BED_DETAILS 8
#define MAX_LIVE_DETAILS 3
#define TICK_MS (1000.0f / 30.0f)
#define MAX_STEPS 4
#define SSCE_FADE_IN_TICKS 15.0f       /* 0.5 s: back into hearing */
#define SSCE_FADE_OUT_TICKS 60.0f      /* 2.0 s: out of hearing */
#define DUCK_GAIN 0.7f
#define DUCK_DOWN 0.03f
#define DUCK_UP 0.007f
#define MUTE_STEP 0.125f
#define HYSTERESIS 1.3f

typedef struct { uint32_t tag; uint16_t block, entry, rate, flags; uint32_t pad; } amb_loop_t;
typedef struct {
    uint32_t tag; uint16_t track_first; uint8_t track_count, flags; uint16_t detail_first; uint8_t detail_count, pad;
    float period_scale, max_dist; uint8_t pad2[12];
} amb_lsnd_t;
typedef struct { uint16_t loop; uint8_t flags, pad; uint16_t fade_in_ms, fade_out_ms; float gain, min_dist, max_dist; uint32_t pad2; } amb_track_t;
typedef struct { uint32_t tag; float gain, period_lo, period_hi; uint32_t longest_ms; float min_dist, max_dist; uint16_t flags, pad; } amb_detail_t;
typedef struct {
    char name[16];
    uint16_t palette_first;
    uint16_t palette_count;
    uint16_t cluster_count;
    uint16_t ssce_first;
    uint16_t ssce_count;
    uint16_t block_first;
    uint16_t block_count;
    uint16_t flags;             /* AMB_BSP_HEAR_ALL */
    uint32_t pas_off;
    uint32_t pas_len;
} amb_bsp_t;
typedef struct {
    float pos[3];
    uint16_t lsnd;
    uint16_t cluster_plus1;     /* baked cluster + 1; 0 = find it from pos at load */
} amb_ssce_t;

#define AMB_BLOCK_NAME_BYTES 16          /* play block name in the bank, not terminated */
#define AMB_BLOCK_PREFIX_BYTES 4         /* "ambl" / "ambs": the name bytes that give the kind */
#define AMB_BSP_HEAR_ALL 0x0001u          /* no audibility table: every cluster hears every other */
#define AMB_EMITTER_FLOOR (64u * 1024u)   /* sound memory left free after the emitter blocks */

enum amb_block_kind {
    AMB_BLOCKS_BEDS,
    AMB_BLOCKS_DETAILS,
    AMB_BLOCKS_EMITTERS,
};

_Static_assert(sizeof(amb_loop_t) == 16 && sizeof(amb_lsnd_t) == 32 && sizeof(amb_track_t) == 24 && sizeof(amb_detail_t) == 32 &&
               sizeof(amb_bsp_t) == 40 && sizeof(amb_ssce_t) == 16, "DCAB row sizes");

typedef struct {
    int chan;                 /* sfx loop channel, -1 free */
    int loop;                 /* bank loop index */
    const amb_track_t *track;
    float gain, goal, rate;   /* bed: envelope, target and step per tick */
    uint8_t leaving;
    int row;                  /* scenery: row in the BSP's list */
    float dist_gain;          /* scenery: track gain x distance law */
    float fade, fade_goal;    /* scenery: audibility fade */
    int pan;
} amb_voice_t;

typedef struct { int loop; int row; const amb_track_t *track; float gain; } amb_cand_t;

static uint8_t *amb_blob;
static const amb_loop_t *amb_loops;
static const amb_lsnd_t *amb_lsnds;
static const amb_track_t *amb_tracks;
static const amb_detail_t *amb_details;
static const amb_bsp_t *amb_bspr;
static const uint16_t *amb_palette;      /* this BSP's */
static const amb_ssce_t *amb_ssce;       /* this BSP's */
static const uint16_t *amb_bsp_blocks;   /* this BSP's block ids */
static const uint8_t *amb_pas;
static uint32_t amb_loop_rows, amb_block_rows;
static uint32_t amb_block_first[MAX_BLOCKS];   /* first sfx entry of a bank block, ~0u not resident */
static const char *amb_block_names;      /* 16 B per bank block (ambl<n> beds, ambd<n> details) */
static int amb_defer_details;            /* ambient_defer_details: ambient_init loads the beds only, ambient_preload_details the rest */
static int *amb_row_cluster;
static uint8_t *amb_cluster_audible;
static int amb_cam_cluster;
static float *amb_row_detail_next;       /* per row, per detail: next due time in ms */
static uint32_t *amb_row_detail_first;
static uint8_t *amb_row_armed;
static float amb_bed_detail_next[MAX_BED_DETAILS];
static int amb_bed_lsnd;
static amb_voice_t amb_bed[AMBIENT_BED_VOICES], amb_sc[AMBIENT_SSCE_VOICES];
static float amb_acc, amb_now_ms, amb_duck, amb_mute, amb_mute_goal;
static int amb_paused, amb_ready;
static uint32_t amb_rng;
static float amb_live_until[MAX_LIVE_DETAILS];

static float rand_unit(void) {
    amb_rng = amb_rng * 1664525u + 1013904223u;
    return (float)(amb_rng >> 8) * (1.0f / 16777216.0f);
}
static float rand_range(float lo, float hi) { return shz_lerpf(lo, hi, rand_unit()); }

/* The distance law, pan and gain-to-volume maths are src/sndmath.h (shared with vehsound.c). */

/* ---- PAS ---- */
/* structure_bsp_definitions.c :210-268: strict upper triangle, same cluster 0, missing 255. */
static int pas_distance(int a, int b) {
    if (a == b)
        return 0;
    uint32_t n = amb_bspr->cluster_count;
    if (a < 0 || b < 0 || (uint32_t)a >= n || (uint32_t)b >= n || !amb_pas)
        return 255;
    uint32_t r = (uint32_t)(a < b ? a : b), c = (uint32_t)(a < b ? b : a);
    uint32_t off = r * (n - 1) - r * (r + 1) / 2 + c - 1;
    return off < amb_bspr->pas_len ? amb_pas[off] : 255;
}
/* game_sound.c compute_combined_pas :1054-1086: (enc & 0x7F) x 256/127 < 256, i.e. the 7 bit value below 127 (bit 7 = unreachable). */
static int pas_audible(int enc) { return (enc & 0x7F) < 127; }

static int cluster_audible(int cam, int c) {
    if (cam < 0)
        return 0;
    if (amb_bspr->flags & AMB_BSP_HEAR_ALL)
        return 1;
    return pas_audible(pas_distance(cam, c));
}

static void pas_refresh(int cluster) {
    amb_cam_cluster = cluster;
    for (uint32_t c = 0; c < amb_bspr->cluster_count; c++)
        amb_cluster_audible[c] = cluster_audible(cluster, (int)c);
}

/* An emitter's cluster: the baked one, else the cluster around its position (-1 outside all). */
static int ssce_cluster(const amb_ssce_t *s, ambient_cluster_fn cluster_of) {
    if (s->cluster_plus1)
        return (int)s->cluster_plus1 - 1;
    return cluster_of ? cluster_of(s->pos) : -1;
}

/* ---- loops ---- */
static int loop_entry(int loop) {   /* sfx entry id of a bank loop, -1 not resident */
    if (loop < 0 || (uint32_t)loop >= amb_loop_rows) return -1;
    const amb_loop_t *l = &amb_loops[loop];
    if (l->block >= amb_block_rows || amb_block_first[l->block] == ~0u) return -1;
    return (int)(amb_block_first[l->block] + l->entry);
}

static void voice_free(amb_voice_t *v) {
    dce_memset(v, 0, sizeof(*v));
    v->chan = -1;
    v->loop = -1;
}

static void voice_stop(amb_voice_t *v) {
    if (v->chan >= 0)
        sfx_loop_stop(v->chan);   /* ramps to 0, then keys off */
    voice_free(v);
}

static int voice_start(amb_voice_t *v, int loop, int vol, int pan) {
    int entry = loop_entry(loop);
    if (entry < 0) return -1;
    int chan = sfx_loop_start((uint32_t)entry, vol, pan);
    if (chan < 0) return -1;
    voice_free(v);
    v->chan = chan;
    v->loop = loop;
    v->pan = pan;
    return 0;
}

/* ---- the bed ---- */
typedef struct { int loop; const amb_track_t *track; float gain; } bed_want_t;

/* The tracks of the bed's lsnd, one per loop clip (two tracks of one loop add their gain). */
static int bed_wants(bed_want_t *out, int max) {
    int n = 0;
    if (amb_bed_lsnd < 0) return 0;
    const amb_lsnd_t *ls = &amb_lsnds[amb_bed_lsnd];
    for (uint32_t i = 0; i < ls->track_count; i++) {
        const amb_track_t *t = &amb_tracks[ls->track_first + i];
        if (t->loop == NONE16 || loop_entry(t->loop) < 0) continue;
        int k = 0;
        while (k < n && out[k].loop != t->loop) k++;
        if (k < n) {
            out[k].gain += t->gain;
        } else if (n < max) {
            out[n].loop = t->loop; out[n].track = t; out[n].gain = t->gain; n++;
        }
    }
    return n;
}

static void bed_ramp(amb_voice_t *v, float goal, float fade_ms) {
    float ticks = fade_ms * 0.03f;
    if (ticks < 3.0f) ticks = 3.0f;
    float span = goal > v->gain ? goal - v->gain : v->gain - goal;
    if (span < 0.05f) span = 0.05f;
    v->goal = goal;
    v->rate = span / ticks;
}

static void bed_reconcile(void) {
    bed_want_t want[AMBIENT_BED_VOICES * 2];
    int n = bed_wants(want, (int)(sizeof(want) / sizeof(want[0])));
    uint8_t met[AMBIENT_BED_VOICES * 2] = {0};
    for (int i = 0; i < AMBIENT_BED_VOICES; i++) {
        amb_voice_t *v = &amb_bed[i];
        if (v->chan < 0) continue;
        int k = 0;
        while (k < n && want[k].loop != v->loop) k++;
        if (k < n) {
            met[k] = 1;
            if (v->leaving || v->track != want[k].track || v->goal != want[k].gain) {
                bed_ramp(v, want[k].gain, want[k].gain > v->gain ? want[k].track->fade_in_ms : want[k].track->fade_out_ms);
                v->leaving = 0;
                v->track = want[k].track;
            }
        } else if (!v->leaving) {   /* sound_refresh_looping STOP: fade out over fade_out, no stop sound */
            v->leaving = 1;
            bed_ramp(v, 0.0f, v->track ? v->track->fade_out_ms : 0);
        }
    }
    for (int k = 0; k < n; k++) {
        if (met[k]) continue;
        amb_voice_t *slot = NULL;
        for (int i = 0; i < AMBIENT_BED_VOICES && !slot; i++)
            if (amb_bed[i].chan < 0) slot = &amb_bed[i];
        if (!slot) {   /* evict the quietest voice that is already leaving */
            for (int i = 0; i < AMBIENT_BED_VOICES; i++)
                if (amb_bed[i].leaving && (!slot || amb_bed[i].gain < slot->gain)) slot = &amb_bed[i];
            if (!slot) continue;   /* every voice belongs to the new bed: a bank with more than 4 tracks is cut */
            voice_stop(slot);
        }
        const amb_track_t *t = want[k].track;
        int fade = t->flags & 1;   /* fade in at start */
        if (voice_start(slot, want[k].loop, fade ? 0 : to_volume(want[k].gain * amb_duck * amb_mute), 128) < 0) continue;
        slot->track = t;
        slot->gain = fade ? 0.0f : want[k].gain;
        if (fade) bed_ramp(slot, want[k].gain, t->fade_in_ms);
        else { slot->goal = want[k].gain; slot->rate = 1.0f; }
    }
}

static void bed_details_reset(void) {
    dce_memset(amb_bed_detail_next, 0, sizeof(amb_bed_detail_next));
    if (amb_bed_lsnd < 0) return;
    const amb_lsnd_t *ls = &amb_lsnds[amb_bed_lsnd];
    for (uint32_t k = 0; k < ls->detail_count && k < MAX_BED_DETAILS; k++) {
        const amb_detail_t *d = &amb_details[ls->detail_first + k];
        amb_bed_detail_next[k] = amb_now_ms + rand_range(d->period_lo, d->period_hi) * ls->period_scale * 1000.0f;
    }
}

static void bed_update(const ambient_view_t *view, int steps) {
    int lsnd = -1;
    if (view->cluster >= 0 && view->sound_env >= 0 && view->bg_palette >= 0 && (uint32_t)view->bg_palette < amb_bspr->palette_count) {
        uint16_t p = amb_palette[view->bg_palette];
        lsnd = p == NONE16 ? -1 : p;
    }
    if (lsnd != amb_bed_lsnd) {
        amb_bed_lsnd = lsnd;
        bed_details_reset();
    }
    bed_reconcile();
    for (int i = 0; i < AMBIENT_BED_VOICES; i++) {
        amb_voice_t *v = &amb_bed[i];
        if (v->chan < 0) continue;
        v->gain = approach(v->gain, v->goal, v->rate * (float)steps);
        if (v->leaving && v->gain <= 0.002f) {
            voice_stop(v);
            continue;
        }
        sfx_loop_set(v->chan, to_volume(v->gain * amb_duck * amb_mute), 128);
    }
}

/* ---- sound scenery ---- */
static void cand_add(amb_cand_t *c, int *n, int loop, int row, const amb_track_t *t, float gain) {
    for (int i = 0; i < *n; i++)
        if (c[i].loop == loop) {
            if (gain > c[i].gain) { c[i].row = row; c[i].track = t; c[i].gain = gain; }
            return;
        }
    if (*n < MAX_CAND) {
        c[*n] = (amb_cand_t){loop, row, t, gain};
        (*n)++;
        return;
    }
    int low = 0;
    for (int i = 1; i < *n; i++)
        if (c[i].gain < c[low].gain) low = i;
    if (gain > c[low].gain) c[low] = (amb_cand_t){loop, row, t, gain};
}

static amb_voice_t *sc_find(int loop) {
    for (int i = 0; i < AMBIENT_SSCE_VOICES; i++)
        if (amb_sc[i].chan >= 0 && amb_sc[i].loop == loop) return &amb_sc[i];
    return NULL;
}

static void ssce_update(const ambient_view_t *view, int steps) {
    amb_cand_t cand[MAX_CAND];
    int n = 0;
    for (uint32_t j = 0; j < amb_bspr->ssce_count; j++) {
        int cl = amb_row_cluster[j];
        if (cl < 0 || !amb_cluster_audible[cl]) continue;
        const amb_lsnd_t *ls = &amb_lsnds[amb_ssce[j].lsnd];
        if (!ls->track_count) continue;
        float d = distance3(view->cam, amb_ssce[j].pos);
        for (uint32_t i = 0; i < ls->track_count; i++) {
            const amb_track_t *t = &amb_tracks[ls->track_first + i];
            if (t->loop == NONE16 || d > t->max_dist || loop_entry(t->loop) < 0) continue;
            cand_add(cand, &n, t->loop, (int)j, t, t->gain * distance_law(d, t->min_dist));
        }
    }
    /* the best AMBIENT_SSCE_VOICES by gain; a loop that already sounds counts 30% more so two near-equal ones do not swap */
    int pick[AMBIENT_SSCE_VOICES];
    float score[MAX_CAND];
    for (int i = 0; i < n; i++)
        score[i] = cand[i].gain * (sc_find(cand[i].loop) ? HYSTERESIS : 1.0f);
    int picked = 0;
    for (int k = 0; k < AMBIENT_SSCE_VOICES; k++) {
        int best = -1;
        for (int i = 0; i < n; i++) {
            int taken = 0;
            for (int q = 0; q < picked; q++) taken |= pick[q] == i;
            if (!taken && cand[i].gain > 0.004f && (best < 0 || score[i] > score[best])) best = i;
        }
        if (best >= 0) pick[picked++] = best;
    }
    for (int i = 0; i < AMBIENT_SSCE_VOICES; i++) {   /* voices whose loop was not picked fade out */
        amb_voice_t *v = &amb_sc[i];
        if (v->chan < 0) continue;
        int in = 0;
        for (int q = 0; q < picked; q++) in |= cand[pick[q]].loop == v->loop;
        v->fade_goal = in ? 1.0f : 0.0f;
    }
    for (int q = 0; q < picked; q++) {
        const amb_cand_t *c = &cand[pick[q]];
        amb_voice_t *v = sc_find(c->loop);
        int pan = pan_toward(view->cam, view->right, amb_ssce[c->row].pos, c->track->min_dist);
        if (!v) {
            for (int i = 0; i < AMBIENT_SSCE_VOICES && !v; i++)
                if (amb_sc[i].chan < 0) v = &amb_sc[i];
            if (!v) {   /* take the slot of the voice that is fading out and quietest */
                for (int i = 0; i < AMBIENT_SSCE_VOICES; i++)
                    if (amb_sc[i].fade_goal == 0.0f && (!v || amb_sc[i].fade * amb_sc[i].dist_gain < v->fade * v->dist_gain)) v = &amb_sc[i];
                if (!v) continue;
                voice_stop(v);
            }
            int fade_in = c->track->flags & 1;
            if (voice_start(v, c->loop, fade_in ? 0 : to_volume(c->gain * amb_duck * amb_mute), pan) < 0) continue;
            v->fade = fade_in ? 0.0f : 1.0f;
        }
        v->track = c->track;
        v->row = c->row;
        v->dist_gain = c->gain;
        v->fade_goal = 1.0f;
        v->pan = pan;
    }
    for (int i = 0; i < AMBIENT_SSCE_VOICES; i++) {
        amb_voice_t *v = &amb_sc[i];
        if (v->chan < 0) continue;
        float rate = v->fade_goal > v->fade ? 1.0f / SSCE_FADE_IN_TICKS : 1.0f / SSCE_FADE_OUT_TICKS;
        v->fade = approach(v->fade, v->fade_goal, rate * (float)steps);
        if (v->fade_goal == 0.0f && v->fade <= 0.002f) {
            voice_stop(v);
            continue;
        }
        sfx_loop_set(v->chan, to_volume(v->dist_gain * v->fade * amb_duck * amb_mute), v->pan);
    }
}

/* ---- detail sounds ---- */
static int detail_room(void) {
    int live = 0;
    for (int i = 0; i < MAX_LIVE_DETAILS; i++) live += amb_live_until[i] > amb_now_ms;
    return live < MAX_LIVE_DETAILS;
}

static void detail_play(const amb_detail_t *d, int volume, int pan) {
    if (volume < 3 || !detail_room()) return;
    int chan = sfx_play(d->tag, volume, pan);
    if (chan < 0) return;
    uint32_t ms = sfx_duration_ms(d->tag);
    for (int i = 0; i < MAX_LIVE_DETAILS; i++)
        if (amb_live_until[i] <= amb_now_ms) {
            amb_live_until[i] = amb_now_ms + (float)(ms > 200 ? ms : 200);
            break;
        }
}

static float detail_period(const amb_lsnd_t *ls, const amb_detail_t *d) {
    return rand_range(d->period_lo, d->period_hi) * ls->period_scale * 1000.0f;
}

static void details_update(const ambient_view_t *view) {
    if (amb_bed_lsnd >= 0) {
        const amb_lsnd_t *ls = &amb_lsnds[amb_bed_lsnd];
        for (uint32_t k = 0; k < ls->detail_count && k < MAX_BED_DETAILS; k++) {
            const amb_detail_t *d = &amb_details[ls->detail_first + k];
            if (amb_now_ms < amb_bed_detail_next[k]) continue;
            detail_play(d, to_volume(d->gain * amb_duck), 128);   /* distance 0: centred on the listener */
            amb_bed_detail_next[k] = amb_now_ms + detail_period(ls, d) + (float)d->longest_ms;
        }
    }
    for (uint32_t j = 0; j < amb_bspr->ssce_count; j++) {
        const amb_lsnd_t *ls = &amb_lsnds[amb_ssce[j].lsnd];
        if (!ls->detail_count) continue;
        int cl = amb_row_cluster[j];
        if (cl < 0 || !amb_cluster_audible[cl]) {
            amb_row_armed[j] = 0;   /* the loop object is no longer serviced; it starts afresh when it is */
            continue;
        }
        float *next = &amb_row_detail_next[amb_row_detail_first[j]];
        if (!amb_row_armed[j]) {
            amb_row_armed[j] = 1;
            for (uint32_t k = 0; k < ls->detail_count; k++)
                next[k] = amb_now_ms + detail_period(ls, &amb_details[ls->detail_first + k]);
            continue;
        }
        float d = -1.0f;
        for (uint32_t k = 0; k < ls->detail_count; k++) {
            const amb_detail_t *dt = &amb_details[ls->detail_first + k];
            if (amb_now_ms < next[k]) continue;
            if (d < 0.0f) d = distance3(view->cam, amb_ssce[j].pos);
            if (d <= dt->max_dist)
                detail_play(dt, to_volume(dt->gain * distance_law(d, dt->min_dist) * amb_duck), pan_toward(view->cam, view->right, amb_ssce[j].pos, dt->min_dist));
            next[k] = amb_now_ms + detail_period(ls, dt) + (float)dt->longest_ms;
        }
    }
}

/* ---- public ---- */
static void release_tables(void) {
    free(amb_blob); free(amb_row_cluster); free(amb_cluster_audible); free(amb_row_detail_next);
    free(amb_row_detail_first); free(amb_row_armed);
    amb_blob = NULL; amb_row_cluster = NULL; amb_cluster_audible = NULL; amb_row_detail_next = NULL;
    amb_row_detail_first = NULL; amb_row_armed = NULL;
    amb_loops = NULL; amb_lsnds = NULL; amb_tracks = NULL; amb_details = NULL; amb_bspr = NULL;
    amb_palette = NULL; amb_ssce = NULL; amb_bsp_blocks = NULL; amb_pas = NULL; amb_block_names = NULL;
    amb_loop_rows = amb_block_rows = 0;
}

/* A play block's kind by its first 4 name bytes: ambl beds, ambs sound scenery emitters, the rest
 * details. */
static enum amb_block_kind block_kind(const char *name) {
    if (strncmp(name, "ambl", AMB_BLOCK_PREFIX_BYTES) == 0)
        return AMB_BLOCKS_BEDS;
    if (strncmp(name, "ambs", AMB_BLOCK_PREFIX_BYTES) == 0)
        return AMB_BLOCKS_EMITTERS;
    return AMB_BLOCKS_DETAILS;
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* An emitter block loads only while AMB_EMITTER_FLOOR stays free after it, so it never pushes out
 * a sound loaded before it. */
static int emitter_block_fits(const sfx_block_t *blk) {
    const uint32_t need = sfx_block_need_bytes(blk->first, blk->count);
    const uint32_t used = sfx_resident_bytes();
    return (uint64_t)used + need + AMB_EMITTER_FLOOR <= sfx_budget_bytes();
}
#endif

/* The BSP's play blocks of one kind, in the bank's order. One sequential read each, pinned until
 * the next sfx_enter_area. Beds first (docs/archive/audio/AUDIO_TIERS.md: every map keeps its bed).
 * Emitter blocks stop at the first that does not fit, so the bank's priority order holds.
 * Returns the blocks loaded. */
static unsigned preload_blocks(enum amb_block_kind kind) {
    unsigned loaded = 0;
    if (!amb_bspr || !amb_block_names) return 0;
    for (uint32_t k = 0; k < amb_bspr->block_count; k++) {
        uint16_t id = amb_bsp_blocks[k];
        char name[AMB_BLOCK_NAME_BYTES + 1];
        dce_memcpy(name, amb_block_names + AMB_BLOCK_NAME_BYTES * (size_t)id, AMB_BLOCK_NAME_BYTES);
        name[AMB_BLOCK_NAME_BYTES] = 0;
        if (block_kind(name) != kind)
            continue;
        if (amb_block_first[id] != ~0u)
            continue;
        sfx_block_t blk;
        int bi = sfx_block_find(name, &blk);
        if (bi < 0 || !sfx_block_in_area((uint32_t)bi))
            continue;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        if (kind == AMB_BLOCKS_EMITTERS && !emitter_block_fits(&blk))
            break;
#endif
        if (sfx_preload_block(blk.first, blk.count) > 0) {
            amb_block_first[id] = blk.first;
            loaded++;
        } else if (kind == AMB_BLOCKS_EMITTERS) {
            break;   /* later emitter blocks share clips with this one: keep the order strict */
        }
    }
    return loaded;
}

void ambient_defer_details(int on) { amb_defer_details = on; }
unsigned ambient_preload_details(void) {
    return amb_ready ? preload_blocks(AMB_BLOCKS_DETAILS) : 0;
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
static unsigned emitter_block_count(void) {
    unsigned n = 0;
    for (uint32_t k = 0; k < amb_bspr->block_count; k++) {
        const char *name = amb_block_names + AMB_BLOCK_NAME_BYTES * (size_t)amb_bsp_blocks[k];
        n += block_kind(name) == AMB_BLOCKS_EMITTERS;
    }
    return n;
}

unsigned ambient_preload_emitters(void) {
    if (!amb_ready)
        return 0;
    const unsigned total = emitter_block_count();
    if (!total)
        return 0;
    const unsigned loaded = preload_blocks(AMB_BLOCKS_EMITTERS);
    const uint32_t used = sfx_resident_bytes();
    printf("AMBIENT emitters: %u of %u blocks, %lu B resident, %ld B free\n", loaded, total,
           (unsigned long)used, (long)sfx_budget_bytes() - (long)used);
    return loaded;
}
#endif

void ambient_shutdown(void) {
    for (int i = 0; i < AMBIENT_BED_VOICES; i++) {
        if (amb_bed[i].chan >= 0) sfx_loop_kill(amb_bed[i].chan);
        voice_free(&amb_bed[i]);
    }
    for (int i = 0; i < AMBIENT_SSCE_VOICES; i++) {
        if (amb_sc[i].chan >= 0) sfx_loop_kill(amb_sc[i].chan);
        voice_free(&amb_sc[i]);
    }
    release_tables();
    amb_ready = 0;
    amb_bed_lsnd = -1;
    amb_acc = 0;
}

static int section_ok(size_t size, uint32_t off, uint32_t count, size_t row) {
    return off <= size && (size_t)count * row <= size - off;
}

int ambient_init(const char *bsp_name, const char *bank_path, ambient_cluster_fn cluster_of) {
    ambient_shutdown();
    for (int i = 0; i < AMBIENT_BED_VOICES; i++) voice_free(&amb_bed[i]);
    for (int i = 0; i < AMBIENT_SSCE_VOICES; i++) voice_free(&amb_sc[i]);
    amb_duck = 1.0f; amb_mute = amb_mute_goal = 1.0f; amb_paused = 0; amb_now_ms = 0; amb_acc = 0;
    amb_bed_lsnd = -1; amb_cam_cluster = -2; amb_rng = 0x1234567u;
    dce_memset(amb_live_until, 0, sizeof(amb_live_until));
    if (!bsp_name || !bank_path) return -1;
    FILE *f = sh4der_asset_fopen(bank_path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 84 || !(amb_blob = malloc((size_t)size))) { fclose(f); return -1; }
    int ok = loading_read(f, 0, amb_blob, (size_t)size);
    fclose(f);
    uint32_t hdr[1 + 9 + 10];
    if (!ok) goto fail;
    dce_memcpy(hdr, amb_blob + 4, sizeof(hdr));
    if (memcmp(amb_blob, "DCAB", 4) || hdr[0] != 1) goto fail;
    const uint32_t *cnt = hdr + 1, *off = hdr + 10;   /* loops lsnds tracks details bsps palettes ssce blocks bsp_blocks (pas offset last) */
    if (!section_ok((size_t)size, off[0], cnt[0], 16) || !section_ok((size_t)size, off[1], cnt[1], 32) ||
        !section_ok((size_t)size, off[2], cnt[2], 24) || !section_ok((size_t)size, off[3], cnt[3], 32) ||
        !section_ok((size_t)size, off[4], cnt[4], 40) || !section_ok((size_t)size, off[5], cnt[5], 2) ||
        !section_ok((size_t)size, off[6], cnt[6], 16) || !section_ok((size_t)size, off[7], cnt[7], 16) ||
        !section_ok((size_t)size, off[8], cnt[8], 2) || off[9] > (uint32_t)size)
        goto fail;
    if (cnt[7] > MAX_BLOCKS) goto fail;
    for (int s = 0; s < 9; s++)   /* the rows are read through typed pointers (floats): a misaligned section is an address error on the SH4 */
        if (off[s] & 3u) goto fail;
    amb_loops = (const amb_loop_t *)(amb_blob + off[0]);
    amb_lsnds = (const amb_lsnd_t *)(amb_blob + off[1]);
    amb_tracks = (const amb_track_t *)(amb_blob + off[2]);
    amb_details = (const amb_detail_t *)(amb_blob + off[3]);
    amb_loop_rows = cnt[0];
    amb_block_rows = cnt[7];
    const amb_bsp_t *rows = (const amb_bsp_t *)(amb_blob + off[4]);
    amb_bspr = NULL;
    for (uint32_t i = 0; i < cnt[4]; i++)
        if (!strncmp(rows[i].name, bsp_name, 16)) { amb_bspr = &rows[i]; break; }
    if (!amb_bspr) goto fail;
    const amb_bsp_t *b = amb_bspr;
    if ((uint32_t)b->palette_first + b->palette_count > cnt[5] || (uint32_t)b->ssce_first + b->ssce_count > cnt[6] ||
        (uint32_t)b->block_first + b->block_count > cnt[8] || (size_t)off[9] + b->pas_off + b->pas_len > (size_t)size)
        goto fail;
    amb_palette = (const uint16_t *)(amb_blob + off[5]) + b->palette_first;
    amb_ssce = (const amb_ssce_t *)(amb_blob + off[6]) + b->ssce_first;
    amb_bsp_blocks = (const uint16_t *)(amb_blob + off[8]) + b->block_first;
    amb_pas = b->pas_len ? amb_blob + off[9] + b->pas_off : NULL;
    for (uint32_t i = 0; i < b->palette_count; i++)   /* every index this BSP names must exist */
        if (amb_palette[i] != NONE16 && amb_palette[i] >= cnt[1]) goto fail;
    for (uint32_t i = 0; i < b->ssce_count; i++)
        if (amb_ssce[i].lsnd >= cnt[1]) goto fail;
    for (uint32_t i = 0; i < cnt[1]; i++)
        if ((uint32_t)amb_lsnds[i].track_first + amb_lsnds[i].track_count > cnt[2] ||
            (uint32_t)amb_lsnds[i].detail_first + amb_lsnds[i].detail_count > cnt[3]) goto fail;
    for (uint32_t i = 0; i < cnt[2]; i++)
        if (amb_tracks[i].loop != NONE16 && amb_tracks[i].loop >= cnt[0]) goto fail;
    for (uint32_t i = 0; i < cnt[0]; i++)
        if (amb_loops[i].block >= cnt[7]) goto fail;

    /* the BSP's play blocks: the sfx index names them (ambl<n>, ambd<n>): the beds, then the details (unless deferred: ambient_preload_details) */
    amb_block_names = (const char *)(amb_blob + off[7]);
    for (uint32_t i = 0; i < cnt[7]; i++) amb_block_first[i] = ~0u;
    for (uint32_t k = 0; k < b->block_count; k++)
        if (amb_bsp_blocks[k] >= cnt[7]) goto fail;
    preload_blocks(AMB_BLOCKS_BEDS);
    if (!amb_defer_details)
        preload_blocks(AMB_BLOCKS_DETAILS);

    amb_row_cluster = malloc((b->ssce_count + 1) * sizeof(int));
    amb_cluster_audible = calloc((size_t)b->cluster_count + 1, 1);
    amb_row_detail_first = malloc((b->ssce_count + 1) * sizeof(uint32_t));
    amb_row_armed = calloc((size_t)b->ssce_count + 1, 1);
    uint32_t details_total = 0;
    for (uint32_t j = 0; j < b->ssce_count; j++) {
        amb_row_detail_first[j] = details_total;
        details_total += amb_lsnds[amb_ssce[j].lsnd].detail_count;
    }
    amb_row_detail_next = calloc(details_total + 1, sizeof(float));
    if (!amb_row_cluster || !amb_cluster_audible || !amb_row_detail_first || !amb_row_armed || !amb_row_detail_next) goto fail;
    for (uint32_t j = 0; j < b->ssce_count; j++) {
        int c = ssce_cluster(&amb_ssce[j], cluster_of);
        amb_row_cluster[j] = c >= 0 && (uint32_t)c < b->cluster_count ? c : -1;   /* outside every cluster: never serviced */
    }
    amb_ready = 1;
    return 0;
fail:
    release_tables();
    return -1;
}

void ambient_update(float dt, const ambient_view_t *view) {
    if (!amb_ready || !view || amb_paused) return;
    amb_acc += dt;
    int steps = (int)(amb_acc * 30.0f + 0.001f);   /* 1/30 s added thirty times must give thirty ticks */
    if (steps <= 0) return;
    amb_acc = steps > MAX_STEPS ? 0.0f : amb_acc - (float)steps / 30.0f;
    if (steps > MAX_STEPS) steps = MAX_STEPS;
    amb_now_ms += (float)steps * TICK_MS;
    /* sound_manager.c :3429-3445 */
    float duck_goal = view->dialogue ? DUCK_GAIN : 1.0f;
#if OCEAN_GALLERY
    if (view->sea_gain > 0.0f) duck_goal *= view->sea_gain;   /* the sea's bed: louder at the shore */
#endif
    amb_duck = approach(amb_duck, duck_goal, (duck_goal < amb_duck ? DUCK_DOWN : DUCK_UP) * (float)steps);
    amb_mute = approach(amb_mute, amb_mute_goal, MUTE_STEP * (float)steps);
    if (view->cluster != amb_cam_cluster) pas_refresh(view->cluster);
    bed_update(view, steps);
    ssce_update(view, steps);
    details_update(view);
    sfx_loop_update();
}

void ambient_set_paused(int paused) {
    if (!amb_ready) return;
    paused = paused != 0;
    if (paused == amb_paused) return;
    amb_paused = paused;
    if (paused) {   /* silent now, phase kept */
        amb_mute = amb_mute_goal = 0.0f;
        for (int i = 0; i < AMBIENT_BED_VOICES; i++) if (amb_bed[i].chan >= 0) sfx_loop_set(amb_bed[i].chan, 0, amb_bed[i].pan ? amb_bed[i].pan : 128);
        for (int i = 0; i < AMBIENT_SSCE_VOICES; i++) if (amb_sc[i].chan >= 0) sfx_loop_set(amb_sc[i].chan, 0, amb_sc[i].pan);
        /* ambient_update does not run while paused, so a loop this module already told to stop (its ramp is sfx_loop_update's) would
         * hang at its last volume over the menu: run the ramp out now (255 / SFX_LOOP_RAMP_STEP steps, then the release). */
        for (int i = 0; i < 2 + 255 / SFX_LOOP_RAMP_STEP + 2 && sfx_loop_update() > 0; i++) {}
    } else {
        amb_mute_goal = 1.0f;
        amb_acc = 0.0f;
    }
}

uint32_t ambient_loop_count(void) {
    uint32_t n = 0;
    for (int i = 0; i < AMBIENT_BED_VOICES; i++) n += amb_bed[i].chan >= 0;
    for (int i = 0; i < AMBIENT_SSCE_VOICES; i++) n += amb_sc[i].chan >= 0;
    return n;
}

int ambient_bed_lsnd(void) { return amb_bed_lsnd; }

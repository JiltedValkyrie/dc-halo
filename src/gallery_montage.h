/* ONI DATABASE montages (2026-10-27): "Instead of listing each individual, load all four as montages, the idle montage will play first. Each animation should
 * have a little anim blend and pause in-between with Cortana's idle pose for a couple seconds before going to the next one (make sure they blend and are not harsh).
 * Let the user choose between the montages only and not individual anims. Once one montage is finished playing, queue the next one. So the first option then becomes
 * FULL SUITE for the montages. Can re-use this for other characters too so it just plays anims and idle between blending."
 *
 * A montage is an ordered list of the graph's clips. The ANIMATION row lists FULL SUITE (choice 0: every montage in order, looping to the first after the last), then
 * each montage (choice k: that montage, looped). Each clip: blend IN from the idle over GALLERY_BLEND_S (smoothstep), play once, blend OUT to the idle over
 * GALLERY_BLEND_S (its last frame held), then GALLERY_HOLD_S of the idle (the idle clip loops on under it all, never a frozen pose), then the next clip.
 * The pose blend is per node: the rotation nlerp (SH4ZAM, the short way round, normalised), the translation lerped. An entry with no montage table gets one
 * montage, ALL: every base clip but its idle, in graph order. Portable (no KOS; SH4ZAM for the math), host tested by tests/gallery_test.c. Halo: DCE
 * DEPARTURE (the viewer only; OpenCE has no model viewer). */
#ifndef DCE_GALLERY_MONTAGE_H
#define DCE_GALLERY_MONTAGE_H

#include <stdint.h>
#include <string.h>
#include "sh4zam/shz_sh4zam.h"
#include "anim.h"
#include "dce_mem.h"

#define GALLERY_MONTAGE_MAX 8          /* montages an entry */
#define GALLERY_MONTAGE_CLIPS 64       /* clips a montage */
#define GALLERY_BLEND_S 0.35f          /* seconds of each blend, in and out */
#define GALLERY_HOLD_S 2.0f            /* seconds of the idle between two clips */

typedef struct { char name[24]; uint16_t count; uint16_t clip[GALLERY_MONTAGE_CLIPS]; } gallery_montage_t;   /* clip: the graph's clip index */
typedef struct { gallery_montage_t m[GALLERY_MONTAGE_MAX]; int count; } gallery_montages_t;

enum { GMP_HOLD, GMP_BLEND_IN, GMP_PLAY, GMP_BLEND_OUT };
typedef struct {
    int choice;       /* 0 FULL SUITE, 1..count: that montage alone */
    int cur;          /* the montage playing (index into m) */
    int item;         /* its clip */
    int phase;        /* GMP_* */
    float phase_t;    /* seconds into the phase */
    float clip_t;     /* the clip's frame */
    float w_out;      /* the weight BLEND_OUT starts from (1, or less when a short clip ended inside its blend in) */
} gallery_mplayer_t;

/* 0 at 0, 1 at 1, monotonic, flat at both ends (ease in and out). */
static inline float gallery_blend_ease(float x) {
    return shz_smoothstepf(x, 0.0f, 1.0f);
}

/* The clip's weight against the idle this frame (0: the idle alone, 1: the clip alone). */
static inline float gallery_mplayer_weight(const gallery_mplayer_t *p) {
    switch (p->phase) {
        case GMP_BLEND_IN: return gallery_blend_ease(p->phase_t * (1.0f / GALLERY_BLEND_S));
        case GMP_PLAY: return 1.0f;
        case GMP_BLEND_OUT: return p->w_out * (1.0f - gallery_blend_ease(p->phase_t * (1.0f / GALLERY_BLEND_S)));
        default: return 0.0f;
    }
}

/* The montage FULL SUITE plays after `cur` (the next with clips, wrapping); -1 when none has a clip. */
static inline int gallery_montage_next(const gallery_montages_t *ms, int cur) {
    for (int k = 1; k <= ms->count; k++) {
        const int i = (cur + k) % ms->count;
        if (ms->m[i].count) return i;
    }
    return -1;
}

/* Starts `choice` from its first clip, after a hold of the idle. */
static inline void gallery_mplayer_start(gallery_mplayer_t *p, const gallery_montages_t *ms, int choice) {
    dce_memset(p, 0, sizeof(*p));
    p->choice = choice >= 0 && choice <= ms->count ? choice : 0;
    p->cur = p->choice ? p->choice - 1 : (ms->count && !ms->m[0].count ? gallery_montage_next(ms, 0) : 0);
    if (p->cur < 0) p->cur = 0;
    p->phase = GMP_HOLD;
    p->phase_t = GALLERY_HOLD_S - GALLERY_BLEND_S;   /* a short idle first */
}

/* The clip playing now (the graph's index), -1 in the hold or with nothing to play. */
static inline int gallery_mplayer_clip(const gallery_mplayer_t *p, const gallery_montages_t *ms) {
    if (p->phase == GMP_HOLD || p->cur < 0 || p->cur >= ms->count || p->item >= ms->m[p->cur].count) return -1;
    return ms->m[p->cur].clip[p->item];
}

/* Advances by dt seconds (already scaled by the speed; 0 while paused). frames(user, clip): the clip's frame count. */
static inline void gallery_mplayer_advance(gallery_mplayer_t *p, const gallery_montages_t *ms, float dt, int (*frames)(void *user, int clip), void *user) {
    if (!(dt > 0.0f) || !ms->count) return;
    p->phase_t += dt;
    const int clip = gallery_mplayer_clip(p, ms);
    const float last = clip >= 0 ? (float)(frames(user, clip) - 1) : 0.0f;
    if (p->phase == GMP_BLEND_IN || p->phase == GMP_PLAY) {
        p->clip_t += dt * ANIM_FPS;
        if (p->clip_t >= last) {   /* played once: hold its last frame and blend out */
            p->clip_t = last > 0.0f ? last : 0.0f;
            p->w_out = gallery_mplayer_weight(p);
            p->phase = GMP_BLEND_OUT;
            p->phase_t = 0.0f;
            return;
        }
        if (p->phase == GMP_BLEND_IN && p->phase_t >= GALLERY_BLEND_S) { p->phase = GMP_PLAY; p->phase_t -= GALLERY_BLEND_S; }
    } else if (p->phase == GMP_BLEND_OUT) {
        if (p->phase_t >= GALLERY_BLEND_S) { p->phase = GMP_HOLD; p->phase_t = 0.0f; p->item++; }
    } else if (p->phase_t >= GALLERY_HOLD_S) {   /* GMP_HOLD over: the next clip, the next montage at the end */
        if (p->cur >= ms->count || p->item >= ms->m[p->cur].count) {
            const int nxt = p->choice ? p->choice - 1 : gallery_montage_next(ms, p->cur);
            if (nxt < 0 || !ms->m[nxt].count) { p->phase_t = 0.0f; return; }   /* nothing to play: the idle goes on */
            p->cur = nxt;
            p->item = 0;
        }
        p->phase = GMP_BLEND_IN;
        p->phase_t = 0.0f;
        p->clip_t = 0.0f;
    }
}

/* out = idle blended toward clip by w, per node: the rotation nlerp (SH4ZAM, short way, normalised), the translation lerp. */
static inline void gallery_pose_blend(const anim_orient_t *idle, const anim_orient_t *clip, unsigned nodes, float w, anim_orient_t *out) {
    for (unsigned n = 0; n < nodes; n++) {
        const shz_quat_t a = shz_quat_init(idle[n].rot[3], idle[n].rot[0], idle[n].rot[1], idle[n].rot[2]);
        const shz_quat_t b = shz_quat_init(clip[n].rot[3], clip[n].rot[0], clip[n].rot[1], clip[n].rot[2]);
        const shz_quat_t q = shz_quat_nlerp(a, b, w);
        out[n].rot[0] = q.x; out[n].rot[1] = q.y; out[n].rot[2] = q.z; out[n].rot[3] = q.w;
        for (int k = 0; k < 3; k++) out[n].pos[k] = shz_lerpf(idle[n].pos[k], clip[n].pos[k], w);
    }
}

/* The generic table: one montage ALL of every listed clip but the idle, in list (graph) order. list / n: the viewer's base clip list (hidden clips dropped). */
static inline void gallery_montages_generic(gallery_montages_t *ms, const uint16_t *list, int n, int idle) {
    dce_memset(ms, 0, sizeof(*ms));
    gallery_montage_t *m = &ms->m[0];
    strcpy(m->name, "ALL");
    for (int i = 0; i < n && m->count < GALLERY_MONTAGE_CLIPS; i++)
        if ((int)list[i] != idle) m->clip[m->count++] = list[i];
    ms->count = m->count ? 1 : 0;
}

/* An IDLE montage with no clips in front of the table (2026-10-30: every character but Cortana opens on IDLE, not FULL SUITE; the player already keeps the idle going when the montage it was
 * given has no clip). FULL SUITE (choice 0) skips it (gallery_montage_next passes empty montages), the table's own montages follow it one place later. 0 and nothing done on an empty or full table. */
static inline int gallery_montages_add_idle(gallery_montages_t *ms) {
    if (ms->count <= 0 || ms->count >= GALLERY_MONTAGE_MAX) return 0;
    dce_memmove(&ms->m[1], &ms->m[0], (size_t)ms->count * sizeof(ms->m[0]));
    dce_memset(&ms->m[0], 0, sizeof(ms->m[0]));
    strcpy(ms->m[0].name, "IDLE");
    ms->count++;
    return 1;
}

/* A baked table (the montage index + 1 and the order of each listed clip, 0: in no montage; names[k] the k-th montage's name; build_gallery.py writes them
 * into the entry's row, format pending): the montages in index order, each clip by its order. Returns ms->count; 0 when the table names no clip (then
 * the caller takes gallery_montages_generic). */
static inline int gallery_montages_from_table(gallery_montages_t *ms, const uint16_t *list, int n, const uint8_t *montage_of, const uint8_t *order_of,
                                              const char *const *names, int name_count) {
    dce_memset(ms, 0, sizeof(*ms));
    if (!montage_of || !order_of) return 0;
    for (int k = 0; k < name_count && k < GALLERY_MONTAGE_MAX; k++) {
        gallery_montage_t *m = &ms->m[k];
        strncpy(m->name, names && names[k] ? names[k] : "MONTAGE", sizeof(m->name) - 1);
        for (int o = 0; o < 256 && m->count < GALLERY_MONTAGE_CLIPS; o++)
            for (int i = 0; i < n; i++)
                if (montage_of[i] == k + 1 && order_of[i] == o && m->count < GALLERY_MONTAGE_CLIPS) m->clip[m->count++] = list[i];
        if (m->count) ms->count = k + 1;
    }
    return ms->count;
}

/* Her baked table: the 'DCMT' row of the entry's gallery.pak animations (key GALLERY_MONTAGE_KEY | the graph's antr; tools/assets/h2_cortana_anims.py
 * read_montages is the Python mirror): 'DCMT' | u16 version 1 | u16 montage count | u16 entry count | u16 0; montage rows of 32 B (char name[24] NUL padded,
 * u16 first entry, u16 entry count, u32 0); entries of 4 B (s16 the graph's clip index, u8 montage, u8 order), grouped by montage in play order. A clip the
 * viewer's list does not hold (a hidden one, out of the graph) is skipped, an empty montage left out. Returns ms->count, 0 for a bad or empty blob. */
#define GALLERY_MONTAGE_KEY 0x50000000u
static inline int gallery_montages_from_dcmt(gallery_montages_t *ms, const uint8_t *b, uint32_t size, const uint16_t *list, int n) {
    dce_memset(ms, 0, sizeof(*ms));
    if (!b || size < 12 || memcmp(b, "DCMT", 4)) return 0;
    uint16_t version, count, entries;
    dce_memcpy(&version, b + 4, 2); dce_memcpy(&count, b + 6, 2); dce_memcpy(&entries, b + 8, 2);
    if (version != 1 || 12u + (uint32_t)count * 32u + (uint32_t)entries * 4u > size) return 0;
    const uint8_t *rows = b + 12, *ent = rows + (size_t)count * 32u;
    for (unsigned k = 0; k < count && ms->count < GALLERY_MONTAGE_MAX; k++) {
        uint16_t first, cnt;
        dce_memcpy(&first, rows + k * 32u + 24, 2); dce_memcpy(&cnt, rows + k * 32u + 26, 2);
        if ((uint32_t)first + cnt > entries) continue;
        gallery_montage_t *m = &ms->m[ms->count];
        dce_memset(m, 0, sizeof(*m));
        dce_memcpy(m->name, rows + k * 32u, sizeof(m->name) - 1);
        for (unsigned e = 0; e < cnt && m->count < GALLERY_MONTAGE_CLIPS; e++) {
            int16_t clip;
            dce_memcpy(&clip, ent + ((size_t)first + e) * 4u, 2);
            for (int i = 0; i < n; i++)
                if ((int)list[i] == clip) { m->clip[m->count++] = (uint16_t)clip; break; }
        }
        if (m->count) ms->count++;
    }
    return ms->count;
}

#endif

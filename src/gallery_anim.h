/* DREAMCAST MAGIC, animation (slice 1d; user 2026-10-22: "cycle between different animations and pause them too", "make sure root motion doesn't
 * play so characters don't walk off camera"). Portable but for src/anim.c (host tested by tests/gallery_test.c over the baked graphs of
 * assets_build when they are there). A DEPARTURE with the rest of the gallery: OpenCE plays one clip as the unit's state says; the viewer lists every
 * base clip of the model's own graph (anims.pak DCN2, the same data and player as the game: anim_orient_base / anim_world / rig_skin) and lets the
 * player pick, pause, step and slow it.
 *
 * CLIP LIST: entry 0 is the bind pose ("NO ANIMATION"); then every BASE clip of the graph in graph order (type 0 in the 48 byte table row, anim.c:7;
 * overlays are partial poses that need a base under them: the mouth, the weapon fire/ready layers). A model without a graph has the bind pose only.
 * A clip needing a weapon row or a stance (an elite's idle exists only under a weapon label) is simply a clip with that label in its name
 * ("stand ar idle"): the whole graph is the list.
 *
 * PLAYBACK: 30 Hz (ANIM_FPS) times the speed (1, 0.5, 0.25). Every clip repeats: at the last frame it goes to its loop frame when it has one, else to
 * frame 0 (OpenCE anim_step's LOOPED / RESTARTED). Paused: the frame holds; STEP moves one whole frame either way, wrapping.
 *
 * IN PLACE (always on in slice 1d). Findings (tools: tests/gallery_test.c, scan of every graph of the ten maps): the locomotion clips of the game
 * (move-front, turn, idle...) carry NO travel in the root node (node 0): OpenCE moves the unit with the clip's frame_info (dx dy dyaw per tick,
 * anim.h anim_damage_frame_info), which the port's pose never applies, so they already play in place. The clips that DO carry it in node 0 are the vehicle
 * ride clips (P-rider... enter / exit, CD-passenger... exit, B-driver exit...: up to 2.5 wu), the dives (2.2 wu) and the device position clips
 * (a door's 50 wu). In place removes, at sample time:
 *   - the root's horizontal translation: node 0's x, y are held at their frame 0 values. Vertical (z) is KEPT: it is the pose (a dive's arc, a jump, a
 *     crouch, an exit's climb down, the walk bob), the character stays within one body height of the origin and the pivot stays on the model.
 *   - the root's heading drift: the rotation about the vertical axis of root(t) * root(0)^-1 (measured in model space, so it does not depend on which way
 *     the pelvis' own axes point), as a LINEAR trend from frame 0 to the last frame. A gait's sway returns to where it started, so its trend is 0 and the
 *     sway is untouched; a clip that turns the body for good (a dive, an exit) loses the turn.
 * A clip with neither is byte for byte unchanged. The chest spring (secondary_motion.h) is driven from the posed skin: it still sees the limbs and the
 * torso nodes, whose motion is local to the root and so is not touched; only the root's drift is gone, and so it does not react to it. */
#ifndef DCE_GALLERY_ANIM_H
#define DCE_GALLERY_ANIM_H

#include <math.h>
#include <stdint.h>
#include <string.h>
#include "anim.h"

#define GALLERY_SPEEDS 3
static const float gallery_speed_values[GALLERY_SPEEDS] = { 1.0f, 0.5f, 0.25f };
static const char *const gallery_speed_names[GALLERY_SPEEDS] = { "1X", "0.5X", "0.25X" };

typedef struct {
    int count;        /* entries in the list: 1 (the bind pose) + the base clips */
    int pos;          /* the selected entry, 0 = the bind pose */
    float t;          /* the frame, fractional */
    int paused;
    int speed;        /* index into gallery_speed_values */
} gallery_anim_t;

/* The row of clip i in the graph's table (anim.c:7: name[32], frames u16, loop u16, next s16, type u16). */
static inline const char *gallery_clip_name(const anim_set_t *set, int clip) { return (const char *)(set->table + (size_t)clip * 48); }
static inline int gallery_clip_is_base(const anim_set_t *set, int clip) {
    uint16_t type;
    memcpy(&type, set->table + (size_t)clip * 48 + 38, 2);
    return type == 0;
}

/* A clip name as the panel shows it (user 2026-10-22: "text falling over on itself"): the raw tag string 'stand unarmed idle%1' loses its permutation suffix (%N) and
 * takes the case of the other labels (UPPER CASE, '_' as a space). cap includes the terminator. */
static inline void gallery_clip_label(const char *raw, char *out, size_t cap) {
    size_t n = 0;
    for (; raw[n] && n + 1 < cap; n++) {
        const char c = raw[n];
        out[n] = c == '_' ? ' ' : (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
    }
    out[n] = 0;
    size_t cut = n;   /* a trailing %N: the permutation of a clip, not a name */
    while (cut > 0 && out[cut - 1] >= '0' && out[cut - 1] <= '9') cut--;
    if (cut > 0 && cut < n && out[cut - 1] == '%') out[cut - 1] = 0;
    for (size_t k = strlen(out); k > 0 && out[k - 1] == ' '; k--) out[k - 1] = 0;
}

/* Removes every clip whose label (as the panel shows it) is `label` from list[0..n), keeping the order; the new count. The Halo 2 Chief's POSTER stand has its hands
 * the wrong way round (user 2026-10-24: "just hide that anim pose for Chief 2 for now"), so level_gallery drops it from his list. */
static inline int gallery_clips_drop(const anim_set_t *set, uint16_t *list, int n, const char *label) {
    int kept = 0;
    for (int i = 0; i < n; i++) {
        char shown[48];
        gallery_clip_label(gallery_clip_name(set, list[i]), shown, sizeof(shown));
        if (strcmp(shown, label)) list[kept++] = list[i];
    }
    return kept;
}

/* The list of base clips into out (room for set->anim_count entries), their count. NULL set: 0. */
static inline int gallery_clip_list(const anim_set_t *set, uint16_t *out) {
    int n = 0;
    for (int i = 0; set && i < set->anim_count; i++)
        if (gallery_clip_is_base(set, i)) out[n++] = (uint16_t)i;
    return n;
}

/* The clip a character starts on (user 2026-10-22: "all the characters are in their bind pose, at least give them a default nice pose"): its stand idle
 * (idle: anim_find_idle's clip of the graph), else any base clip with "idle" in its name, else the first base clip that is not a damage, death, vehicle ride
 * or fall clip; 0 (the bind pose) when there is nothing. -> the position in the list (1 + the index into list), as gallery_anim_reset takes it. */
static inline int gallery_clip_is_awkward(const char *name) {
    static const char *const bad[] = { "damage", "death", "dead", "die", "flinch", "knock", "ping", "airborne", "fall", "enter", "exit", "driver", "gunner",
                                       "passenger", "dive", "pose", NULL };
    for (const char *const *b = bad; *b; b++) if (strstr(name, *b)) return 1;
    return 0;
}
static inline int gallery_default_clip(const anim_set_t *set, const uint16_t *list, int clips, int idle) {
    for (int i = 0; i < clips; i++) if (list[i] == idle) return i + 1;
    for (int i = 0; i < clips; i++) if (strstr(gallery_clip_name(set, list[i]), "idle")) return i + 1;
    for (int i = 0; i < clips; i++) if (!gallery_clip_is_awkward(gallery_clip_name(set, list[i]))) return i + 1;
    return 0;
}

/* The position (1 + list index) of the clip named `name` (its graph name, a permutation suffix %N ignored), 0 none. */
static inline int gallery_clip_find(const anim_set_t *set, const uint16_t *list, int clips, const char *name) {
    const size_t n = name ? strlen(name) : 0;
    for (int i = 0; n && i < clips; i++) {
        const char *c = gallery_clip_name(set, list[i]);
        if (!strncmp(c, name, n) && (c[n] == 0 || c[n] == '%')) return i + 1;
    }
    return 0;
}

static inline void gallery_anim_reset(gallery_anim_t *a, int clips, int start_pos) {
    memset(a, 0, sizeof(*a));
    a->count = 1 + (clips > 0 ? clips : 0);
    a->pos = start_pos > 0 && start_pos < a->count ? start_pos : 0;
}

/* Previous / next entry, wrapping, from frame 0. */
static inline void gallery_anim_cycle(gallery_anim_t *a, int dir) {
    a->pos = (a->pos + (dir < 0 ? a->count - 1 : 1)) % a->count;
    a->t = 0.0f;
}
static inline void gallery_anim_pause_toggle(gallery_anim_t *a) { a->paused = !a->paused; }
static inline void gallery_anim_speed_cycle(gallery_anim_t *a) { a->speed = (a->speed + 1) % GALLERY_SPEEDS; }

/* One whole frame back or forward (the clip pauses first: stepping is for looking). frames / loop: the clip's. */
static inline void gallery_anim_step_frame(gallery_anim_t *a, int dir, int frames, int loop) {
    (void)loop;
    if (frames < 1) return;
    a->paused = 1;
    int f = (int)shz_floorf(a->t + 0.5f) + (dir < 0 ? -1 : 1);
    if (f < 0) f = frames - 1;
    else if (f > frames - 1) f = 0;
    a->t = (float)f;
}

/* Playback: advance by dt seconds of the selected speed unless paused. */
static inline void gallery_anim_advance(gallery_anim_t *a, int frames, int loop, float dt) {
    if (a->paused || frames < 2) { if (frames < 2) a->t = 0.0f; return; }
    a->t += dt * ANIM_FPS * gallery_speed_values[a->speed];
    const float last = (float)(frames - 1);
    while (a->t >= last) a->t -= last - (loop > 0 && loop < frames - 1 ? (float)loop : 0.0f);   /* to the loop frame, else to frame 0 (anim_step) */
    if (a->t < 0.0f) a->t = 0.0f;
}

/* ---- in place ---- */
static inline float gallery_heading_of(const float q[4]) {   /* the image of the x axis projected on the ground; for a rotation DELTA the heading change itself */
    anim_mat_t m;
    const float zero[3] = { 0.0f, 0.0f, 0.0f };
    anim_mat_from(q, zero, &m);
    return atan2f(m.elem[1], m.elem[0]);
}

/* node 0 of clip at frame t, with the root's horizontal travel and heading drift taken out (see the file comment). o: the set's node_count orientations. */
static inline void gallery_orient_in_place(const anim_set_t *set, int clip, float t, anim_orient_t o[]) {
    anim_orient_base(set, clip, t, o);
    const int frames = anim_frame_count(set, clip);
    if (clip < 0 || frames < 2) return;
    anim_orient_t first[ANIM_MAX_NODES], last[ANIM_MAX_NODES];
    anim_orient_base(set, clip, 0.0f, first);
    o[0].pos[0] = first[0].pos[0];   /* the root stays where frame 0 put it, vertical kept */
    o[0].pos[1] = first[0].pos[1];
    anim_orient_base(set, clip, (float)(frames - 1), last);
    /* delta = root(last) * root(0)^-1 in model space: its rotation about the vertical axis is the net turn of the clip */
    anim_mat_t m0, m1;
    anim_mat_from(first[0].rot, first[0].pos, &m0);
    anim_mat_from(last[0].rot, last[0].pos, &m1);
    const float *a = m0.elem, *b = m1.elem;   /* columns: the images of x, y, z */
    /* delta_xaxis = M1 * M0^T * x = sum over k of b_k * a_k.x  (M0^T x has components a_k . x) */
    const float dxx = b[0] * a[0] + b[3] * a[3] + b[6] * a[6], dxy = b[1] * a[0] + b[4] * a[3] + b[7] * a[6];
    const float net = atan2f(dxy, dxx);
    if (shz_fabsf(net) < 1e-4f) return;   /* no turn: untouched, byte for byte */
    const float drift = net * (t / (float)(frames - 1));
    /* root rotation = Rz(-drift) * root rotation, in the Halo convention (the matrix is the standard one of the conjugate): the conjugate rotation
     * composes on the other side, so build the quaternion of the matrix Rz(-drift) * M and read it back through anim_mat_from's convention. */
    const float half = -0.5f * drift, s = sinf(half), c = cosf(half);   /* the quaternion of Rz(-drift), xyzw, standard */
    const float rx = o[0].rot[0], ry = o[0].rot[1], rz = o[0].rot[2], rw = o[0].rot[3];
    /* anim_mat_from uses the standard matrix of the conjugate: R_matrix(q) = R_std(conj(q)). Wanted: Rz(-drift) * R_std(conj(q)) = R_std(zq * conj(q))
     * = R_std(conj(q * conj(zq))), so the new q = q * conj(zq) with zq = (0, 0, s, c). */
    const float zx = 0.0f, zy = 0.0f, zz = -s, zw = c;   /* conj(zq) */
    o[0].rot[0] = rw * zx + rx * zw + ry * zz - rz * zy;
    o[0].rot[1] = rw * zy - rx * zz + ry * zw + rz * zx;
    o[0].rot[2] = rw * zz + rx * zy - ry * zx + rz * zw;
    o[0].rot[3] = rw * zw - rx * zx - ry * zy - rz * zz;
}

/* The in place pose anchored at the model: a clip authored far from the model's own origin (the Flood Keyes' idle stands at (22, -107, -72) wu, a cinematic
 * placement) would carry the whole model off the pivot and out of the frame. When the clip's frame 0 root is farther from the bind root than limit (wu) the
 * root is re-anchored to the bind root, the motion kept relative to frame 0 (every axis); closer, it is gallery_orient_in_place unchanged. */
static inline void gallery_orient_anchored(const anim_set_t *set, int clip, float t, anim_orient_t o[], const float bind_root[3], float limit) {
    gallery_orient_in_place(set, clip, t, o);
    if (clip < 0) return;
    anim_orient_t first[ANIM_MAX_NODES];
    anim_orient_base(set, clip, 0.0f, first);
    const float dx = first[0].pos[0] - bind_root[0], dy = first[0].pos[1] - bind_root[1], dz = first[0].pos[2] - bind_root[2];
    if (dx * dx + dy * dy + dz * dz <= limit * limit) return;
    for (int k = 0; k < 3; k++) o[0].pos[k] = bind_root[k] + (o[0].pos[k] - first[0].pos[k]);
}

#endif

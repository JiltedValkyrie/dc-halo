/* Host test of src/gallery_anim.h (the viewer's clip list, pause / step / speed state machine and the in-place pose). Built by tests/test_gallery.py with
 * src/anim.c and SH4ZAM's software XMTRX. argv[1..]: anims.pak files of built maps (optional): their graphs are enumerated and every clip is checked. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gallery_anim.h"
#include "gallery_montage.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

/* The default clip of a character: its idle, else any idle, else the first fitting clip, never a damage / ride clip; 0 only when nothing fits. */
static void default_clip(void) {
    static uint8_t table[8 * 48];
    anim_set_t set;
    memset(&set, 0, sizeof(set));
    memset(table, 0, sizeof(table));
    set.table = table;
    const char *names[] = { "G-driver enter", "death_pose", "stand pistol idle", "move-front", "alert rifle idle", "flinch front", "dive", "turn-left" };
    for (int i = 0; i < 8; i++) strcpy((char *)table + i * 48, names[i]);   /* the type word at +38 is 0: a base clip */
    set.anim_count = 8;
    const uint16_t all[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };
    CHECK(gallery_default_clip(&set, all, 8, 2) == 3, "the graph's idle is the start");
    CHECK(gallery_default_clip(&set, all, 8, -1) == 3, "no idle given: the first clip with idle in its name");
    const uint16_t no_idle[5] = { 0, 1, 3, 5, 7 };
    CHECK(gallery_default_clip(&set, no_idle, 5, -1) == 3, "no idle at all: the first move clip, not enter / death / flinch (%d)", gallery_default_clip(&set, no_idle, 5, -1));
    const uint16_t only_bad[4] = { 0, 1, 5, 6 };
    CHECK(gallery_default_clip(&set, only_bad, 4, -1) == 0, "only ride / damage clips: the bind pose");
    CHECK(gallery_default_clip(&set, all, 0, -1) == 0, "no clips: the bind pose");
}

/* The Halo 2 Chief's POSTER stand is hidden (user 2026-10-24): dropped from the list by its label, the others keep their order. */
static void drop_poster(void) {
    static uint8_t table[3 * 48];
    anim_set_t set;
    memset(&set, 0, sizeof(set));
    memset(table, 0, sizeof(table));
    set.table = table;
    const char *names[] = { "ICONIC", "POSTER", "AIM" };
    for (int i = 0; i < 3; i++) strcpy((char *)table + i * 48, names[i]);
    set.anim_count = 3;
    uint16_t list[3] = { 0, 1, 2 };
    CHECK(gallery_clips_drop(&set, list, 3, "POSTER") == 2 && list[0] == 0 && list[1] == 2, "POSTER is dropped, ICONIC and AIM stay in order");
    uint16_t again[3] = { 0, 1, 2 };
    CHECK(gallery_clips_drop(&set, again, 3, "NOT HERE") == 3 && again[2] == 2, "a label that is not there drops nothing");
    CHECK(gallery_clips_drop(&set, again, 0, "POSTER") == 0, "an empty list stays empty");
}

static void state_machine(void) {
    default_clip();
    drop_poster();
    gallery_anim_t a;
    gallery_anim_reset(&a, 5, 3);
    CHECK(a.count == 6 && a.pos == 3 && !a.paused && a.speed == 0, "reset");
    gallery_anim_reset(&a, 0, 4);
    CHECK(a.count == 1 && a.pos == 0, "no graph: the bind pose only");
    gallery_anim_cycle(&a, 1);
    CHECK(a.pos == 0, "one entry wraps onto itself");
    gallery_anim_reset(&a, 4, 0);
    for (int i = 0; i < 5; i++) gallery_anim_cycle(&a, 1);
    CHECK(a.pos == 0, "next x count wraps to the bind pose");
    gallery_anim_cycle(&a, -1);
    CHECK(a.pos == 4, "previous from the bind pose is the last clip");
    a.t = 7.5f;
    gallery_anim_cycle(&a, 1);
    CHECK(a.t == 0.0f, "a new clip starts at frame 0");

    /* playback: 30 Hz, the three speeds, the loop frame and the restart */
    gallery_anim_reset(&a, 1, 1);
    gallery_anim_advance(&a, 31, 0, 0.1f);
    CHECK(fabsf(a.t - 3.0f) < 1e-4f, "1x: 0.1 s = 3 frames (%f)", a.t);
    gallery_anim_speed_cycle(&a);
    gallery_anim_advance(&a, 31, 0, 0.1f);
    CHECK(fabsf(a.t - 4.5f) < 1e-4f, "0.5x: 1.5 frames (%f)", a.t);
    gallery_anim_speed_cycle(&a);
    gallery_anim_advance(&a, 31, 0, 0.1f);
    CHECK(fabsf(a.t - 5.25f) < 1e-4f, "0.25x: 0.75 frames (%f)", a.t);
    gallery_anim_speed_cycle(&a);
    CHECK(a.speed == 0, "speeds wrap");
    a.t = 29.5f;
    gallery_anim_advance(&a, 31, 0, 0.1f);   /* passes the last frame (30): back to frame 0 */
    CHECK(a.t >= 0.0f && a.t < 3.0f, "no loop frame: restarts at 0 (%f)", a.t);
    a.t = 29.5f;
    gallery_anim_advance(&a, 31, 10, 0.1f);   /* a loop frame: back to it */
    CHECK(a.t >= 10.0f && a.t < 13.0f, "loop frame 10 (%f)", a.t);
    for (int i = 0; i < 1000; i++) gallery_anim_advance(&a, 31, 0, 0.033f);
    CHECK(a.t >= 0.0f && a.t < 30.0f, "stays in range (%f)", a.t);

    /* pause holds, step moves whole frames, both ways, wrapping */
    a.t = 12.0f;
    gallery_anim_pause_toggle(&a);
    gallery_anim_advance(&a, 31, 0, 1.0f);
    CHECK(a.paused && a.t == 12.0f, "paused holds");
    gallery_anim_step_frame(&a, 1, 31, 0);
    CHECK(a.t == 13.0f, "step forward");
    gallery_anim_step_frame(&a, -1, 31, 0);
    gallery_anim_step_frame(&a, -1, 31, 0);
    CHECK(a.t == 11.0f, "step back x2");
    a.t = 0.0f;
    gallery_anim_step_frame(&a, -1, 31, 0);
    CHECK(a.t == 30.0f, "step back from 0 wraps to the last frame");
    gallery_anim_step_frame(&a, 1, 31, 0);
    CHECK(a.t == 0.0f, "step forward from the last wraps to 0");
    gallery_anim_pause_toggle(&a);
    CHECK(!a.paused, "resume");
    gallery_anim_reset(&a, 2, 1);
    a.t = 5.0f;
    gallery_anim_step_frame(&a, 1, 31, 0);
    CHECK(a.paused, "stepping pauses");
    a.t = 3.0f; a.paused = 0;
    gallery_anim_advance(&a, 1, 0, 1.0f);
    CHECK(a.t == 0.0f, "a one frame clip holds frame 0");
}

static float net_turn(const anim_orient_t a[], const anim_orient_t b[]) {   /* the heading change from root a to root b, model space */
    anim_mat_t m0, m1;
    anim_mat_from(a[0].rot, a[0].pos, &m0);
    anim_mat_from(b[0].rot, b[0].pos, &m1);
    const float *p = m0.elem, *q = m1.elem;
    return atan2f(q[1] * p[0] + q[4] * p[3] + q[7] * p[6], q[0] * p[0] + q[3] * p[3] + q[6] * p[6]);
}

typedef struct { int graphs, clips, base, moved_xy, turned, untouched; float worst_xy, worst_turn; char moved_name[64], turned_name[64]; } scan_t;

static void scan_graph(const anim_set_t *set, scan_t *s) {
    s->graphs++;
    uint16_t list[512];
    const int n = gallery_clip_list(set, list);
    CHECK(n <= set->anim_count, "list size");
    for (int i = 0; i < n; i++) CHECK(list[i] < set->anim_count && gallery_clip_is_base(set, list[i]), "list entry %d", i);
    s->base += n;
    for (int k = 0; k < n; k++) {
        const int clip = list[k], frames = anim_frame_count(set, clip);
        s->clips++;
        if (frames < 2) continue;
        anim_orient_t raw[ANIM_MAX_NODES], ip[ANIM_MAX_NODES], first[ANIM_MAX_NODES], last_raw[ANIM_MAX_NODES], last_ip[ANIM_MAX_NODES];
        anim_orient_base(set, clip, 0.0f, first);
        float travel = 0.0f;
        int touched = 0;
        for (int f = 0; f < frames; f++) {
            anim_orient_base(set, clip, (float)f, raw);
            gallery_orient_in_place(set, clip, (float)f, ip);
            const float ex = raw[0].pos[0] - first[0].pos[0], ey = raw[0].pos[1] - first[0].pos[1];
            if (sqrtf(ex * ex + ey * ey) > travel) travel = sqrtf(ex * ex + ey * ey);
            /* in place: the root's horizontal position is the anchor's, the vertical one is the clip's own */
            CHECK(ip[0].pos[0] == first[0].pos[0] && ip[0].pos[1] == first[0].pos[1] && ip[0].pos[2] == raw[0].pos[2], "%s f%d root x y z", gallery_clip_name(set, clip), f);
            for (int node = 1; node < set->node_count; node++)   /* every other node is the clip's, local to the root */
                CHECK(!memcmp(&ip[node], &raw[node], sizeof(ip[node])), "%s f%d node %d", gallery_clip_name(set, clip), f, node);
            if (memcmp(&ip[0], &raw[0], sizeof(ip[0]))) touched = 1;
        }
        anim_orient_base(set, clip, (float)(frames - 1), last_raw);
        gallery_orient_in_place(set, clip, (float)(frames - 1), last_ip);
        const float turn_raw = net_turn(first, last_raw), turn_ip = net_turn(first, last_ip);
        CHECK(fabsf(turn_ip) < 0.03f || fabsf(turn_ip) < 0.05f * fabsf(turn_raw), "%s: heading change %f -> %f", gallery_clip_name(set, clip), turn_raw, turn_ip);
        if (travel > 0.02f) {
            s->moved_xy++;
            if (travel > s->worst_xy) { s->worst_xy = travel; snprintf(s->moved_name, sizeof(s->moved_name), "%s", gallery_clip_name(set, clip)); }
        }
        if (fabsf(turn_raw) > 1e-4f) {
            s->turned++;
            if (fabsf(turn_raw) > s->worst_turn) { s->worst_turn = fabsf(turn_raw); snprintf(s->turned_name, sizeof(s->turned_name), "%s", gallery_clip_name(set, clip)); }
        }
        if (travel == 0.0f && fabsf(turn_raw) <= 1e-4f) {   /* no root motion at all: the pose is byte for byte the raw one */
            s->untouched++;
            CHECK(!touched, "%s: no root motion, but the pose changed", gallery_clip_name(set, clip));
        }
    }
}

/* ONI DATABASE montages (gallery_montage.h): the blend weight, the pose blend, the player's sequence (idle hold, blend in, play once, blend out, the next clip,
   the next montage; FULL SUITE wraps, one montage loops), the generic table and the baked one. */
static int frames10(void *user, int clip) { (void)user; (void)clip; return 10; }
/* Her DCMT table (gallery_montage.h gallery_montages_from_dcmt): a synthetic blob in the build_gallery.py layout: two montages, a clip the list lacks skipped,
   an empty montage left out, a bad version refused. */
static void dcmt(void) {
    uint8_t b[12 + 3 * 32 + 5 * 4];
    memset(b, 0, sizeof(b));
    memcpy(b, "DCMT", 4);
    const uint16_t head[4] = { 1, 3, 5, 0 };
    memcpy(b + 4, head, sizeof(head));
    static const char *const names[3] = { "IDLE", "EMPTY", "HALO 2" };
    const uint16_t first[3] = { 0, 3, 3 }, cnt[3] = { 3, 0, 2 };
    for (int k = 0; k < 3; k++) {
        memcpy(b + 12 + k * 32, names[k], strlen(names[k]));
        memcpy(b + 12 + k * 32 + 24, &first[k], 2);
        memcpy(b + 12 + k * 32 + 26, &cnt[k], 2);
    }
    const int16_t clips[5] = { 20, 99, 7, 40, 41 };   /* 99: not in the list */
    for (int e = 0; e < 5; e++) memcpy(b + 12 + 3 * 32 + e * 4, &clips[e], 2);
    static const uint16_t list[5] = { 7, 20, 40, 41, 3 };
    gallery_montages_t ms;
    CHECK(gallery_montages_from_dcmt(&ms, b, sizeof(b), list, 5) == 2, "two montages (the empty one left out)");
    CHECK(!strcmp(ms.m[0].name, "IDLE") && ms.m[0].count == 2 && ms.m[0].clip[0] == 20 && ms.m[0].clip[1] == 7, "IDLE in play order, the unknown clip skipped");
    CHECK(!strcmp(ms.m[1].name, "HALO 2") && ms.m[1].count == 2 && ms.m[1].clip[1] == 41, "HALO 2");
    b[4] = 2;
    CHECK(gallery_montages_from_dcmt(&ms, b, sizeof(b), list, 5) == 0 && ms.count == 0, "version 2 refused");
    b[4] = 1;
    CHECK(gallery_montages_from_dcmt(&ms, b, 40, list, 5) == 0, "short blob refused");
}

static void montages(void) {
    dcmt();
    float prev = -1.0f;
    for (int i = 0; i <= 100; i++) {   /* the ease: 0 and 1 at the ends, monotonic */
        const float w = gallery_blend_ease((float)i / 100.0f);
        CHECK(w >= prev - 1e-6f, "ease monotonic at %d", i);
        prev = w;
    }
    CHECK(gallery_blend_ease(0.0f) == 0.0f && gallery_blend_ease(1.0f) == 1.0f && gallery_blend_ease(-1.0f) == 0.0f && gallery_blend_ease(2.0f) == 1.0f, "ease ends");
    anim_orient_t idle[2], clip[2], out[2];
    for (int n = 0; n < 2; n++) {   /* idle: the identity; clip: 90 degrees about z (xyzw) */
        idle[n] = (anim_orient_t){ { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f } };
        clip[n] = (anim_orient_t){ { 0.0f, 0.0f, 0.70710678f, 0.70710678f }, { 1.0f, 2.0f, 3.0f } };
    }
    clip[1].rot[2] = -clip[1].rot[2]; clip[1].rot[3] = -clip[1].rot[3];   /* the same rotation, the other sign: the blend must take the short way */
    for (int i = 0; i <= 10; i++) {
        const float w = (float)i / 10.0f;
        gallery_pose_blend(idle, clip, 2, w, out);
        for (int n = 0; n < 2; n++) {
            const float l = out[n].rot[0] * out[n].rot[0] + out[n].rot[1] * out[n].rot[1] + out[n].rot[2] * out[n].rot[2] + out[n].rot[3] * out[n].rot[3];
            CHECK(fabsf(l - 1.0f) < 1e-4f, "blend %d node %d normalised (%g)", i, n, (double)l);
            CHECK(fabsf(out[n].pos[1] - 2.0f * w) < 1e-5f, "translation lerp");
        }
        CHECK(fabsf(fabsf(out[0].rot[3]) - fabsf(out[1].rot[3])) < 1e-4f, "both signs blend alike (short way)");
    }
    gallery_pose_blend(idle, clip, 1, 0.0f, out);
    CHECK(fabsf(out[0].rot[3] - 1.0f) < 1e-5f && out[0].pos[0] == 0.0f, "w 0: the idle");
    gallery_pose_blend(idle, clip, 1, 1.0f, out);
    CHECK(fabsf(out[0].rot[2] - 0.70710678f) < 1e-4f && out[0].pos[0] == 1.0f, "w 1: the clip");

    static const uint16_t list[5] = { 7, 3, 9, 4, 5 };
    gallery_montages_t ms;
    gallery_montages_generic(&ms, list, 5, 9);
    CHECK(ms.count == 1 && ms.m[0].count == 4 && ms.m[0].clip[0] == 7 && ms.m[0].clip[2] == 4 && !strcmp(ms.m[0].name, "ALL"), "ALL: every clip but the idle, in order");
    {   /* her ask 2026-10-30: IDLE first (no clips), the idle alone; FULL SUITE still plays the rest */
        gallery_montages_t im = ms;
        CHECK(gallery_montages_add_idle(&im) == 1 && im.count == 2 && !strcmp(im.m[0].name, "IDLE") && im.m[0].count == 0 && !strcmp(im.m[1].name, "ALL") && im.m[1].count == 4, "IDLE montage in front, ALL after it");
        gallery_montages_t none;
        memset(&none, 0, sizeof(none));
        CHECK(gallery_montages_add_idle(&none) == 0 && none.count == 0, "no montage, no IDLE row (the row already says IDLE)");
        gallery_mplayer_t ip;
        gallery_mplayer_start(&ip, &im, 1);
        int played = 0;
        for (int step = 0; step < 4000; step++) { gallery_mplayer_advance(&ip, &im, 0.05f, frames10, NULL); if (gallery_mplayer_clip(&ip, &im) >= 0) played++; }
        CHECK(played == 0, "IDLE: 200 s and no clip played (%d)", played);
        gallery_mplayer_start(&ip, &im, 0);
        int all = 0;
        for (int step = 0; step < 4000; step++) { gallery_mplayer_advance(&ip, &im, 0.05f, frames10, NULL); if (gallery_mplayer_clip(&ip, &im) >= 0) all++; }
        CHECK(all > 0, "FULL SUITE with an IDLE montage in front still plays ALL");
    }
    static const uint8_t mont[5] = { 2, 1, 0, 1, 2 }, ord[5] = { 1, 0, 0, 1, 0 };
    static const char *const names[2] = { "IDLE", "TALK" };
    CHECK(gallery_montages_from_table(&ms, list, 5, mont, ord, names, 2) == 2, "two baked montages");
    CHECK(ms.m[0].count == 2 && ms.m[0].clip[0] == 3 && ms.m[0].clip[1] == 4 && ms.m[1].count == 2 && ms.m[1].clip[0] == 5 && ms.m[1].clip[1] == 7 &&
          !strcmp(ms.m[1].name, "TALK"), "each montage by its order");

    gallery_mplayer_t p;   /* FULL SUITE over the two: hold, then each clip in, play, out, hold; the next montage; back to the first */
    gallery_mplayer_start(&p, &ms, 0);
    CHECK(p.phase == GMP_HOLD && gallery_mplayer_clip(&p, &ms) < 0 && gallery_mplayer_weight(&p) == 0.0f, "starts in the idle");
    int seen[8], n = 0, last = -2, montage_wrap = 0;
    float wprev = 0.0f;
    for (int step = 0; step < 4000 && n < 8; step++) {
        gallery_mplayer_advance(&p, &ms, 1.0f / 60.0f, frames10, NULL);
        const int c = gallery_mplayer_clip(&p, &ms);
        const float w = gallery_mplayer_weight(&p);
        CHECK(w >= 0.0f && w <= 1.0f, "weight in range");
        CHECK(fabsf(w - wprev) < 0.2f, "no harsh jump (%g -> %g)", (double)wprev, (double)w);
        wprev = w;
        if (c >= 0 && c != last) seen[n++] = c;
        if (c >= 0) last = c;
        if (n >= 5 && seen[4] == 3) montage_wrap = 1;
    }
    CHECK(n >= 5 && seen[0] == 3 && seen[1] == 4 && seen[2] == 5 && seen[3] == 7 && montage_wrap, "FULL SUITE: IDLE's two, TALK's two, then IDLE again (%d)", n);
    gallery_mplayer_start(&p, &ms, 2);   /* TALK alone: loops 5, 7, 5, ... */
    n = 0; last = -2;
    for (int step = 0; step < 4000 && n < 4; step++) {
        gallery_mplayer_advance(&p, &ms, 1.0f / 60.0f, frames10, NULL);
        const int c = gallery_mplayer_clip(&p, &ms);
        if (c >= 0 && c != last) seen[n++] = c;
        if (c >= 0) last = c;
    }
    CHECK(n == 4 && seen[0] == 5 && seen[1] == 7 && seen[2] == 5 && seen[3] == 7, "one montage loops itself");
    gallery_mplayer_start(&p, &ms, 1);
    gallery_mplayer_advance(&p, &ms, 0.0f, frames10, NULL);
    CHECK(p.phase == GMP_HOLD && p.phase_t == GALLERY_HOLD_S - GALLERY_BLEND_S, "dt 0 (paused): nothing moves");
}

int main(int argc, char **argv) {
    state_machine();
    montages();
    scan_t s;
    memset(&s, 0, sizeof(s));
    for (int a = 1; a < argc; a++) {
        FILE *f = fopen(argv[a], "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        const long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        uint8_t *d = malloc((size_t)n);
        if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(d); continue; }
        fclose(f);
        uint32_t count;
        memcpy(&count, d + 4, 4);
        for (uint32_t i = 0; i < count; i++) {
            uint32_t key, off, size;
            memcpy(&key, d + 8 + i * 12, 4); memcpy(&off, d + 12 + i * 12, 4); memcpy(&size, d + 16 + i * 12, 4);
            if (!(key & 0x80000000u) || (key & 0x7FFFFFFFu) >= 0x20000000u) continue;   /* GRAPH_KEY | antr tag */
            anim_set_t set;
            if (anim_set_init(&set, d + off, size) == 0) scan_graph(&set, &s);
        }
        free(d);
    }
    if (s.graphs)
        printf("gallery_anim: %d graphs, %d base clips; %d carry root travel (worst %.2f wu %s), %d carry a net turn (worst %.2f rad %s), %d need no change\n",
               s.graphs, s.base, s.moved_xy, (double)s.worst_xy, s.moved_name, s.turned, (double)s.worst_turn, s.turned_name, s.untouched);
    if (failures) { printf("gallery_anim_test: %d failures\n", failures); return 1; }
    printf("gallery_anim_test: ok\n");
    return 0;
}

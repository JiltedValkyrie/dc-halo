/* Host test of src/gallery_anim.h (the viewer's clip list, pause / step / speed state machine and the in-place pose). Built by tests/test_gallery.py with
 * src/anim.c and SH4ZAM's software XMTRX. argv[1..]: anims.pak files of built maps (optional): their graphs are enumerated and every clip is checked. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gallery_anim.h"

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

int main(int argc, char **argv) {
    state_machine();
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

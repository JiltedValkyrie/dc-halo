#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../src/cinematic.h"

static unsigned use_of(const cinematic_model_use_t *uses, size_t count, uint32_t tag) {
    for (size_t i = 0; i < count; ++i)
        if (uses[i].tag == tag) return uses[i].flags;
    return 0;
}

static int has_tag(const uint32_t *tags, size_t count, uint32_t tag) {
    for (size_t i = 0; i < count; ++i)
        if (tags[i] == tag) return 1;
    return 0;
}

static const cinematic_actor_t *actor_of(uint32_t object) {
    const cinematic_frame_t *f = cinematic_frame();
    for (uint32_t i = 0; i < f->actor_count; ++i)
        if (f->actors[i].object_index == object) return &f->actors[i];
    return NULL;
}

/* A crewman-like model (208) is a card for some actors and a mesh for others in the same BSP, exactly the x10-alt a10b
 * case that used to abort the cutscene. The fixture (tests/test_cinematic.py mixed_fixture):
 *   tick 0, bsp 1: 208 card (obj 10), 208 mesh (11), 208 explicit mesh (12), 169 card (13), 77 mesh (14)
 *   tick 5, bsp 2: 99 created as a card and destroyed in the same tick (15); 55 card (16) re-created as a mesh at tick 8
 *   tick 6: actors 10-14 destroyed. */
static void check_mixed(unsigned scene) {
    cinematic_model_use_t uses[16];
    uint32_t tags[16];
    size_t n = cinematic_model_uses(scene, 1, uses, 16);
    assert(n == 3);
    assert(use_of(uses, n, 208) == (CINEMATIC_USE_CARD | CINEMATIC_USE_MESH | CINEMATIC_USE_MESH_FORCED)); /* mixed model, obj 12 explicit mesh */
    assert(use_of(uses, n, 169) == CINEMATIC_USE_CARD);
    assert(use_of(uses, n, 77) == CINEMATIC_USE_MESH);
    assert(use_of(uses, n, 99) == 0 && use_of(uses, n, 55) == 0); /* not yet created in bsp 1 */
    size_t cards = cinematic_card_model_tags(scene, 1, tags, 16);
    assert(cards == 2 && has_tag(tags, cards, 208) && has_tag(tags, cards, 169));
    size_t meshes = cinematic_mesh_model_tags(scene, 1, tags, 16);
    assert(meshes == 2 && has_tag(tags, meshes, 208) && has_tag(tags, meshes, 77));
    /* BSP 2: carried actors count (bsp switch at tick 5 with 10-14 still alive), a one-tick card still counts. */
    n = cinematic_model_uses(scene, 2, uses, 16);
    assert(n == 5);
    assert(use_of(uses, n, 208) == (CINEMATIC_USE_CARD | CINEMATIC_USE_MESH | CINEMATIC_USE_MESH_FORCED));
    assert(use_of(uses, n, 169) == CINEMATIC_USE_CARD && use_of(uses, n, 77) == CINEMATIC_USE_MESH);
    assert(use_of(uses, n, 99) == CINEMATIC_USE_CARD);
    assert(use_of(uses, n, 55) == (CINEMATIC_USE_CARD | CINEMATIC_USE_MESH)); /* CREATE resets the card */
    assert(cinematic_model_uses(scene, 0, uses, 16) == 0 && cinematic_model_uses(scene, 3, uses, 16) == 0);
    /* Bounded: truncated, never an overrun; NULL output is empty. */
    assert(cinematic_model_uses(scene, 1, uses, 1) == 1);
    assert(cinematic_card_model_tags(scene, 1, tags, 1) == 1 && cinematic_mesh_model_tags(scene, 1, tags, 0) == 0);
    assert(cinematic_model_uses(scene, 1, NULL, 4) == 0 && cinematic_card_model_tags(scene, 1, NULL, 4) == 0);
    assert(cinematic_model_uses(3, 1, uses, 16) == 0);
}

/* level.c cine_held_card_test in miniature: models 500 and 501 are weapon models of weapons.bin, the parent model 300 is a hero. */
static int test_held(uint32_t child, uint32_t parent) { return (child == 500 || child == 501) && parent != 300; }

int main(int argc, char **argv) {
    assert(argc >= 2);
    if (argc == 3 && !strcmp(argv[2], "reject")) {
        assert(cinematic_load(argv[1]) == -1);
        assert(cinematic_start(0) == -1);
        return 0;
    }
    assert(cinematic_load(argv[1]) == 0);
    if (argc == 3 && !strcmp(argv[2], "held")) {
        /* tests/test_cinematic.py held_fixture: a weapon model in a non-hero's hand counts as a CARD (not a mesh) in cinematic_model_uses, a hero's, an unattached one and a non-weapon
         * prop stay meshes, a detached weapon is a mesh again (the card use of ticks 0-4 stays), and without a test nothing is a held card (host tests, gameplay) */
        cinematic_model_use_t uses[16];
        cinematic_set_held_card_test(NULL);
        size_t n = cinematic_model_uses(0, 1, uses, 16);
        assert(n == 6 && use_of(uses, n, 500) == CINEMATIC_USE_MESH && use_of(uses, n, 208) == CINEMATIC_USE_MESH);
        cinematic_set_held_card_test(test_held);
        for (unsigned scene = 0; scene < 3; ++scene) {
            n = cinematic_model_uses(scene, 1, uses, 16);
            assert(n == 6);
            assert(use_of(uses, n, 500) == (CINEMATIC_USE_CARD | CINEMATIC_USE_MESH));   /* held until tick 5, a prop after the detach */
            assert(use_of(uses, n, 501) == CINEMATIC_USE_MESH);                           /* the hero's weapon */
            assert(use_of(uses, n, 502) == CINEMATIC_USE_MESH && use_of(uses, n, 503) == CINEMATIC_USE_MESH && use_of(uses, n, 208) == CINEMATIC_USE_MESH);
        }
        cinematic_set_held_card_test(NULL);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "reposition")) {
        /* tests/test_cinematic.py reposition_fixture: d40 x70's attach + detach of one tick keeps the parent until the next drawn pose (level.c cinematic_mount ->
         * cinematic_actor_pose), which puts the Chief on the seat marker and detaches (OpenCE objects.c:2180-2214); a teleport after it wins; a destroyed parent ends it */
        const float seat[3] = { 1, 2, 4 };
        assert(cinematic_start(0) == 0);
        assert(cinematic_update(6.0f / 30.0f) == 1);
        const cinematic_actor_t *chief = actor_of(30);
        assert(chief && chief->parent_object == 31 && chief->detach_pending && chief->position[0] == 556.0f);   /* not drawn yet: still on the fighter */
        cinematic_actor_pose(30, seat, 0.5f, 0, 0);
        chief = actor_of(30);
        assert(chief->parent_object == UINT32_MAX && !chief->detach_pending && chief->position[0] == 1.0f && chief->position[2] == 4.0f && chief->yaw == 0.5f);
        cinematic_actor_pose(30, (const float[3]){ 99, 99, 99 }, 0, 0, 0);
        assert(actor_of(30)->position[0] == 1.0f);   /* detached: a later pose call does not move him */
        assert(cinematic_update(5.0f / 30.0f) == 1);   /* tick 10: attach, detach, teleport */
        chief = actor_of(30);
        assert(chief->parent_object == UINT32_MAX && !chief->detach_pending && chief->position[0] == 7.0f);
        assert(cinematic_update(2.0f / 30.0f) == 1);   /* tick 12: attach, detach, the fighter destroyed */
        chief = actor_of(30);
        assert(!actor_of(31) && chief->parent_object == UINT32_MAX && !chief->detach_pending && chief->position[0] == 7.0f);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "recording")) {
        assert(cinematic_start(0) == 0);
        assert(cinematic_frame()->actor_count == 1);
        assert(cinematic_frame()->actors[0].recording_token == 1);
        assert(cinematic_update(3.0f / 30.0f) == 1);
        assert(cinematic_frame()->actors[0].recording_token == 2);
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(cinematic_frame()->actor_count == 1);
        assert(cinematic_update(2.0f / 30.0f) == 1);
        assert(cinematic_frame()->actor_count == 0);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "path")) {
        /* tests/test_cinematic.py path_fixture: actor 5 created at (1, 2, 3), a 10 sample path from tick 2 walking +0.5 wu a tick along x in clip 1
         * (frames 0..9), turning from 0 to 90 degrees, then holding its last sample; a second path from tick 12 starts where the first ended */
        assert(cinematic_start(0) == 0);
        assert(actor_of(5) && actor_of(5)->path == -1 && !actor_of(5)->locomotion_clip);
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(!actor_of(5)->locomotion_clip && fabsf(actor_of(5)->position[0] - 1.0f) < 1e-4f);
        assert(cinematic_update(1.0f / 30.0f) == 1);   /* tick 2: the path begins */
        assert(actor_of(5)->path == 0 && !strcmp(actor_of(5)->locomotion_clip, "alert pistol move-front") && actor_of(5)->locomotion_frame < 0.01f);
        assert(cinematic_update(2.5f / 30.0f) == 1);   /* tick 4.5: 2.5 samples in */
        const cinematic_actor_t *a = actor_of(5);
        assert(fabsf(a->position[0] - (1.0f + 1.25f)) < 1e-3f && fabsf(a->position[1] - 2.0f) < 1e-4f && fabsf(a->position[2] - 3.0f) < 1e-4f);
        assert(fabsf(a->yaw - 3.14159265f * 0.5f * (2.5f / 9.0f)) < 2e-3f);
        assert(a->locomotion_frame > 2.4f && a->locomotion_frame < 2.6f);
        {   /* cinematic_path_sample (level.c cinematic_footsteps): the clip and frame of the whole tick, none before the path or past its last sample */
            const char *clip = NULL;
            int frame = -1;
            assert(cinematic_path_sample(a, 4, &clip, &frame) && !strcmp(clip, "alert pistol move-front") && frame == 2);
            assert(cinematic_path_sample(a, 11, &clip, &frame) && frame == 9);
            assert(!cinematic_path_sample(a, 1, &clip, &frame) && !cinematic_path_sample(a, 12, &clip, &frame));
            assert(!cinematic_path_sample(NULL, 4, &clip, &frame) && cinematic_scene_has_paths(0) && !cinematic_scene_has_paths(99));
        }
        assert(cinematic_update(8.0f / 30.0f) == 1);   /* tick 12.5: the first path ended at tick 11 at x = 5.5, the second began there and is half a tick in */
        a = actor_of(5);
        assert(a->path == 1 && fabsf(a->position[0] - (1.0f + 4.5f + 0.25f)) < 2e-3f);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && (!strcmp(argv[2], "pathz") || !strcmp(argv[2], "pathz-ignored"))) {
        /* #288 tests/test_cinematic.py pathz_fixture: path_fixture with floor track 0 (+0.25 wu a tick) under PATH 0; PATH 1 has no track and starts where the
         * first ended (z 3 + 9 x 0.25), its height held. pathz-ignored: the track is 9 samples for a 10 sample path, so it is not used */
        const int used = !strcmp(argv[2], "pathz");
        assert(cinematic_start(0) == 0);
        assert(cinematic_update(2.0f / 30.0f) == 1);   /* tick 2: the path begins */
        assert(actor_of(5)->path == 0 && actor_of(5)->path_z == (used ? 0 : -1));
        assert(cinematic_update(2.5f / 30.0f) == 1);   /* tick 4.5: 2.5 samples in */
        const cinematic_actor_t *a = actor_of(5);
        assert(fabsf(a->position[0] - (1.0f + 1.25f)) < 1e-3f && fabsf(a->position[2] - (used ? 3.0f + 2.5f * 0.25f : 3.0f)) < 1e-3f);
        assert(cinematic_update(8.0f / 30.0f) == 1);   /* tick 12.5: the second path, from the first one's end */
        a = actor_of(5);
        assert(a->path == 1 && a->path_z == -1 && fabsf(a->position[2] - (used ? 3.0f + 9.0f * 0.25f : 3.0f)) < 1e-3f);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "animpath")) {
        /* tests/test_cinematic.py animpath_fixture: actor 5 plays clip 3 (10 frames) from tick 0 and gets PATH 0 at tick 20 (OpenCE: the user animation ended
         * at tick 9, units.c:10492, the recording's move clip drives it); actor 6 plays the same clip with no path and holds it; actor 5 plays clip 4
         * (30 frames) from tick 22 while it walks (a new user animation interrupts) and leaves it at tick 51 */
        assert(cinematic_start(0) == 0);
        assert(cinematic_update(5.0f / 30.0f) == 1);   /* tick 5 */
        assert(actor_of(5)->animation_index == 3 && actor_of(6)->animation_index == 3);
        assert(cinematic_update(16.0f / 30.0f) == 1);  /* tick 21: the path runs, the clip has finished */
        assert(actor_of(5)->path == 0 && actor_of(5)->animation_index == -1 && actor_of(5)->locomotion_clip &&
               !strcmp(actor_of(5)->locomotion_clip, "alert pistol move-front"));
        assert(actor_of(6)->animation_index == 3 && actor_of(6)->path == -1);
        assert(cinematic_update(4.0f / 30.0f) == 1);   /* tick 25 */
        assert(actor_of(5)->animation_index == 4 && fabsf(actor_of(5)->animation_end - 51.0f) < 1e-4f);
        assert(cinematic_update(25.5f / 30.0f) == 1);  /* tick 50.5 */
        assert(actor_of(5)->animation_index == 4);
        assert(cinematic_update(1.0f / 30.0f) == 1);   /* tick 51.5 */
        assert(actor_of(5)->animation_index == -1 && actor_of(6)->animation_index == 3);
        assert(!actor_of(5)->animation_loops && !actor_of(6)->animation_loops);
        assert(cinematic_update(4.0f / 30.0f) == 1);   /* tick 55.5: a looping clip (ANIMATION value[2] = 1) replaces actor 6's held one and never ends */
        assert(actor_of(6)->animation_index == 5 && actor_of(6)->animation_loops && actor_of(6)->animation_end > 1.0e30f);
        assert(cinematic_update(4.0f / 30.0f) == 1);   /* tick 59.6 */
        assert(actor_of(6)->animation_index == 5 && actor_of(6)->animation_loops && actor_of(5)->animation_index == -1);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "turn")) {
        /* tests/test_cinematic.py turn_fixture (#144 DEPARTURE, cinematic.h animation_turn): a clip's net turn is committed to the idle of a finished path only */
        assert(cinematic_start(0) == 0);
        assert(cinematic_update(8.0f / 30.0f) == 1);    /* tick 8: actor 6's clip ended at 6 while its path runs: the recorded yaw, no commit */
        assert(actor_of(6)->animation_index == -1 && actor_of(6)->path_turn == 0);
        assert(cinematic_update(12.0f / 30.0f) == 1);   /* tick 20: actor 5's clip plays on the held path */
        assert(actor_of(5)->animation_index == 3 && fabsf(actor_of(5)->yaw - 1.5707964f) < 1e-3f);
        assert(cinematic_update(2.0f / 30.0f) == 1);    /* tick 22: the clip ended at 21: the idle faces 90 degrees + 1 rad, and stays so */
        assert(actor_of(5)->animation_index == -1 && fabsf(actor_of(5)->yaw - 2.5707964f) < 1e-3f && actor_of(5)->path_turn == 8192);
        assert(cinematic_update(2.0f / 30.0f) == 1);    /* tick 24 */
        assert(fabsf(actor_of(5)->yaw - 2.5707964f) < 1e-3f);
        assert(fabsf(actor_of(6)->yaw - 1.5707964f) < 1e-3f);   /* actor 6: its path's last sample */
        assert(cinematic_update(2.0f / 30.0f) == 1);    /* tick 26: the teleport's yaw */
        assert(actor_of(5)->path == -1 && actor_of(5)->path_turn == 0 && fabsf(actor_of(5)->yaw - 0.3f) < 1e-6f);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "keyes")) {
        /* the real x10 pack: KEYES (actor 206) loops his magic seat's alert idle (clip 0) from tick 1305 (unit_set_seat "alert"), plays how_did_they (clip 1, 184 frames, once)
         * from tick 1510, his recording keyes_walk_1 starts at 1706;
         * OpenCE leaves the user animation at 1693, so from 1706 he walks in his own move clip, not as the held last frame */
        assert(cinematic_start(0) == 0);
        while (cinematic_frame()->elapsed * 30.0f < 1690.0f) assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(actor_of(206) && actor_of(206)->animation_index == 1 && !actor_of(206)->animation_loops);
        while (cinematic_frame()->elapsed * 30.0f < 1800.0f) assert(cinematic_update(1.0f / 30.0f) == 1);
        const cinematic_actor_t *k = actor_of(206);
        assert(k && k->path >= 0 && k->animation_index == -1 && k->locomotion_clip);
        printf("keyes at 1800: %s frame %.1f\n", k->locomotion_clip, (double)k->locomotion_frame);
        assert(!strcmp(k->locomotion_clip, "alert unarmed move-front"));
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "novpath")) {
        /* the vpath_fixture timeline without cinematic_vpaths.bin (an older pack, or no baker): VPATH events find no path and the actor keeps its pose */
        assert(cinematic_start(0) == 0);
        for (int i = 0; i < 70; ++i) assert(cinematic_update(1.0f / 30.0f) >= 0);
        assert(actor_of(7) && actor_of(7)->vpath == -1);
        assert(fabsf(actor_of(7)->position[0] - 9.0f) < 1e-4f && fabsf(actor_of(7)->position[2] - 7.0f) < 1e-4f);   /* the MOVE of tick 40 is the last thing that moved it */
        cinematic_unload();
        return 0;
    }
    if (argc == 4 && !strcmp(argv[2], "vpath")) {
        /* tests/test_cinematic_vehicles.py vpath_fixture: actor 7 is created at (100, 100, 100), a 41 tick DCVP path starts at tick 3, recording_kill at tick 30 freezes
         * it, object_teleport at tick 40 clears it, a second path starts at tick 45.  argv[3] lists "elapsed x y z yaw pitch roll" for elapsed = 0.25 + k / 2 ticks
         * (the python reference reader of the same DCVP files). */
        FILE *expected = fopen(argv[3], "r");
        assert(expected);
        assert(cinematic_start(0) == 0);
        assert(actor_of(7) && actor_of(7)->vpath == -1);
        double t, x, y, z, yaw, pitch, roll;
        unsigned rows = 0, followed = 0;
        float previous = 0;
        while (fscanf(expected, "%lf %lf %lf %lf %lf %lf %lf", &t, &x, &y, &z, &yaw, &pitch, &roll) == 7) {
            float want = (float)t, dt = (want - previous) / 30.0f;
            previous = want;
            assert(cinematic_update(dt) == 1);
            const cinematic_actor_t *a = actor_of(7);
            assert(a);
            assert(fabs(a->position[0] - x) < 1e-3 && fabs(a->position[1] - y) < 1e-3 && fabs(a->position[2] - z) < 1e-3);
            assert(fabs(a->yaw - yaw) < 1e-3 && fabs(a->pitch - pitch) < 1e-3 && fabs(a->roll - roll) < 1e-3);   /* shz_atan2f alone is 0.01 off: atan2_refined */
            followed += a->vpath >= 0;
            ++rows;
        }
        fclose(expected);
        assert(rows > 100 && followed > 50);
        assert(actor_of(7)->vpath == 1);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "mixed")) {
        for (unsigned scene = 0; scene < 3; ++scene) check_mixed(scene);
        /* The runtime keeps the per-actor representation: card, default (CREATE resets), explicit mesh. */
        assert(cinematic_start(0) == 0);
        assert(actor_of(10) && actor_of(10)->representation == 2 && actor_of(10)->model_tag == 208);
        assert(actor_of(11) && actor_of(11)->representation == 0 && actor_of(11)->model_tag == 208);
        assert(actor_of(12) && actor_of(12)->representation == 1 && actor_of(12)->model_tag == 208);
        assert(actor_of(13) && actor_of(13)->representation == 2 && actor_of(13)->model_tag == 169);
        assert(cinematic_update(5.1f / 30.0f) == 1);
        assert(cinematic_frame()->bsp == 2);
        assert(actor_of(16) && actor_of(16)->representation == 2);
        assert(cinematic_update(4.0f / 30.0f) == 1);
        assert(!actor_of(10) && !actor_of(11) && actor_of(16) && actor_of(16)->representation == 0);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "screen")) {
        /* tests/test_cinematic.py screen_fixture: OP_NEAR into frame.near_clip, OP_FADE into frame.fade_argb (player_effects.c:755-771:
         * cosine transition, a fade in ends after its ticks, a fade out holds) */
        const cinematic_frame_t *f;
        assert(cinematic_start(0) == 0);
        f = cinematic_frame();
        assert(f->near_clip == 0 && f->fade_argb == 0xff000000u);           /* fade_out 0 0 0 0: black at once */
        assert(cinematic_update(2.01f / 30.0f) == 1);                        /* every later step lands 0.01 tick past its tick */
        assert(f->fade_argb == 0xffffffffu);                                 /* the fade in from white starts opaque */
        assert(cinematic_update(3.0f / 30.0f) == 1);                         /* tick 5 */
        assert(fabsf(f->near_clip - 0.01f) < 1e-6f);
        assert(cinematic_update(2.0f / 30.0f) == 1);                         /* tick 7: half way, cosine 0.5 */
        unsigned a = f->fade_argb >> 24;
        assert(a >= 126 && a <= 129 && (f->fade_argb & 0xffffff) == 0xffffff);
        assert(cinematic_update(1.0f / 30.0f) == 1);                         /* tick 8: x 0.6, 1 - (1 - cos 0.6 pi) / 2 = 0.345 */
        a = f->fade_argb >> 24;
        assert(a >= 86 && a <= 90);
        assert(cinematic_update(1.0f / 30.0f) == 1);                         /* tick 9: the near clip back to the default */
        assert(f->near_clip == 0);
        assert(cinematic_update(3.5f / 30.0f) == 1);                         /* tick 12.5: past the fade in's 10 ticks */
        assert(f->fade_argb == 0);
        assert(cinematic_update(16.5f / 30.0f) == 1);                        /* tick 29: half of the 30 tick fade out */
        a = f->fade_argb >> 24;
        assert(a >= 126 && a <= 129 && (f->fade_argb & 0xffffff) == 0xcc00ffu);
        assert(cinematic_update(20.0f / 30.0f) == 1);                        /* tick 49: the fade out holds its colour */
        assert(f->fade_argb == 0xffcc00ffu);
        cinematic_stop();
        assert(cinematic_frame()->fade_argb == 0 && cinematic_frame()->near_clip == 0);
        assert(cinematic_start(0) == 0 && cinematic_frame()->fade_argb == 0xff000000u);   /* a restart replays from the scene start */
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "screenfx")) {
        /* tests/test_cinematic.py screen_fx_fixture: OP_SCREEN_FX start / set_filter / tint / stop through validate_event and the ramp of
         * rasterizer_cinematics.c get_cinematic_parameters (:286-385): lo -> hi over the seconds of game time, time 0 = at once, black tint = green, stop = off */
        const cinematic_frame_t *f;
        assert(cinematic_start(0) == 0);
        f = cinematic_frame();
        assert(f->screen_light == 1.0f && f->screen_desat == 1.0f);            /* tick 0: set_filter 1 -> 0 over 2 s, fraction 0 */
        assert(f->screen_tint[0] == 0 && f->screen_tint[1] == 1.0f && f->screen_tint[2] == 0);   /* tint 0 0 0 reads as green */
        assert(cinematic_update(30.01f / 30.0f) == 1);                         /* 1 s: half way */
        assert(fabsf(f->screen_light - 0.5f) < 0.01f && fabsf(f->screen_desat - 0.5f) < 0.01f);
        assert(cinematic_update(40.0f / 30.0f) == 1);                          /* tick 70: the ramp has ended at 0 = no filter */
        assert(f->screen_light == 0 && f->screen_desat == 0);
        assert(cinematic_update(10.0f / 30.0f) == 1);                          /* tick 80: set_filter 0 -> 1 with time 0 = 1 at once */
        assert(f->screen_light == 1.0f && f->screen_desat == 1.0f);
        assert(cinematic_update(5.0f / 30.0f) == 1);                           /* tick 85: the tint is a direct store */
        assert(f->screen_tint[0] == 1.0f && f->screen_tint[1] == 1.0f && f->screen_tint[2] == 0);
        assert(cinematic_update(5.0f / 30.0f) == 1);                           /* tick 90: stop, the effect is gone the same frame */
        assert(f->screen_light == 0 && f->screen_desat == 0);
        cinematic_stop();
        assert(cinematic_start(0) == 0 && cinematic_frame()->screen_light == 1.0f);   /* a restart replays from the scene start */
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "playfx")) {
        /* #364: the gameplay screen filter (cinematic_play_screen_fx, CAMP_SCREEN_FX). OpenCE keeps one state (rasterizer_cinematics.c:122): the scene's end hands its control,
         * tint and the filter it reached to play, held; play's set_filter ramps on the game tick; stop ends it; a new map clears it */
        float light = 0, desat = 0, tint[3];
        assert(!cinematic_play_screen_fx_frame(0, &light, &desat, tint));       /* nothing before any call */
        assert(cinematic_start(0) == 0);
        assert(cinematic_update(30.01f / 30.0f) == 1);                          /* tick 30: half way down */
        cinematic_stop();                                                       /* the scene ends with control on */
        assert(cinematic_play_screen_fx_frame(500, &light, &desat, tint));
        assert(fabsf(light - 0.5f) < 0.01f && fabsf(desat - 0.5f) < 0.01f);    /* held where the ramp was */
        assert(tint[0] == 0 && tint[1] == 1.0f && tint[2] == 0);                /* the black tint still reads green */
        const float filter[6] = { 1, 0, 1, 0, 1, 1.0f }, purple[6] = { 0.8f, 0, 1, 0, 0, 0 }, none[6] = { 0 };
        cinematic_play_screen_fx(3, 0, purple, 1000);                           /* a50 mission_gravity_room: tint, then set_filter 1 -> 0 over 1 s */
        cinematic_play_screen_fx(2, 0, filter, 1000);
        assert(cinematic_play_screen_fx_frame(1000, &light, &desat, tint) && light == 1.0f && desat == 1.0f && tint[0] == 0.8f && tint[2] == 1.0f);
        assert(cinematic_play_screen_fx_frame(1015, &light, &desat, tint) && fabsf(light - 0.5f) < 1e-4f);
        assert(!cinematic_play_screen_fx_frame(1030, &light, &desat, tint));    /* the ramp ended at 0: no filter */
        cinematic_play_screen_fx(2, 0, filter, 1040);
        cinematic_play_screen_fx(1, 0, none, 1041);                             /* stop: off at once, the state kept */
        assert(!cinematic_play_screen_fx_frame(1041, &light, &desat, tint));
        cinematic_play_screen_fx(0, 0, none, 1042);                             /* start without clear: the tint stays */
        assert(cinematic_play_screen_fx_frame(1042, &light, &desat, tint) && tint[0] == 0.8f);
        cinematic_play_screen_fx(0, 1, none, 1043);                             /* start with clear: the tint goes (green) */
        assert(cinematic_play_screen_fx_frame(1043, &light, &desat, tint) && tint[0] == 0 && tint[1] == 1.0f);
        assert(cinematic_start(0) == 0 && cinematic_frame()->screen_light == 1.0f);   /* a scene keeps its own state: play's does not leak in */
        cinematic_update(90.01f / 30.0f);                                       /* tick 90: the scene's stop */
        cinematic_stop();
        assert(!cinematic_play_screen_fx_frame(2000, &light, &desat, tint));    /* its stop reached play */
        cinematic_play_screen_fx(0, 0, none, 2001);
        assert(cinematic_play_screen_fx_frame(2001, &light, &desat, tint));     /* the state is still there */
        cinematic_unload();                                                     /* a new map */
        assert(!cinematic_play_screen_fx_frame(2002, &light, &desat, tint));
        cinematic_play_screen_fx(0, 0, none, 2003);
        assert(!cinematic_play_screen_fx_frame(2003, &light, &desat, tint));    /* cleared: start alone draws nothing */
        cinematic_play_screen_fx_reset();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "videofx")) {
        /* tests/test_cinematic.py video_fx_fixture: OP_SCREEN_FX arg 4 (set_video, rasterizer_cinematics.c:409-461) through validate_event; it wipes the filter, set_filter wipes it,
         * start with clear zeroes it, stop ends it; overbright 0 / 1 / 2 reads as screen_video 1 / 2 / 3 */
        const cinematic_frame_t *f;
        assert(cinematic_start(0) == 0);
        f = cinematic_frame();
        assert(f->screen_video == 0 && f->screen_light == 1.0f && f->screen_desat == 1.0f);   /* tick 0: the filter ramp */
        assert(cinematic_update(20.01f / 30.0f) == 1);                           /* tick 20: set_video 2 (4x), noise 1: the filter is wiped */
        assert(f->screen_video == 3 && f->screen_noise == 1.0f && f->screen_light == 0 && f->screen_desat == 0 && f->screen_video_tick == 20);
        assert(cinematic_update(20.0f / 30.0f) == 1);                            /* tick 40: set_filter wipes the video */
        assert(f->screen_video == 0 && fabsf(f->screen_light - 1.0f) < 0.01f);   /* the ramp restarts at 1 */
        assert(cinematic_update(20.0f / 30.0f) == 1);                            /* tick 60: set_video 1 (2x), noise 0.5 */
        assert(f->screen_video == 2 && fabsf(f->screen_noise - 0.5f) < 1e-6f && f->screen_light == 0 && f->screen_video_tick == 60);
        assert(cinematic_update(2.0f / 30.0f) == 1);                             /* tick 62: the tick follows the clock */
        assert(f->screen_video == 2 && f->screen_video_tick == 62);
        assert(cinematic_update(18.0f / 30.0f) == 1);                            /* tick 80: start with clear zeroes the video */
        assert(f->screen_video == 0);
        assert(cinematic_update(10.0f / 30.0f) == 1);                            /* tick 90: set_video 0 (no boost), noise 0: scanlines only */
        assert(f->screen_video == 1 && f->screen_noise == 0);
        assert(cinematic_update(10.0f / 30.0f) == 1);                            /* tick 100: stop */
        assert(f->screen_video == 0);
        cinematic_stop();
        assert(cinematic_start(0) == 0 && cinematic_frame()->screen_video == 0);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "playereffect")) {
        /* tests/test_cinematic.py player_effect_fixture: OP_SHAKE / OP_RUMBLE (player_effects.c scripted_player_effect_*) reach level.c as CINEMATIC_PLAYER_EFFECT, in tick order */
        cinematic_event_t ev;
        assert(cinematic_start(0) == 0);
        assert(!cinematic_pop_event(&ev));                                   /* nothing before tick 2 */
        assert(cinematic_update(2.01f / 30.0f) == 1);
        assert(cinematic_pop_event(&ev) && ev.type == CINEMATIC_PLAYER_EFFECT && ev.tag == CINEMATIC_FX_TRANSLATION);
        assert(fabsf(ev.pos[0] - 0.01f) < 1e-6f && fabsf(ev.pos[1] - 0.02f) < 1e-6f && fabsf(ev.pos[2] - 0.03f) < 1e-6f);
        assert(cinematic_pop_event(&ev) && ev.type == CINEMATIC_PLAYER_EFFECT && ev.tag == CINEMATIC_FX_ROTATION);
        assert(ev.pos[0] == 1.5f && ev.pos[1] == 2.5f && ev.pos[2] == 3.5f);   /* degrees, as the script gives them */
        assert(!cinematic_pop_event(&ev));
        assert(cinematic_update(1.0f / 30.0f) == 1);                         /* tick 3 */
        assert(cinematic_pop_event(&ev) && ev.type == CINEMATIC_PLAYER_EFFECT && ev.tag == CINEMATIC_FX_RUMBLE_SET && ev.pos[0] == 0.5f && ev.pos[1] == 0.25f);
        assert(cinematic_update(1.0f / 30.0f) == 1);                         /* tick 4 */
        assert(cinematic_pop_event(&ev) && ev.type == CINEMATIC_PLAYER_EFFECT && ev.tag == CINEMATIC_FX_RUMBLE_START && fabsf(ev.pos[0] - 0.8f) < 1e-6f && ev.pos[1] == 2.0f);
        assert(!cinematic_pop_event(&ev));
        assert(cinematic_update(1.0f / 30.0f) == 1);                         /* tick 5: device_set_position of machine 10 to 1 (OP_DEVICE) */
        assert(cinematic_pop_event(&ev) && ev.type == CINEMATIC_DEVICE && ev.tag == 10 && ev.volume == 0 && ev.pos[0] == 1.0f);
        assert(!cinematic_pop_event(&ev));
        assert(cinematic_update(1.0f / 30.0f) == 1);                         /* tick 6: device_set_power of machine 11 to 0 (OP_DEVICE aux 1) */
        assert(cinematic_pop_event(&ev) && ev.type == CINEMATIC_DEVICE && ev.tag == 11 && ev.volume == 1 && ev.pos[0] == 0.0f);
        assert(!cinematic_pop_event(&ev));
        assert(cinematic_update(1.0f / 30.0f) == 1);                         /* tick 7: effect_new_on_object_marker (OP_MARKER_EFFECT): effect 1870 on actor 5, node 17 */
        assert(cinematic_pop_event(&ev) && ev.type == CINEMATIC_EFFECT_MARKER && ev.tag == 1870 && ev.source_object == 5 && ev.volume == 17);
        assert(fabsf(ev.pos[0] - 0.1f) < 1e-6f && fabsf(ev.pos[1] - 0.2f) < 1e-6f && fabsf(ev.pos[2] - 0.3f) < 1e-6f && ev.quat[3] == 1.0f && ev.quat[0] == 0.0f);
        assert(!cinematic_pop_event(&ev));
        assert(cinematic_update(2.0f / 30.0f) == 1);                         /* tick 9 */
        assert(cinematic_pop_event(&ev) && ev.type == CINEMATIC_PLAYER_EFFECT && ev.tag == CINEMATIC_FX_RUMBLE_STOP && ev.pos[0] == 1.5f);
        assert(!cinematic_pop_event(&ev));
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "animblend")) {
        /* tests/test_cinematic.py anim_blend_fixture: ANIMATION value[3] = 1 records the replaced clip's frozen pose (OpenCE units.c:4184 object_start_interpolation(unit, 6)) */
        assert(cinematic_start(0) == 0);
        assert(actor_of(5) && !actor_of(5)->blend_on);
        assert(cinematic_update(2.0f / 30.0f) == 1);                          /* tick 2: clip 7 with the flag, from the default stance idle */
        assert(actor_of(5)->blend_on && actor_of(5)->blend_prev == -2 && actor_of(5)->blend_prev_t == 2 && actor_of(5)->blend_tick == 2 && actor_of(5)->animation_index == 7);
        assert(cinematic_update(2.0f / 30.0f) == 1);                          /* tick 4: inside the running blend, the older pose stays, the blend restarts */
        assert(actor_of(5)->blend_prev == -2 && actor_of(5)->blend_prev_t == 2 && actor_of(5)->blend_tick == 4 && actor_of(5)->animation_index == 9);   /* the idle frame stays the first replacement's */
        assert(cinematic_update(16.0f / 30.0f) == 1);                         /* tick 20: clip 9 was 16 frames in */
        assert(actor_of(5)->blend_prev == 9 && actor_of(5)->blend_prev_t == 16 && actor_of(5)->blend_tick == 20 && !actor_of(5)->blend_prev_loops);
        assert(cinematic_update(10.0f / 30.0f) == 1);                         /* tick 30: no flag, no blend */
        assert(!actor_of(5)->blend_on && actor_of(5)->animation_index == 13);
        assert(cinematic_update(3.0f / 30.0f) == 1);                          /* tick 33: flag again, from clip 13 three frames in */
        assert(actor_of(5)->blend_on && actor_of(5)->blend_prev == 13 && actor_of(5)->blend_prev_t == 3 && actor_of(5)->blend_tick == 33);
        assert(cinematic_update(5.0f / 30.0f) == 1);                          /* tick 38: exactly 5 ticks on, that blend is over: the from pose is clip 15, 5 frames in */
        assert(actor_of(5)->blend_prev == 15 && actor_of(5)->blend_prev_t == 5 && actor_of(5)->blend_tick == 38 && actor_of(5)->animation_index == 17);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "musiccarry")) {
        /* tests/test_cinematic.py music_carry_fixture: OP_MUSIC value[0] = 1 reaches level.c as CINEMATIC_MUSIC pos[0] = 1 (the loop plays on into the level), 0 when unmarked */
        cinematic_event_t ev;
        assert(cinematic_start(0) == 0);
        assert(cinematic_update(2.0f / 30.0f) == 1);                         /* tick 2 */
        assert(cinematic_pop_event(&ev) && ev.type == CINEMATIC_MUSIC && ev.tag == 1234 && ev.pos[0] == 1.0f);
        assert(!cinematic_pop_event(&ev));
        assert(cinematic_update(1.0f / 30.0f) == 1);                         /* tick 3 */
        assert(cinematic_pop_event(&ev) && ev.type == CINEMATIC_MUSIC && ev.tag == 5678 && ev.pos[0] == 0.0f);
        assert(!cinematic_pop_event(&ev));
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "lod")) {
        /* tests/test_cinematic.py lod_fixture: OP_LOD sets the actor's editor LOD; CREATE resets it to auto */
        assert(cinematic_start(0) == 0);
        assert(actor_of(5) && actor_of(5)->lod == 2);
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(actor_of(6) && actor_of(6)->lod == 1 && actor_of(5)->lod == 2);
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(actor_of(5)->lod == 0 && actor_of(6)->lod == 1);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "hero")) {
        /* tests/test_cinematic.py hero_fixture: OP_HERO sets the actor's editor Hero shadow (1 on, 2 off); CREATE resets it to the rules */
        assert(cinematic_start(0) == 0);
        assert(actor_of(5) && actor_of(5)->shadow_hero == 1);
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(actor_of(6) && actor_of(6)->shadow_hero == 2 && actor_of(5)->shadow_hero == 1);
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(actor_of(5)->shadow_hero == 0 && actor_of(6)->shadow_hero == 2);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "lights")) {
        /* tests/test_cinematic.py lights_fixture: #318 OP_LIGHTS turns the actor's dynamic lights off; CREATE resets it to lit */
        assert(cinematic_start(0) == 0);
        assert(actor_of(5) && actor_of(5)->no_dynlight == 1);
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(actor_of(6) && actor_of(6)->no_dynlight == 0 && actor_of(7)->no_dynlight == 0 && actor_of(5)->no_dynlight == 1);
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(actor_of(5)->no_dynlight == 0);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "velocity")) {
        /* tests/test_cinematic.py velocity_fixture: an effect part's object flies at 30 wu/s from tick 3; level.c cinematic_projectiles stops it where it hits
         * the hull (cinematic_projectile_stop: hidden, never moved again, the detonation effect queued as CINEMATIC_EFFECT facing the surface) */
        assert(cinematic_start(0) == 0);
        assert(cinematic_update(13.0f / 30.0f) == 1);   /* tick 13: ten ticks of flight = 10 wu */
        assert(actor_of(0x7000) && actor_of(0x7000)->velocity_start == 3.0f && fabsf(actor_of(0x7000)->position[0] - 20.0f) < 1e-3f);
        assert(actor_of(0x7000)->detonate[0] == 111 && actor_of(0x7000)->detonate[1] == 222 && actor_of(0x7000)->detonate[2] == 333);
        assert(actor_of(0x7001)->detonate[0] == 0 && actor_of(0x7001)->detonate[2] == 0);
        const float hit[3] = { 22.5f, 0.0f, 0.0f };
        cinematic_projectile_stop(0x7000, hit, 333, 1.0f, 0.25f);
        assert(actor_of(0x7000)->hidden == 1 && actor_of(0x7000)->velocity_start < 0.0f && fabsf(actor_of(0x7000)->position[0] - 22.5f) < 1e-4f);
        assert(cinematic_update(5.0f / 30.0f) == 1);    /* it stays where it hit; the other bolt flies on */
        assert(fabsf(actor_of(0x7000)->position[0] - 22.5f) < 1e-4f && fabsf(actor_of(0x7001)->position[0] - 25.0f) < 1e-3f && actor_of(0x7001)->hidden == 0);
        cinematic_event_t ev;
        assert(cinematic_pop_event(&ev) && ev.type == CINEMATIC_EFFECT && ev.tag == 333 && fabsf(ev.pos[0] - 22.5f) < 1e-4f && fabsf(ev.yaw - 1.0f) < 1e-6f && fabsf(ev.pitch - 0.25f) < 1e-6f);
        assert(!cinematic_pop_event(&ev));
        cinematic_projectile_stop(0x7001, hit, 0, 0.0f, 0.0f);   /* no detonation effect for the material: stops, queues nothing */
        assert(actor_of(0x7001)->hidden == 1 && !cinematic_pop_event(&ev));
        cinematic_projectile_stop(0x7777, hit, 5, 0.0f, 0.0f);   /* an unknown object is ignored */
        assert(!cinematic_pop_event(&ev));
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "emitter")) {
        /* tests/test_cinematic.py emitter_fixture: CREATE value[7] = kind | 16 non-speaking | 32 no emitter. The flag sets no_emitter and leaves kind and non_speaking alone; a CREATE without it
         * (a scenery rifle, a biped) keeps the templates of its model; a re-CREATE of the same object index takes the new flag */
        assert(cinematic_start(0) == 0);
        const cinematic_actor_t *held = actor_of(40), *scenery = actor_of(41), *plain = actor_of(42);
        assert(held && scenery && plain);
        assert(held->no_emitter == 1 && held->kind == 4 && held->non_speaking == 1);
        assert(scenery->no_emitter == 0 && scenery->kind == 0 && scenery->non_speaking == 0);
        assert(plain->no_emitter == 0 && plain->kind == 4 && plain->non_speaking == 0);
        assert(cinematic_update(2.0f / 30.0f) == 1);
        assert(actor_of(41)->no_emitter == 1 && actor_of(40)->no_emitter == 1);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "scale")) {
        /* tests/test_cinematic.py scale_fixture (#96): a SCALE with ticks ramps linearly from the scale it had, one without snaps, a later snap ends a ramp; template_ord from CREATE */
        assert(cinematic_start(0) == 0);
        assert(actor_of(52)->template_ord == 2 && actor_of(52)->kind == 4 && actor_of(50)->template_ord == 0);
        assert(cinematic_update(3.0f / 30.0f) == 1);   /* tick 3: the ramp starts, the snap is done */
        assert(fabsf(actor_of(50)->scale - 1.0f) < 1e-4f && fabsf(actor_of(51)->scale - 0.5f) < 1e-4f);
        assert(cinematic_update(3.0f / 30.0f) == 1);   /* tick 6 */
        assert(fabsf(actor_of(50)->scale - (1.0f - 0.9f * 3.0f / 15.0f)) < 1e-3f);
        assert(fabsf(actor_of(52)->scale - 2.0f) < 1e-4f && actor_of(52)->scale_ticks == 0);   /* the snap won */
        assert(cinematic_update(6.0f / 30.0f) == 1);   /* tick 12 */
        assert(fabsf(actor_of(50)->scale - (1.0f - 0.9f * 9.0f / 15.0f)) < 1e-3f);
        assert(cinematic_update(9.0f / 30.0f) == 1);   /* tick 21: done */
        assert(fabsf(actor_of(50)->scale - 0.1f) < 1e-4f && actor_of(50)->scale_ticks == 0 && fabsf(actor_of(52)->scale - 2.0f) < 1e-4f);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "world")) {
        /* tests/test_cinematic.py world_fixture (#105): ANIMATION value[4] = 1 is a world relative clip; the next clip or the stance idle clears it */
        assert(cinematic_start(0) == 0);
        assert(actor_of(60)->animation_world == 1 && actor_of(61)->animation_world == 0);
        assert(cinematic_update(3.0f / 30.0f) == 1);   /* tick 3: obj 60 plays clip 1, not world relative */
        assert(actor_of(60)->animation_world == 0 && actor_of(60)->animation_index == 1);
        assert(cinematic_update(2.0f / 30.0f) == 1);   /* tick 5: obj 61 world relative */
        assert(actor_of(61)->animation_world == 1);
        assert(cinematic_update(1.0f / 30.0f) == 1);   /* tick 6: obj 60 back to the idle */
        assert(actor_of(60)->animation_world == 0 && actor_of(60)->animation_index == -1);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "hide")) {
        /* tests/test_cinematic.py hide_fixture: OP_HIDE hides the actor; a hidden actor's model is neither a card nor a mesh use */
        cinematic_model_use_t uses[8];
        size_t n = cinematic_model_uses(0, 0, uses, 8);
        assert(n == 3);
        assert(use_of(uses, n, 42) == (CINEMATIC_USE_HIDDEN | CINEMATIC_USE_MESH));   /* hidden at ticks 0-1, re-created shown at 2 */
        assert(use_of(uses, n, 43) == CINEMATIC_USE_HIDDEN);                          /* a hidden card asks for no card */
        assert(use_of(uses, n, 44) == CINEMATIC_USE_MESH);
        assert(cinematic_start(0) == 0);
        assert(actor_of(5) && actor_of(5)->hidden == 1 && actor_of(6)->hidden == 1 && actor_of(7)->hidden == 0);
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(actor_of(5)->hidden == 0 && actor_of(6)->hidden == 1);                 /* CREATE resets it */
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "firstperson")) {
        /* tests/test_cinematic.py first_person_fixture: OP_FIRST_PERSON hands level.c the unit, its camera height and seat marker; the next CAMERA ends it */
        assert(cinematic_start(0) == 0);
        assert(cinematic_frame()->fp_object == UINT32_MAX);
        assert(cinematic_update(2.0f / 30.0f) == 1);
        const cinematic_frame_t *f = cinematic_frame();
        assert(f->fp_object == 5 && fabsf(f->fp_height - 0.45f) < 1e-6f && f->fp_node == 4 && f->fp_seated && !f->fp_look);
        assert(fabsf(f->fp_marker[0] - 0.1f) < 1e-6f && fabsf(f->fp_marker[1] - 0.2f) < 1e-6f && fabsf(f->fp_marker[2] - 0.3f) < 1e-6f);
        assert(cinematic_update(2.0f / 30.0f) == 1);
        assert(cinematic_frame()->fp_object == UINT32_MAX);   /* camera_set: the camera point mode again */
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "offsetfar")) {
        /* #288: an offset of 500 wu on each axis is accepted (it was 100) and stored whole on the actor */
        assert(cinematic_start(0) == 0);
        assert(actor_of(5) && actor_of(5)->offset[0] == 500.0f && actor_of(5)->offset[1] == -500.0f && actor_of(5)->offset[2] == 250.0f);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "offset")) {
        /* tests/test_cinematic.py offset_fixture: OP_OFFSET stores x y z wu and yaw radians on the actor; CREATE resets them */
        assert(cinematic_start(0) == 0);
        assert(actor_of(5) && actor_of(5)->offset[0] == 1.5f && actor_of(5)->offset[1] == -2.0f &&
               actor_of(5)->offset[2] == 0.5f && actor_of(5)->offset[3] > 0.69f && actor_of(5)->offset[3] < 0.71f);
        assert(actor_of(5)->position[0] == 1.0f && actor_of(5)->position[2] == 3.0f);   /* the actor's own position is untouched */
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(actor_of(6) && actor_of(6)->offset[0] == 0 && actor_of(6)->offset[3] == 0 && actor_of(5)->offset[0] == 1.5f);
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(actor_of(5)->offset[0] == 0 && actor_of(5)->offset[1] == 0 && actor_of(5)->offset[2] == 0 && actor_of(5)->offset[3] == 0);
        cinematic_unload();
        return 0;
    }
    if (argc == 3 && !strcmp(argv[2], "beautify")) {
        uint32_t stars[4] = {0};
        assert(cinematic_movie_star_models(0, stars, 4) == 2);
        assert(stars[0] == 42 && stars[1] == 43);
        assert(cinematic_start(0) == 0);
        assert(cinematic_frame()->actors[0].movie_star == 1);
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(cinematic_frame()->actor_count == 2);
        assert(cinematic_frame()->actors[1].movie_star == 1);
        assert(cinematic_update(1.0f / 30.0f) == 1);
        assert(cinematic_frame()->actors[0].movie_star == 0);
        cinematic_unload();
        return 0;
    }
    if(argc==3 && !strcmp(argv[2],"stall")) {
        assert(cinematic_start(0)==0);
        assert(cinematic_update(8.1f)==1);
        assert(fabsf(cinematic_frame()->elapsed-8.1f)<.001f);
        assert(cinematic_frame()->actor_count==0);
        assert(cinematic_update(1000000.0f)==0);
        assert(fabsf(cinematic_frame()->elapsed-10.0f)<.001f);
        cinematic_unload();
        return 0;
    }
    if (argc == 2) {
        uint32_t tags[4];
        assert(cinematic_sfx_tags(0, tags, 4) == 0);
        assert(cinematic_scene_sfx_tags(0, tags, 4) == 0);
        assert(cinematic_model_tags(0, 0, tags, 4) == 1 && tags[0] == 42);
        assert(cinematic_model_tags(0, 1, tags, 4) == 1 && tags[0] == 42);
        assert(cinematic_start(0) == 0);
        const cinematic_frame_t *f = cinematic_frame();
        assert(f->actor_count == 1 && f->actors[0].model_tag == 42 && f->actors[0].variant == 100);
        assert(f->actors[0].animation_index == 3 && f->actors[0].animation_start == 0);
        cinematic_event_t audio;
        assert(cinematic_pop_event(&audio) && audio.type == CINEMATIC_SOUND && audio.tag == 12);
        assert(audio.source_object == 5 && audio.pos[0] == 3.0f && audio.pos[1] == 20.0f);   /* the speaker and the snd!'s distances (build_cinematics.py values 0 to 2) */
        assert(!cinematic_pop_event(&audio));
        cinematic_update(0.25f); cinematic_update(0.25f);
        f = cinematic_frame();
        assert(fabsf(f->eye[0] - 5) < 0.001f);
        assert(fabsf(fabsf(f->yaw) - 3.14159265f) < 0.01f); /* short path over +/-pi */
        assert(f->actor_count == 1 && f->actors[0].position[0] == 7 && f->actors[0].scale == 2);
        assert(f->actors[0].animation_index == 3); /* survives BSP/camera transitions */
        cinematic_update(0.1f);
        assert(cinematic_frame()->actors[0].animation_index == -1); /* explicit source stop */
        cinematic_stop();
        assert(!cinematic_frame()->actor_count && !cinematic_pop_event(&audio));
        assert(cinematic_start(0) == 0 && cinematic_frame()->actors[0].scale == 1);
        assert(cinematic_frame()->actors[0].variant == 100);   /* CREATE resets, VARIANT follows it */
        while (cinematic_pop_event(&audio)) {}
        for (int i = 0; i < 4; ++i) cinematic_update(0.25f);
        assert(!cinematic_frame()->actor_count && cinematic_update(0) == 0);
    } else {
        uint32_t tags[32];
        assert(cinematic_sfx_tags(1, tags, 32) > 0);
        assert(cinematic_sfx_tags(7, tags, 32) > 0);   /* a10_space: x30's effect sounds (the Autumn's explosions, effect_new; volume 0 preload rows) */
        assert(cinematic_start(0) == 0);
        assert(cinematic_update(8.0f) == 1);
        assert(cinematic_frame()->motion_elapsed == 0);
        assert(cinematic_update(1.0f) == 1);
        assert(fabsf(cinematic_frame()->motion_elapsed - 1.0f) < .001f);
        assert(cinematic_update(439.0f / 30.0f - 9.0f) == 1);   /* glory_halo: created at 60, destroyed at the source's 440 (autumn_glory_1) */
        int halo_alive = 0;
        for (uint32_t a = 0; a < cinematic_frame()->actor_count; ++a)
            halo_alive |= cinematic_frame()->actors[a].object_index == 332;
        assert(halo_alive);
        assert(cinematic_update(2.0f / 30.0f) == 1);
        halo_alive = 0;
        for (uint32_t a = 0; a < cinematic_frame()->actor_count; ++a)
            halo_alive |= cinematic_frame()->actors[a].object_index == 332;
        assert(!halo_alive);
        cinematic_stop();
        for (unsigned scene = 0; scene < 3; ++scene) {
            assert(cinematic_start(scene) == 0);
            unsigned audio_count = 0, max_actors = 0;
            int status = 1;
            for (unsigned tick = 0; status == 1 && tick < 40000; ++tick) {
                cinematic_event_t audio;
                while (cinematic_pop_event(&audio)) ++audio_count;
                const cinematic_frame_t *f = cinematic_frame();
                if (f->actor_count > max_actors) max_actors = f->actor_count;
                assert(f->fov > 0.05f && f->bsp < 9 && f->actor_count <= CINEMATIC_MAX_ACTORS);
                /* source screen state: x10 bridge near clip 0.01 (2496) until the hangar sets 0.0625 (3382); x20 near 0.01 from 389 and the
                 * white fade_out of final_words (3968, 30 ticks) held to the scene end; x10 opens black, fading in from tick 60 */
                if (scene == 0 && tick == 30) assert(f->fade_argb == 0xff000000u);
                if (scene == 0 && tick == 3000) assert(fabsf(f->near_clip - 0.01f) < 1e-6f);
                if (scene == 0 && tick == 3400) assert(f->near_clip == 0.0625f);
                if (scene == 1 && tick == 500) assert(fabsf(f->near_clip - 0.01f) < 1e-6f);
                if (scene == 1 && tick == 4100) assert(f->fade_argb == 0xffffffffu);
                uint32_t available[CINEMATIC_MAX_ACTORS];
                size_t count = cinematic_model_tags(scene, f->bsp, available, CINEMATIC_MAX_ACTORS);
                for (uint32_t a = 0; a < f->actor_count; ++a) {
                    size_t j = 0;
                    while (j < count && available[j] != f->actors[a].model_tag) ++j;
                    assert(j < count); /* every carried actor is resident at this BSP boundary */
                }
                status = cinematic_update(1.0f / 30);
            }
            assert(status == 0 && audio_count > 0 && max_actors > 0);
            printf("scene %u source playback: %u audio events, %u peak actors\n", scene, audio_count, max_actors);
        }
    }
    if (cinematic_scene_count() > 3) {
        /* docs/archive/campaign/CUTSCENE_CENSUS.md C2: a10's scene 3 is the in-level handover after x20 (tools/assets/campaign_maps/a10.py "x20_handover"), outside the skip window; the three movies are skippable */
        assert(cinematic_scene_count() == 4);
        assert(cinematic_scene_skippable(0) && cinematic_scene_skippable(1) && cinematic_scene_skippable(2) && !cinematic_scene_skippable(3));
        /* x20 carries the handover baked onto its end (campaign_maps "merge"): START does nothing from the handover's first tick, and the campaign skips scene 3's own movie */
        assert(cinematic_scene_merged(1) == 3 && cinematic_scene_merged(0) == -1 && cinematic_scene_merged(2) == -1 && cinematic_scene_merged(3) == -1);
        assert(cinematic_scene_lock_seconds(1) > 139.0f && cinematic_scene_lock_seconds(1) < 140.0f && cinematic_scene_lock_seconds(0) < 0.0f && cinematic_scene_lock_seconds(3) < 0.0f);
        assert(cinematic_start(3) == 0 && cinematic_frame()->bsp == 1 && cinematic_frame()->duration > 5.0f && cinematic_frame()->duration < 8.0f);
        unsigned seen_actors = 0, status = 1;
        while (status == 1) {
            status = (unsigned)cinematic_update(1.0f / 30.0f);
            seen_actors = cinematic_frame()->actor_count > seen_actors ? cinematic_frame()->actor_count : seen_actors;
        }
        assert(status == 0 && seen_actors == 3);   /* Keyes, the pistol, the pilot's chair */
    }
    assert(cinematic_start(cinematic_scene_count()) == -1 && !cinematic_frame()->actor_count);
    cinematic_unload(); cinematic_unload();
    assert(cinematic_start(0) == -1);
    puts("cinematic timeline, skip/restart and camera interpolation checks passed");
    return 0;
}

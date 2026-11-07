/* Host test for work item F (the opening's skip): the a30 package's mission_a30 compiled with `(if (cinematic_skip_start) (cutscene_intro))` as OpenCE's static script
 * cinematic_skip_start does it (begin (cinematic_skip_start_internal) (game_save_totally_unsafe) (sleep_until (not (game_saving)) 1) (not (game_reverted))).
 *   skip_route_test <a30.dccp>
 * It includes tests/campaign_test.c (its host driver) and plays the VM the way src/level.c does around a skip:
 *   watched: the window opens (CAMP_CAMERA_SKIP 1), a checkpoint is requested (CAMP_CHECKPOINT, game_save_totally_unsafe), game_saving is true while it is written, the body runs
 *            (its camera points), the window closes (CAMP_CAMERA_SKIP 0);
 *   skipped: the same up to the written save; then the player presses accept: the level restores that save (campaign_restore) and sets campaign.reverted. The script resumes at
 *            the wait, `not game_reverted` is false, the body is not run (no camera point, no pod), the window closes, reverted is false again, the mission goes on.
 * OpenCE: cutscene/cinematics.c:163 cinematic_skip_start, :171 cinematic_skip_stop, :201 cinematic_can_be_skipped; game/player_control.c:1820; main/main.c:2037
 * main_skip_cinematic_private; saved games/game_state.c game_state_reverted. */
#include <stdarg.h>
#define main campaign_test_main
#include "campaign_test.c"
#undef main

typedef struct { unsigned type, aux, arg; } seen_t;
static seen_t log_[4096];
static unsigned log_count;
static int saving_ticks, write_now, have_saved;
static campaign_snapshot_t saved;
static unsigned long frames_since_save;

static void note_event(const campaign_event_t *e) {
    if (log_count < sizeof(log_) / sizeof(log_[0])) log_[log_count++] = (seen_t){ e->type, e->aux, e->arg };
}
static void frame_hook_fn(campaign_t *c, float dt) {
    (void)dt;
    if (saving_ticks > 0 && --saving_ticks == 0) {
        c->saving = 0;                                   /* main_saving_map: the write is done */
        campaign_save(c, &saved);                        /* save_checkpoint: the thread waits at `not game_saving` */
        have_saved = 1; frames_since_save = 0;
    }
    if (have_saved) ++frames_since_save;
}
static void event_hook_fn(campaign_t *c, const campaign_event_t *e) {
    note_event(e);
    if (e->type == CAMP_CAMERA && e->aux == CAMP_CAMERA_SKIP) c->reverted = 0;                    /* level.c: the window opening or closing ends game_reverted */
    if (e->type == CAMP_CHECKPOINT && e->aux == 2) { c->saving = 1; saving_ticks = 3; have_saved = 0; }   /* autosave_request: the save waits a few ticks */
}

static unsigned count(unsigned type, unsigned aux, unsigned arg, int use_arg, unsigned from) {
    unsigned n = 0;
    for (unsigned i = from; i < log_count; i++) n += log_[i].type == type && log_[i].aux == aux && (!use_arg || log_[i].arg == arg);
    return n;
}
static int find(unsigned type, unsigned aux, unsigned arg, int use_arg, unsigned from) {
    for (unsigned i = from; i < log_count; i++) if (log_[i].type == type && log_[i].aux == aux && (!use_arg || log_[i].arg == arg)) return (int)i;
    return -1;
}

static void run(const char *path, int skip) {
    campaign_t c = { 0 };
    unsigned movies[3] = { 0 }, checkpoints = 0;
    float pos[3];
    log_count = 0; saving_ticks = write_now = have_saved = 0; frames_since_save = 0;
    CHECK(campaign_load(&c, path) == 0);
    campaign_start(&c, 2);
    c.cl_status = fake_cl_status;
    frame_hook = frame_hook_fn;
    event_hook = event_hook_fn;
    const campaign_point_t *start = campaign_start_point(&c, 0);
    CHECK(start != NULL);
    if (!start) return;
    memcpy(pos, start->pos, 12);
    simulate_frame(&c, pos, 0, movies, &checkpoints);
    int skipped_at = -1;
    for (unsigned f = 0; f < 900; ++f) {
        ++sim_frames;
        simulate_frame(&c, pos, 1.0f / 30.0f, movies, &checkpoints);
        if (skip && skipped_at < 0 && have_saved && frames_since_save >= 120) {   /* ~4 s into the opening: accept */
            skipped_at = (int)log_count;
            const campaign_snapshot_t keep = saved;
            CHECK(campaign_restore(&c, &keep) == 0);
            c.reverted = 1;                                                       /* level_campaign after restore_checkpoint */
            c.saving = 0;
            have_saved = 0;
        }
    }
    CHECK(c.state.status == CAMP_PLAYING && !c.error[0]);

    const int open = find(CAMP_CAMERA, CAMP_CAMERA_SKIP, 1, 1, 0), save = find(CAMP_CHECKPOINT, 2, 0, 0, 0), close = find(CAMP_CAMERA, CAMP_CAMERA_SKIP, 0, 1, 0);
    CHECK(open >= 0 && save > open && close > save);                              /* the window opens, the game saves, the window closes: in this order */
    CHECK(count(CAMP_CAMERA, CAMP_CAMERA_SKIP, 1, 1, 0) == 1 && count(CAMP_CAMERA, CAMP_CAMERA_SKIP, 0, 1, 0) >= 1);
    CHECK(count(CAMP_CHECKPOINT, 2, 0, 0, 0) == 1);                               /* one totally unsafe save, a skip does not ask for another */
    CHECK(c.reverted == 0);                                                       /* cinematic_skip_stop ended game_reverted */
    CHECK(c.saving == 0);
    const unsigned camera_sets = count(CAMP_CAMERA, CAMP_CAMERA_SET, 0, 0, (unsigned)save);
    const int first_set = find(CAMP_CAMERA, CAMP_CAMERA_SET, 0, 0, (unsigned)save);
    if (!skip) {
        CHECK(camera_sets >= 3);                                                  /* the body ran: camera_set to the points 2, 3, 4 and the pod's relative camera (CAMP_VEHICLE) */
        CHECK(first_set > save && first_set < close);                             /* inside the window */
        printf("watched: window open at event %d, save %d, %u camera points, close %d\n", open, save, camera_sets, close);
    } else {
        CHECK(skipped_at > save);
        const unsigned after = count(CAMP_CAMERA, CAMP_CAMERA_SET, 0, 0, (unsigned)skipped_at);
        const int close_after = find(CAMP_CAMERA, CAMP_CAMERA_SKIP, 0, 1, (unsigned)skipped_at);
        CHECK(close_after >= 0);                                                  /* the script went on to cinematic_skip_stop */
        CHECK(after == 0);                                                        /* and the body did not run again: no camera point after the revert */
        const unsigned before = count(CAMP_CAMERA, CAMP_CAMERA_SET, 0, 0, (unsigned)save) - after;
        CHECK(before >= 1 && before < 3);                                         /* it had begun when the player pressed accept (~4 s of 21: the first camera points) */
        /* the rest of mission_a30 after the skip: the screen events of the lz sequence (fade_out, letterbox, fade_in ...) happen, with the window closed */
        CHECK(count(CAMP_SCREEN, CAMP_SCREEN_FADE_IN, 0, 0, (unsigned)close_after) >= 1);
        printf("skipped: window open at event %d, save %d, accept at event %d (%u camera points played), script resumed and closed the window at %d, none played after\n",
               open, save, skipped_at, before, close_after);
    }
    campaign_free(&c);
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: skip_route_test <a30.dccp>\n"); return 2; }
    run(argv[1], 0);
    run(argv[1], 1);
    CHECK(CAMP_P_REVERTED > CAMP_P_VEH_GOING && CAMP_CAMERA_SKIP == 3);
    printf("skip route: %s\n", failed ? "FAILED" : "passed");
    return failed ? 1 : 0;
}

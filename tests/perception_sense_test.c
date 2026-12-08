/* Host: gcc -std=gnu17 -O2 -DPERCEPTION_ON=1 -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include -Dmemalign(a,n)=malloc(n) tests/perception_sense_test.c src/gameplay.c src/weapon.c src/collision.c -lm
 * Enemy perception stage 1 in gameplay.c sense() (src/perception.h, docs/archive/feature/PERCEPTION.md): flag OFF the flat 18 wu all round (byte for byte as before: the same actor, the same player, the
 * same ticks give the same target and sighting timer); flag ON the actor tag's distances, cone and knowledge factor. The weapons.bin v14 rows are injected (gameplay_set_perception_rows).
 * -DPERCEPTION_ON=1 compiles the stage 3 hearing in (the test image); built with 0 (every release image) a shot must change nothing: the last block checks that. */
#include <stdio.h>
#include <string.h>
#define AI_FIRE_IMPLEMENTATION
#include "gameplay.h"
#include "weapon.h"
#include "perception.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)
static gameplay_t game;
typedef struct { int traces; int blocking; float block[2]; } fixture_t;   /* blocking: a sight ray (radius 0) that ends within 1 wu of block[] is stopped */
static float world_trace(void *user, const float from[3], const float to[3], float radius) {
    fixture_t *f = user;
    (void)from;
    f->traces++;
    if (f->blocking && radius == 0.0f && to[0] > f->block[0] - 1.0f && to[0] < f->block[0] + 1.0f && to[1] > f->block[1] - 1.0f && to[1] < f->block[1] + 1.0f) return 0.0f;
    return 1.0f;
}
static int world_move(void *user, float pos[3], const float delta[3]) { (void)user; for (int k = 0; k < 3; k++) pos[k] += delta[k]; return 0; }
static void event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) { (void)user; (void)kind; (void)id; (void)pos; (void)to; }
static gameplay_world_t world(fixture_t *f) { gameplay_world_t w = {world_trace, world_move, event, f, NULL, NULL, NULL, NULL}; return w; }

static wpn_percep_t grunt_row(void) {
    wpn_percep_t p;
    memset(&p, 0, sizeof(p));
    p.max_vision = 40.0f; p.central_angle = 0.873f; p.max_angle = 1.222f; p.peripheral_angle = 2.094f; p.peripheral_distance = 6.0f;
    p.time_combat = 0.6f; p.time_guard = 1.4f; p.time_non_combat = 2.0f;
    return p;
}

/* One elite at `at` facing `yaw`, the player at the origin; 40 ticks (every actor is visited every GP_MAX_ACTORS / 4 ticks). Returns the actor's target (-1 the player, -2 none). */
static int target_after_ticks(const float at[3], float yaw, int perception, const wpn_percep_t *row, int ticks) {
    gameplay_init(&game, 1, 1);
    gameplay_set_perception(perception);
    gameplay_set_perception_rows(row, row ? 1 : 0);
    int a = gameplay_spawn(&game, 1, 0, 400, GP_ELITE, GP_COVENANT, at, yaw);
    CHECK(a >= 0, "spawn");
    const float player[3] = { 0, 0, 0 };
    fixture_t f = {0};
    gameplay_world_t w = world(&f);
    for (int i = 0; i < ticks; i++) gameplay_update(&game, GP_STEP, player, &w);
    return game.actors[a].target;
}
static int target_after(const float at[3], float yaw, int perception, const wpn_percep_t *row) { return target_after_ticks(at, yaw, perception, row, 40); }

int main(void) {
    const wpn_percep_t row = grunt_row();
    const float near_ahead[3] = { 10, 0, 0 }, far_ahead[3] = { 30, 0, 0 }, close[3] = { 3, 0, 0 };
    const float facing_player = 3.14159265f, facing_away = 0.0f;
    /* flag OFF: the flat 18 wu, all round, whatever the row says (the replay of today's behaviour) */
    CHECK(target_after(near_ahead, facing_player, 0, &row) == -1, "off: 10 wu, facing the player");
    CHECK(target_after(near_ahead, facing_away, 0, &row) == -1, "off: 10 wu behind its back is still seen (no cone)");
    CHECK(target_after(far_ahead, facing_player, 0, &row) == -2, "off: 30 wu is out of the flat 18 wu");
    CHECK(target_after(near_ahead, facing_player, 0, NULL) == -1, "off, no rows");
    /* flag ON, no row for the variant: the flat sensing as well */
    CHECK(target_after(near_ahead, facing_away, 1, NULL) == -1, "on without a row: flat sensing");
    /* flag ON with the grunt row: an idle actor looks 16 wu (0.4 x 40) inside its cone. A full sighting of an idle actor runs on its non combat time (2 s: global_acknowledgement_speeds
     * [noncombat][full] = noncombat, actor_perception.c:1105); each visit stands for GP_MAX_ACTORS / GP_SENSE_BUDGET ticks, so 2 s need 64 ticks of unbroken sight. */
    CHECK(target_after_ticks(near_ahead, facing_player, 1, &row, 40) == -2, "on: 10 wu ahead of an idle actor is not acknowledged after 1.3 s");
    CHECK(target_after_ticks(near_ahead, facing_player, 1, &row, 120) == -1, "on: it is after the non combat time");
    CHECK(target_after(near_ahead, facing_away, 1, &row) == -2, "on: the player behind it is not seen");
    CHECK(target_after_ticks(far_ahead, facing_player, 1, &row, 120) == -2, "on: 30 wu is beyond an idle actor's 16 wu");
    CHECK(target_after_ticks(close, facing_away, 1, &row, 120) == -2, "on: even 3 wu behind its back (past the peripheral angle) is not seen");
    /* unmistakable (inside 6 wu): [noncombat][unmistakable] = the combat time (0.6 s, 24 ticks of visits) where a full sighting needs 2 s */
    const float four[3] = { 4, 0, 0 };
    CHECK(target_after_ticks(four, facing_player, 1, &row, 40) == -1, "on: 4 wu ahead (unmistakable) is acknowledged after 1.3 s");
    /* a PARTIAL sighting of an idle actor (full 11.2, partial 16): [noncombat][partial] = never, however long */
    const float partial[3] = { 14, 0, 0 };
    CHECK(target_after_ticks(partial, facing_player, 1, &row, 300) == -2, "on: a partial sighting of an idle actor never acknowledges");
    wpn_percep_t marine = row;
    marine.time_non_combat = 0.0f;
    CHECK(target_after_ticks(near_ahead, facing_player, 1, &marine, 40) == -1, "on: a non combat time of 0 acknowledges a full sighting at once");
    CHECK(target_after_ticks(partial, facing_player, 1, &marine, 300) == -2, "on: ... but never a partial one");
    /* a wider reach: a sentry that looks 100 wu: idle 0.4 x 100 = 40, full 28: 20 wu ahead is a full sighting, 35 wu a partial one */
    wpn_percep_t far_eyes = row;
    far_eyes.max_vision = 100.0f;
    const float twenty[3] = { 20, 0, 0 }, thirty_five[3] = { 35, 0, 0 };
    CHECK(target_after_ticks(twenty, facing_player, 1, &far_eyes, 120) == -1, "on: a 100 wu look sees 20 wu ahead after its time");
    CHECK(target_after_ticks(thirty_five, facing_player, 1, &far_eyes, 300) == -2, "on: 35 wu ahead is only partial for an idle actor: never");
    /* a slot reused by a new actor starts its awareness again (1.3 s on the first actor, then 1.3 s on the second must not add up to the 2 s) */
    {
        gameplay_init(&game, 1, 1);
        gameplay_set_perception(1);
        gameplay_set_perception_rows(&row, 1);
        const float player[3] = { 0, 0, 0 };
        fixture_t f = {0};
        gameplay_world_t w = world(&f);
        int first = gameplay_spawn(&game, 1, 0, 400, GP_ELITE, GP_COVENANT, near_ahead, facing_player);
        for (int i = 0; i < 40; i++) gameplay_update(&game, GP_STEP, player, &w);
        CHECK(game.actors[first].target == -2, "reuse: the first actor has not acknowledged yet");
        gameplay_suspend_actor(&game, first);
        int second = gameplay_spawn(&game, 2, 0, 400, GP_ELITE, GP_COVENANT, near_ahead, facing_player);
        CHECK(second == first, "reuse: the new actor takes the freed slot");
        for (int i = 0; i < 40; i++) gameplay_update(&game, GP_STEP, player, &w);
        CHECK(game.actors[second].target == -2, "reuse: the new actor does not inherit the old awareness");
        for (int i = 0; i < 80; i++) gameplay_update(&game, GP_STEP, player, &w);
        CHECK(game.actors[second].target == -1, "reuse: it acknowledges after its own awareness time");
    }
    /* stage 2b: the target it fights is a sphere. Acknowledged ahead, then turned away (the player 10 wu behind its back): it keeps the player; a fresh actor facing away does not get him */
    {
        gameplay_init(&game, 1, 1);
        gameplay_set_perception(1);
        gameplay_set_perception_rows(&row, 1);
        const float player[3] = { 0, 0, 0 };
        fixture_t f = {0};
        gameplay_world_t w = world(&f);
        int a = gameplay_spawn(&game, 1, 0, 400, GP_ELITE, GP_COVENANT, near_ahead, facing_player);
        for (int i = 0; i < 120; i++) gameplay_update(&game, GP_STEP, player, &w);
        CHECK(game.actors[a].target == -1, "sphere: acknowledged ahead");
        for (int i = 0; i < 60; i++) { game.actors[a].yaw = facing_away; gameplay_update(&game, GP_STEP, player, &w); }
        CHECK(game.actors[a].target == -1 && game.actors[a].last_seen > 0.0f, "sphere: it keeps the player it fights with its back turned");
    }
#if PERCEPTION_ON
    /* stage 3 hearing: the player's shot (gameplay_note_shot, owner -1) heard by an idle actor with its back turned. Row: hearing 30 wu; alert (idle) x 0.7, behind x 0.8, loud x 1 = 16.8 wu. [noncombat][unmistakable]
     * = the combat time (0.6 s), reached by the 3rd visit inside the 30 tick effect. Without a shot the same actor 10 wu behind its back sees nothing (above). */
    wpn_percep_t ears = row;
    ears.hearing_distance = 30.0f;
    {
        const struct { const char *what; float x; unsigned volume; float time_combat; int ticks; int want; } hear[] = {
            { "loud shot 10 wu behind: acknowledged", 10.0f, PERCEPTION_NOISE_LOUD, 0.6f, 40, -1 },
            { "no shot: nothing", 10.0f, 0, 0.6f, 300, -2 },
            { "loud shot 25 wu behind: beyond 16.8 wu", 25.0f, PERCEPTION_NOISE_LOUD, 0.6f, 120, -2 },
            { "quiet shot 10 wu behind: 3.4 wu", 10.0f, PERCEPTION_NOISE_QUIET, 0.6f, 120, -2 },
            { "medium shot 5 wu behind: 7.6 wu", 5.0f, PERCEPTION_NOISE_MEDIUM, 0.6f, 40, -1 },
            { "medium shot 10 wu behind: beyond 7.6 wu", 10.0f, PERCEPTION_NOISE_MEDIUM, 0.6f, 120, -2 },
            { "awareness resets when the 30 ticks end (1.6 s of combat time would be reached by tick 48 if it kept running)", 10.0f, PERCEPTION_NOISE_LOUD, 1.6f, 200, -2 },
            { "the same 1.6 s but the shot kept coming (re-noted each 8 ticks): acknowledged", 10.0f, PERCEPTION_NOISE_LOUD, 1.6f, 200, -1 },
        };
        for (unsigned i = 0; i < sizeof(hear) / sizeof(hear[0]); i++) {
            wpn_percep_t r = ears;
            r.time_combat = hear[i].time_combat;
            gameplay_init(&game, 1, 1);
            gameplay_set_perception(1);
            gameplay_set_perception_rows(&r, 1);
            const float player[3] = { 0, 0, 0 }, at[3] = { hear[i].x, 0, 0 };
            fixture_t f = {0};
            gameplay_world_t w = world(&f);
            int a = gameplay_spawn(&game, 1, 0, 400, GP_ELITE, GP_COVENANT, at, facing_away);
            gameplay_note_shot(&game, -1, hear[i].volume);
            for (int t = 0; t < hear[i].ticks; t++) {
                if (hear[i].what[0] == 't' && t % 8 == 0 && t < 80) gameplay_note_shot(&game, -1, hear[i].volume);   /* "the same ... kept coming" */
                gameplay_update(&game, GP_STEP, player, &w);
            }
            CHECK(game.actors[a].target == hear[i].want, "hearing: %s (target %d)", hear[i].what, (int)game.actors[a].target);
        }
        /* a shooter past the idle sight reach (16 wu) but inside the hearing (40 x 0.8 x 0.7 = 22.4 wu) is still considered */
        {
            wpn_percep_t keen = ears;
            keen.hearing_distance = 40.0f;
            gameplay_init(&game, 1, 1);
            gameplay_set_perception(1);
            gameplay_set_perception_rows(&keen, 1);
            const float player[3] = { 0, 0, 0 }, at[3] = { 20, 0, 0 };
            fixture_t f = {0};
            gameplay_world_t w = world(&f);
            int a = gameplay_spawn(&game, 1, 0, 400, GP_ELITE, GP_COVENANT, at, facing_away);
            gameplay_note_shot(&game, -1, PERCEPTION_NOISE_LOUD);
            for (int t = 0; t < 40; t++) gameplay_update(&game, GP_STEP, player, &w);
            CHECK(game.actors[a].target == -1, "hearing: 20 wu behind, past the 16 wu sight reach, inside the 22.4 wu hearing");
        }
        /* ai_set_deaf: a deaf actor hears nothing (actors.c:3466); the same actor not deaf hears the same shot (above, 10 wu behind: acknowledged) */
        for (int deaf = 0; deaf < 2; deaf++) {
            gameplay_init(&game, 1, 1);
            gameplay_set_perception(1);
            gameplay_set_perception_rows(&ears, 1);
            const float player[3] = { 0, 0, 0 }, at[3] = { 10, 0, 0 };
            fixture_t f = {0};
            gameplay_world_t w = world(&f);
            int a = gameplay_spawn(&game, 1, 0, 400, GP_ELITE, GP_COVENANT, at, facing_away);
            if (deaf) game.actors[a].ai_flags |= GP_AI_DEAF;
            gameplay_note_shot(&game, -1, PERCEPTION_NOISE_LOUD);
            for (int t = 0; t < 40; t++) gameplay_update(&game, GP_STEP, player, &w);
            CHECK(game.actors[a].target == (deaf ? -2 : -1), "hearing: a %s actor, loud shot 10 wu behind: target %d", deaf ? "deaf" : "hearing", (int)game.actors[a].target);
        }
        /* flag OFF: a shot changes nothing (the flat 18 wu all round already sees 10 wu; 25 wu stays unseen) */
        gameplay_init(&game, 1, 1);
        gameplay_set_perception(0);
        gameplay_set_perception_rows(&ears, 1);
        const float player[3] = { 0, 0, 0 }, far_behind[3] = { 25, 0, 0 };
        fixture_t f = {0};
        gameplay_world_t w = world(&f);
        int a = gameplay_spawn(&game, 1, 0, 400, GP_ELITE, GP_COVENANT, far_behind, facing_away);
        gameplay_note_shot(&game, -1, PERCEPTION_NOISE_LOUD);
        for (int t = 0; t < 120; t++) gameplay_update(&game, GP_STEP, player, &w);
        CHECK(game.actors[a].target == -2, "hearing, flag off: a shot does not reach past the flat 18 wu");
        /* an actor's shot (owner = its slot): a braindead marine 10 wu behind an elite's back that "fired" is heard; a new actor in the same slot has not fired */
        const float elite_at[3] = { 20, 0, 0 }, marine_at[3] = { 10, 0, 0 }, far_player[3] = { 500, 500, 0 };
        for (int reuse = 0; reuse < 2; reuse++) {
            gameplay_init(&game, 1, 1);
            gameplay_set_perception(1);
            gameplay_set_perception_rows(&ears, 1);
            fixture_t g2 = {0};
            gameplay_world_t w2 = world(&g2);
            int elite = gameplay_spawn(&game, 1, 0, 400, GP_ELITE, GP_COVENANT, elite_at, facing_away);
            int marine = gameplay_spawn(&game, 2, 0, 400, GP_MARINE, GP_HUMAN, marine_at, 0.0f);
            game.actors[marine].ai_flags |= GP_AI_BRAINDEAD;
            gameplay_note_shot(&game, marine, PERCEPTION_NOISE_LOUD);
            if (reuse) {
                gameplay_suspend_actor(&game, marine);
                int again = gameplay_spawn(&game, 3, 0, 400, GP_MARINE, GP_HUMAN, marine_at, 0.0f);
                CHECK(again == marine, "hearing: the new marine takes the freed slot");
                game.actors[again].ai_flags |= GP_AI_BRAINDEAD;
            }
            for (int t = 0; t < 40; t++) gameplay_update(&game, GP_STEP, far_player, &w2);
            CHECK(game.actors[elite].target == (reuse ? -2 : marine), "hearing: an actor's shot (%s): target %d", reuse ? "slot reused" : "same marine", (int)game.actors[elite].target);
        }
    }
#else
    /* compiled without PERCEPTION_ON: gameplay_note_shot is a macro that does nothing, so a loud shot never reaches a listener 25 wu behind (past the 16 wu sight) */
    {
        gameplay_init(&game, 1, 1);
        gameplay_set_perception(1);
        wpn_percep_t ears = row;
        ears.hearing_distance = 30.0f;
        gameplay_set_perception_rows(&ears, 1);
        const float player[3] = { 0, 0, 0 }, far_behind[3] = { 20, 0, 0 };
        fixture_t f = {0};
        gameplay_world_t w = world(&f);
        int a = gameplay_spawn(&game, 1, 0, 400, GP_ELITE, GP_COVENANT, far_behind, facing_away);
        gameplay_note_shot(&game, -1, PERCEPTION_NOISE_LOUD);
        for (int t = 0; t < 120; t++) gameplay_update(&game, GP_STEP, player, &w);
        CHECK(game.actors[a].target == -2, "no hearing compiled in: a shot changes nothing");
    }
#endif
#if PERCEPTION_ON
    /* a candidate behind a wall never takes the place of the target in view (the sight ray runs in the scan, not after the pick). Listener at (20,0) facing +x, the player 4 wu ahead at (24,0)
     * is unmistakable (acknowledged by tick 40). A braindead marine, nearer and hostile, is blocked by a wall: heard (a loud shot, flag on + hearing) or merely seen. */
    {
        const float listener_at[3] = { 20, 0, 0 }, player_at[3] = { 24, 0, 0 };
        wpn_percep_t keen_ears = row;
        keen_ears.hearing_distance = 30.0f;
        for (int variant = 0; variant < 2; variant++) {
            gameplay_init(&game, 1, 1);
            gameplay_set_perception(1);
            gameplay_set_perception_rows(&keen_ears, 1);
            const float marine_at[3] = { variant == 0 ? 18.0f : 22.0f, variant == 0 ? 0.0f : 3.0f, 0.0f };   /* heard: 2 wu behind; seen: 3 wu ahead and aside (nearer than the player) */
            fixture_t f = { 0, 1, { marine_at[0], marine_at[1] } };
            gameplay_world_t w = world(&f);
            int listener = gameplay_spawn(&game, 1, 0, 400, GP_ELITE, GP_COVENANT, listener_at, 0.0f);
            int marine = gameplay_spawn(&game, 2, 0, 400, GP_MARINE, GP_HUMAN, marine_at, 0.0f);
            game.actors[marine].ai_flags |= GP_AI_BRAINDEAD;
#if PERCEPTION_ON
            if (variant == 0) gameplay_note_shot(&game, marine, PERCEPTION_NOISE_LOUD);
#endif
            for (int t = 0; t < 40; t++) gameplay_update(&game, GP_STEP, player_at, &w);
            CHECK(game.actors[listener].target == -1, "wall: a blocked %s marine does not shadow the player in view: target %d", variant == 0 ? "heard" : "seen", (int)game.actors[listener].target);
        }
    }
#endif
    printf("perception_sense: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}

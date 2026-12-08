/* FEATURE_GAPS F14: the campaign playthrough driver. For each map it loads THAT map's compiled package (the real campaign_load validator and the real VM, src/campaign.c), starts the
 * campaign and plays it by itself with a trigger director:
 *   - every tick campaign_update() runs with the player at a position the director chooses; every event the VM raises is checked and acked (the level's job):
 *       CAMP_MOVIE needs a scene of the map's cinematics.bin (arg < the scene count), CAMP_BSP a valid BSP index, CAMP_WIN / CAMP_LOST end the map, anything else is acked;
 *   - every DIRECTOR_STALL ticks the director unblocks what waits: first it walks the player into the next trigger volume (volume / BSP-switch gates), then it kills the
 *     next encounter's spawns (living / strength gates), then moves on to the next volume;
 *   - the run ends at CAMP_WIN, CAMP_LOST or MAX_TICKS.
 * It can not cover what only the level does (BSP geometry, actors, rendering, audio, the scenes' look): see docs/plans/FEATURE_GAPS.md "Simulator". Predicates the level answers (can_see,
 * conversation holds, look inversion) keep their zero default, so waits that need them end by their timeouts. One JSON line per map on stdout, exit 1 on any violation.
 *   gcc -std=c99 -O2 -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/campaign_playthrough_test.c src/campaign.c src/autosave.c -lm
 *   campaign_playthrough_test <assets_build dir> <map> [<map> ...] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "campaign.h"
#include "autosave.h"

#define MAX_TICKS (30 * 60 * 45)   /* 45 game minutes a map */
#define DIRECTOR_STALL 150

static campaign_t c;
static campaign_snapshot_t snap;

static const char *const MAPS[10] = { "a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40" };   /* src/map.h order */

static unsigned scene_count(const char *dir, const char *map) {
    char path[512];
    snprintf(path, sizeof path, "%s/%s/campaign/cinematics.bin", dir, map);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    uint32_t head[3] = { 0, 0, 0 };
    const size_t n = fread(head, 4, 3, f);
    fclose(f);
    return n == 3 && !memcmp(head, "DCCI", 4) ? head[2] : 0;
}

static uint64_t progress(void) {   /* a hash of every track's pc: it changes when a script moved on (the globals are not in it: some count game time) */
    uint64_t h = 1469598103934665603ull;
    for (uint32_t i = 0; i < c.track_count; i++) { h ^= c.state.pc[i] + 0x9e3779b9u; h *= 1099511628211ull; }
    return h;
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s <assets_build> <map>...\n", argv[0]); return 2; }
    int failed = 0;
    for (int a = 2; a < argc; a++) {
        const char *map = argv[a];
        unsigned map_index = 0;
        while (map_index < 10 && strcmp(MAPS[map_index], map)) map_index++;
        char path[512];
        snprintf(path, sizeof path, "%s/%s/campaign/%s.dccp", argv[1], map, map);
        const unsigned scenes = scene_count(argv[1], map);
        if (campaign_load(&c, path) != 0) { printf("{\"map\":\"%s\",\"error\":\"load: %s\"}\n", map, c.error); failed++; continue; }
        campaign_start(&c, 1);
        {   /* the level's rule (level.c campaign_begin_state, F61): an opening that is a scene starts at the BSP of its first switch */
            int headless = 0;
            const uint32_t opening = getenv("PLAYTHROUGH_NO_OPENING") ? CAMPAIGN_NONE : campaign_opening_bsp(&c, &headless);   /* PLAYTHROUGH_NO_OPENING=1: the raw script, to pin what the rule removes */
            if (getenv("PLAYTHROUGH_TRACE")) printf("  opening %s bsp %d headless %d\n", map, opening == CAMPAIGN_NONE ? -1 : (int)opening, headless);
            if (opening != CAMPAIGN_NONE) c.state.bsp = opening;
            if (getenv("PLAYTHROUGH_QUIET")) {   /* level.c quiet burst, the events the level applies only acked */
                const uint32_t bsp = c.state.bsp;
                float p0[3] = { 0, 0, 0 };
                int over = 0, shown = 0;
                unsigned t = 0;
                for (; t < CAMPAIGN_QUIET_TICKS && !over; t++) {
                    campaign_update(&c, 1.0f / 30.0f, p0);
                    for (const campaign_event_t *e; !over && (e = campaign_event(&c)) != NULL;) {
                        const campaign_event_t copy = *e;
                        const int q = campaign_quiet_ack(&c, &copy);
                        if (q == 2) over = 1;
                        else if (q == 0) { if (copy.type == CAMP_WIN || copy.type == CAMP_LOST) shown++; campaign_ack(&c, copy.id); }
                    }
                }
                printf("quiet %s over %d ticks %u bsp_same %d status %d end_rows %d objective %d\n", map, over, t, c.state.bsp == bsp, (int)c.state.status, shown, (int)c.state.objective);
                return 0;
            }
            if (headless && getenv("PLAYTHROUGH_PUMP")) {   /* mirrors level.c campaign_headless_opening: the same events, the same autosave machine, no level */
                autosave_t as;
                autosave_init(&as);
                int movie_tick = -1, write_tick = -1, skip_window = 0, acked = 0, stray = 0;
                float p0[3] = { 0, 0, 0 };
                for (unsigned t = 0; t < CAMPAIGN_OPENING_TICKS && movie_tick < 0 && !stray; t++) {
                    campaign_update(&c, 1.0f / 30.0f, p0);
                    for (const campaign_event_t *e; movie_tick < 0 && !stray && (e = campaign_event(&c)) != NULL;) {
                        if (e->type == CAMP_MOVIE) { movie_tick = (int)t; break; }
                        if (e->type == CAMP_CHECKPOINT) { if (e->aux == 3) autosave_cancel(&as); else autosave_request(&as, (int)e->aux); }
                        else if (e->type == CAMP_CAMERA && e->aux == CAMP_CAMERA_SKIP) skip_window = (int)e->arg;
                        else if (e->type == CAMP_CAMERA && e->aux != CAMP_CAMERA_CINEMATIC && e->aux != CAMP_CAMERA_CONTROL) { stray = 1; break; }   /* level.c pump: any other camera op ends it */
                        else if (e->type == CAMP_SCREEN && e->aux == CAMP_SCREEN_TITLE) { stray = 1; break; }
                        else if (e->type == CAMP_TELEPORT && (e->arg >= c.point_count || (c.points[e->arg].bsp != CAMPAIGN_NONE && c.points[e->arg].bsp != c.state.bsp))) { stray = 1; break; }   /* level.c pump: a point in another BSP is the level's */
                        else if (e->type != CAMP_SPAWN && e->type != CAMP_WAKE && e->type != CAMP_SCREEN && e->type != CAMP_CAMERA && e->type != CAMP_TELEPORT && e->type != CAMP_CHECKPOINT) { stray = 1; break; }
                        if (campaign_ack(&c, e->id) < 0) { stray = 1; break; }
                        acked++;
                    }
                    if (movie_tick >= 0 || stray) break;
                    if (autosave_tick(&as, 1) == AUTOSAVE_WRITE && write_tick < 0) write_tick = (int)t;
                }
                printf("  pump %s movie_tick %d checkpoint_write_tick %d skip_window %d acked %d stray %d bsp %u" "\n", map, movie_tick, write_tick, skip_window, acked, stray, (unsigned)c.state.bsp);
            }
        }
        const campaign_point_t *start = campaign_start_point(&c, 0);
        float player[3] = { 0, 0, 0 };
        if (start) memcpy(player, start->pos, sizeof player);
        unsigned movies = 0, bsps = 0, wins = 0, losts = 0, other = 0, violations = 0, volumes_entered = 0, kills = 0;
        unsigned movie_seen[16] = { 0 };
        uint64_t last = progress();
        unsigned still = 0, volume_cursor = 0, encounter_cursor = 0, director_phase = 0;
        uint32_t tick = 0;
        char first_violation[160] = "";
        for (; tick < MAX_TICKS && !wins && !losts; tick++) {
            campaign_update(&c, 1.0f / 30.0f, player);
            int moved = 0;
            for (const campaign_event_t *e; (e = campaign_event(&c)) != NULL;) {
                moved = 1;
                if (getenv("PLAYTHROUGH_TRACE") && tick < (uint32_t)atoi(getenv("PLAYTHROUGH_TRACE"))) printf("  trace %s tick %u event type %u arg %u aux %u\n", map, tick, (unsigned)e->type, (unsigned)e->arg, (unsigned)e->aux);   /* PLAYTHROUGH_TRACE=<ticks>: the events of the first ticks, in order */
                if (e->type == CAMP_MOVIE) {
                    if (e->arg >= scenes) { violations++; snprintf(first_violation, sizeof first_violation, "CAMP_MOVIE %u but the package has %u scene(s)", e->arg, scenes); }
                    else if (e->arg < 16) movie_seen[e->arg] = 1;
                    movies++;
                } else if (e->type == CAMP_BSP) {
                    if (e->arg >= CAMPAIGN_MAX_BSPS || !campaign_bsp_name(map_index, e->arg)) { violations++; snprintf(first_violation, sizeof first_violation, "CAMP_BSP %u has no name", e->arg); }
                    bsps++;
                } else if (e->type == CAMP_WIN) wins++;
                else if (e->type == CAMP_LOST) losts++;
                else other++;
                if (campaign_ack(&c, e->id) < 0) { violations++; snprintf(first_violation, sizeof first_violation, "ack refused for event type %u", e->type); break; }
            }
            if (violations) break;
            const uint64_t now = progress();
            (void)moved; (void)now; (void)last;
            if (++still < DIRECTOR_STALL) continue;   /* a fixed cadence: scripts that poll in a loop move their pc for ever, so "no progress" can not be told from it */
            still = 0;
            /* the director: alternate volumes and kills */
            if ((director_phase++ & 1u) == 0u && c.volume_count) {
                const campaign_volume_t *v = &c.volumes[volume_cursor++ % c.volume_count];
                float p[3];
                for (int k = 0; k < 3; k++) p[k] = v->origin[k] + 0.5f * (v->basis[k] * v->extent[0] + v->basis[3 + k] * v->extent[1] + v->basis[6 + k] * v->extent[2]);
                if (campaign_contains(v, p)) memcpy(player, p, sizeof player); else memcpy(player, v->origin, sizeof player);
                volumes_entered++;
            } else if (c.spawn_count) {
                const unsigned target = encounter_cursor++;
                for (uint32_t i = 0; i < c.spawn_count; i++) if (c.spawns[i].encounter == target % CAMPAIGN_MAX_ENCOUNTERS && campaign_spawn_alive(&c, i)) { campaign_set_dead(&c, i); kills++; }   /* only the placed, living ones: a death of an unplaced row is undone by its ai_place */
            }
        }
        campaign_save(&c, &snap);
        unsigned ended = 0, blocked = 0;
        for (uint32_t i = 0; i < c.track_count; i++) {
            const campaign_track_t *t = &c.tracks[i];
            if (c.state.pc[i] == t->start + t->count - 1) ended++;
            else if (c.instructions[c.state.pc[i]].op == CAMP_OP_WAIT) blocked++;
        }
        printf("{\"map\":\"%s\",\"ticks\":%u,\"tracks\":%u,\"ended\":%u,\"blocked_waits\":%u,\"movies\":%u,\"scenes\":%u,\"bsp_switches\":%u,\"won\":%u,\"lost\":%u,\"other_events\":%u,\"volumes\":%u,\"kills\":%u,\"violations\":%u%s%s%s}\n",
               map, tick, c.track_count, ended, blocked, movies, scenes, bsps, wins, losts, other, volumes_entered, kills, violations,
               violations ? ",\"first\":\"" : "", violations ? first_violation : "", violations ? "\"" : "");
        for (unsigned s = 0; s < 16; s++) (void)movie_seen[s];
        if (violations) failed++;
        campaign_free(&c);
    }
    return failed ? 1 : 0;
}

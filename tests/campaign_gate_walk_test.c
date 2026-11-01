/* Campaign gate walker (QA, campaign pass). For each map it loads THAT map's compiled package (the real validator and VM, src/campaign.c, included so evaluate() and track_runs() can be
 * read) and plays it headless like tests/campaign_playthrough_test.c, but with a SOLVER instead of a blind director: every second of game time it reads the predicate of every thread that
 * waits without a timeout and satisfies one leaf of it the way the level would:
 *   VOLUME            the player steps into that trigger volume
 *   LIVING / NONSWARM / STRENGTH / LIVING_FRACTION   the placed units of that ai reference die
 *   GROUP / DEVICE / DEVICE_POWER                    the device goes to 1 (and back to 0 on the next round)
 *   CONV_STATUS       the conversation is finished (a CAMP_CONVERSATION event also finishes it)
 *   ACTION            the player action was seen
 * The player sits in a vehicle seat on odd rounds only (vehicle seat tests answer yes, then no). Leaves only the level can answer (CAN_SEE, AI_STATUS, ALLEGIANCE_BROKEN, ACTORS_VOLUME, vehicles) stay
 * at their zero default, so a map is "reachable" here when its WIN comes WITHOUT them. A wait that never ends is listed ("hard") with its leaf ops.
 * One JSON line per map: won tick, the ordered beats (objective, bsp, movie, win, lost) and the hard waits. Exit 1 on a violation (movie without a scene, nameless bsp, refused ack).
 *   gcc -std=gnu99 -O2 -Isrc -Ithird_party/sh4zam/include tests/campaign_gate_walk_test.c src/autosave.c -lm
 *   campaign_gate_walk_test <assets_build dir> <map> [<map> ...] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "campaign.c"

#define MAX_TICKS (30 * 60 * 45)   /* 45 game minutes a map */
#define ROUND 30                   /* ticks between solver rounds: a fixed cadence (a looping script raises events for ever, so "quiet" never comes) */
#define MAX_BEATS 96

static campaign_t c;
static const char *const MAPS[10] = { "a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40" };   /* src/map.h order */
static const char *const OPS[] = { "CONST", "GLOBAL", "VOLUME", "BSP", "LIVING", "DEVICE", "DIFFICULTY", "NOT", "AND", "OR", "EQ", "NE", "LT", "LE", "GT", "GE", "ADD", "SUB", "MUL", "MAX", "STRENGTH", "SOUND_TIME",
                                   "RANDOM_RANGE", "ACTORS_VOLUME", "CAN_SEE", "QUIET", "ACTION", "GRENADES", "SAVING", "CL_STATUS", "SHIELD", "RANDOM_INT", "CONV_STATUS", "LOOK_INVERTED", "JOYSTICK_NORMAL", "GROUP",
                                   "SAFE_SAVE", "SAFE_SPEAK", "LIVING_FRACTION", "GAME_TIME", "VEH_SEAT_TEST", "VEH_IN_VOLUME", "VEH_REC_TIME", "CAMERA_TIME", "WEAPON_READIED", "NIGHT_VISION", "VEH_GOING", "REVERTED",
                                   "AI_STATUS", "NONSWARM", "DIV", "HUD_TIMER", "OBJ_HEALTH", "PLAYER_HEALTH", "DEVICE_POWER", "ALLEGIANCE_BROKEN", "CONV_VARIANT", "CONV_HOLD" };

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

static unsigned seated;   /* the player sits in a vehicle seat on odd rounds: the seat tests of the scripts answer yes, then no */
static int vehicle_query(void *user, uint32_t kind, uint32_t name, uint32_t code, float point[3]) {
    (void)user; (void)name; (void)point;
    if (kind == CAMP_VQ_SEAT_TEST) return (code >> 16) == 0 && seated;   /* list 0 = the players */
    if (kind == CAMP_VQ_HEALTH) return 1000;
    return 0;
}

static void place_in(float p[3], const campaign_volume_t *v) {
    for (int k = 0; k < 3; k++) p[k] = v->origin[k] + 0.5f * (v->basis[k] * v->extent[0] + v->basis[3 + k] * v->extent[1] + v->basis[6 + k] * v->extent[2]);
    if (!campaign_contains(v, p)) memcpy(p, v->origin, 12);
}

static void satisfy(const campaign_predicate_t *p, float player[3], unsigned round) {
    switch (p->op) {
    case CAMP_P_VOLUME: place_in(player, c.volumes + p->arg); break;
    case CAMP_P_LIVING: case CAMP_P_NONSWARM: case CAMP_P_STRENGTH: case CAMP_P_LIVING_FRACTION:
        for (uint32_t i = 0; i < c.spawn_count; i++)
            if (campaign_spawn_matches(c.spawns + i, p->arg) && campaign_spawn_alive(&c, i)) campaign_set_dead(&c, i);
        break;
    case CAMP_P_GROUP: c.group_value[p->arg] = (round & 1) ? 0.0f : 1.0f; break;
    case CAMP_P_DEVICE: c.state.door_position[p->arg] = (round & 1) ? 0.0f : 1.0f; break;
    case CAMP_P_DEVICE_POWER: c.state.door_power[p->arg] = (round & 1) ? 0.0f : 1.0f; break;
    case CAMP_P_CONV_STATUS: c.state.conv_status[p->arg] = 6; break;
    case CAMP_P_ACTION: c.state.action_flags |= p->arg; break;
    default: break;
    }
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s <assets_build> <map>...\n", argv[0]); return 2; }
    int failed = 0;
    for (int a = 2; a < argc; a++) {
        const char *map = argv[a];
        unsigned mi = 0;
        while (mi < 10 && strcmp(MAPS[mi], map)) mi++;
        char path[512];
        snprintf(path, sizeof path, "%s/%s/campaign/%s.dccp", argv[1], map, map);
        const unsigned scenes = scene_count(argv[1], map);
        memset(&c, 0, sizeof c);
        if (campaign_load(&c, path) != 0) { printf("{\"map\":\"%s\",\"error\":\"load: %s\"}\n", map, c.error); failed++; continue; }
        c.vehicle_query = vehicle_query;
        seated = 0;
        campaign_start(&c, 1);
        int headless = 0;
        const uint32_t opening = campaign_opening_bsp(&c, &headless);   /* level.c campaign_begin_state: an opening that is a scene starts at its BSP */
        if (opening != CAMPAIGN_NONE) c.state.bsp = opening;
        const campaign_point_t *start = campaign_start_point(&c, 0);
        float player[3] = { 0, 0, 0 };
        if (start) memcpy(player, start->pos, sizeof player);
        static char beats[MAX_BEATS][48];
        unsigned beat_count = 0, wins = 0, losts = 0, violations = 0, round = 0, stall = 0;
        uint32_t tick = 0, win_tick = 0;
        char first[160] = "";
        /* one game tick: update, then answer every event the way the level does */
#define STEP() do { \
    c.game_ticks = tick; \
    campaign_update(&c, 1.0f / 30.0f, player); \
    for (const campaign_event_t *e; (e = campaign_event(&c)) != NULL;) { \
    char b[48] = ""; \
    if (e->type == CAMP_OBJECTIVE) snprintf(b, sizeof b, "objective %u", e->arg); \
    else if (e->type == CAMP_BSP) { \
    if (e->arg >= CAMPAIGN_MAX_BSPS || !campaign_bsp_name(mi, e->arg)) { violations++; snprintf(first, sizeof first, "CAMP_BSP %u has no name", e->arg); } \
    snprintf(b, sizeof b, "bsp %u", e->arg); \
    } else if (e->type == CAMP_MOVIE) { \
    if (e->arg >= scenes) { violations++; snprintf(first, sizeof first, "CAMP_MOVIE %u but the package has %u scene(s)", e->arg, scenes); } \
    snprintf(b, sizeof b, "movie %u", e->arg); \
    } else if (e->type == CAMP_WIN) { wins++; win_tick = tick; snprintf(b, sizeof b, "win"); } \
    else if (e->type == CAMP_LOST) { losts++; snprintf(b, sizeof b, "lost by %.30s", c.pending_track < c.track_count ? c.tracks[c.pending_track].name : "-"); } \
    else if (e->type == CAMP_CONVERSATION) c.state.conv_status[e->arg] = 6; \
    else if (e->type == CAMP_DOOR && (e->aux == CAMP_DOOR_GROUP || e->aux == CAMP_DOOR_GROUP_IMMEDIATE)) c.group_value[e->arg] = e->value; \
    if (b[0] && beat_count < MAX_BEATS) memcpy(beats[beat_count++], b, sizeof b); \
    if (campaign_ack(&c, e->id) < 0) { violations++; snprintf(first, sizeof first, "ack refused for event type %u", e->type); break; } \
    } \
    if (c.state.timer_enabled && !c.state.timer_paused) c.state.timer_reference++; \
    tick++; \
    } while (0)
        while (tick < MAX_TICKS && !wins && !losts && !violations) {
            STEP();
            if (++stall < ROUND) continue;
            stall = 0;
            round++;
            seated = round & 1u;
            /* a volume wait polls every 30 ticks and there is one player: tour the volumes the blocked waits name, a dwell of one period each */
            uint32_t tour[64];
            unsigned tours = 0;
            for (uint32_t t = 0; t < c.track_count; t++) {
                if (!track_runs(&c, t)) continue;
                const campaign_instruction_t *in = c.instructions + c.state.pc[t];
                if (in->op != CAMP_OP_WAIT || evaluate(&c, in->a, in->b)) continue;
                for (uint32_t i = in->a; i < in->a + in->b; i++) {
                    const campaign_predicate_t *p = c.predicates + i;
                    uint32_t volume = p->op == CAMP_P_VOLUME ? p->arg : CAMPAIGN_NONE;
                    if (p->op == CAMP_P_BSP && i + 2 < in->a + in->b && c.predicates[i + 1].op == CAMP_P_CONST && c.predicates[i + 2].op == CAMP_P_EQ)   /* bsp == n: walk into the switch volume that leads there */
                        for (uint32_t s = 0; s < c.switch_count; s++)
                            if (c.switches[s].destination == (uint32_t)c.predicates[i + 1].value && c.switches[s].source == c.state.bsp) volume = c.switches[s].volume;
                    if (volume == CAMPAIGN_NONE) { satisfy(p, player, round); continue; }
                    unsigned k = 0;
                    while (k < tours && tour[k] != volume) k++;
                    if (k == tours && tours < 64) tour[tours++] = volume;
                }
            }
            if (getenv("WALK_DEBUG") && round < 6) printf("round %u tick %u tours %u bsp %u\n", round, tick, tours, (unsigned)c.state.bsp);
            for (unsigned k = 0; k < tours && !wins && !losts && !violations; k++) {
                place_in(player, c.volumes + tour[k]);
                for (unsigned d = 0; d < ROUND + 2 && !wins && !losts && !violations; d++) STEP();
            }
            if (start) memcpy(player, start->pos, sizeof player);   /* park at the start: standing in a BSP switch volume would bounce the BSP for ever */
        }
        printf("{\"map\":\"%s\",\"ticks\":%u,\"won\":%u,\"lost\":%u,\"win_tick\":%u,\"scenes\":%u,\"violations\":%u,\"beats\":[", map, tick, wins, losts, win_tick, scenes, violations);
        for (unsigned i = 0; i < beat_count; i++) printf("%s\"%s\"", i ? "," : "", beats[i]);
        printf("],\"hard\":[");
        unsigned hard = 0;
        for (uint32_t t = 0; t < c.track_count; t++) {
            const campaign_instruction_t *in = c.instructions + c.state.pc[t];
            if (c.state.pc[t] == c.tracks[t].start + c.tracks[t].count - 1 || in->op != CAMP_OP_WAIT || in->value >= 0) continue;
            printf("%s{\"track\":\"%s\",\"dormant\":%d,\"ops\":[", hard++ ? "," : "", c.tracks[t].name, !track_runs(&c, t));
            for (uint32_t i = in->a; i < in->a + in->b; i++) printf("%s\"%s\"", i > in->a ? "," : "", c.predicates[i].op < sizeof OPS / sizeof *OPS ? OPS[c.predicates[i].op] : "?");
            printf("]}");
        }
        printf("]%s%s%s}\n", violations ? ",\"first\":\"" : "", violations ? first : "", violations ? "\"" : "");
        if (violations) failed++;
        campaign_free(&c);
    }
    return failed ? 1 : 0;
}

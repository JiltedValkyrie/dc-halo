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
 *   gcc -std=gnu99 -O2 -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/campaign_gate_walk_test.c src/autosave.c -lm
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

static int route;   /* WALK_ROUTE=1: only the mission_* threads are driven; no direct device writes; the player looks at what a can_see wait names; ai_status answers from the living units */
static int ai_status_stub(void *user, uint32_t ref) {   /* the highest status of the living placed units of an ai reference: 6 (shooting) when there is one near, else 0 */
    (void)user;
    for (uint32_t i = 0; i < c.spawn_count; i++)
        if (campaign_spawn_matches(c.spawns + i, ref) && campaign_spawn_alive(&c, i)) return 6;
    return 0;
}

static void look_at(const campaign_predicate_t *p) {   /* can_see (campaign.c): put the target dead ahead of the eye */
    float point[3];
    if (p->arg >= CAMP_SEE_DOOR) {
        if ((p->arg & 0xff000000u) == CAMP_SEE_FLAG) memcpy(point, c.points[p->arg & 0xffffu].pos, sizeof point);
        else {
            for (uint32_t i = 0; i < c.door_count; i++) if (c.doors[i].object_name == (p->arg & 0xffffu)) { memcpy(point, c.doors[i].pos, sizeof point); point[2] += c.doors[i].height * 0.5f; return; }
            return;
        }
    } else {
        const uint32_t n = (uint32_t)p->value >> 10;
        const int nth = campaign_nth_living_spawn(&c, p->arg, n ? n - 1u : 0u);
        if (nth < 0) return;
        memcpy(point, c.spawn_pos ? c.spawn_pos[nth] : c.spawns[nth].pos, sizeof point);
        point[2] += 0.5f;
    }
    c.view_eye[0] = point[0] - 1.0f; c.view_eye[1] = point[1]; c.view_eye[2] = point[2];
    c.view_dir[0] = 1.0f; c.view_dir[1] = 0.0f; c.view_dir[2] = 0.0f;
}

/* a script's door event, followed the way the level's devices would end up: a group goes to its value and takes its machines along, a single device goes to the position / power asked for */
static void door_event(const campaign_event_t *e) {
    if (e->aux == CAMP_DOOR_GROUP || e->aux == CAMP_DOOR_GROUP_IMMEDIATE) {
        if (e->arg >= CAMPAIGN_MAX_GROUPS) return;
        c.group_value[e->arg] = e->value;
        for (uint32_t i = 0; i < c.door_count; i++)
            if (c.doors[i].position_group == e->arg && c.doors[i].object_name < CAMPAIGN_MAX_OBJECTS) c.state.door_position[c.doors[i].object_name] = e->value;
    } else if ((e->aux == CAMP_DOOR_POSITION || e->aux == CAMP_DOOR_POSITION_IMMEDIATE) && e->arg < CAMPAIGN_MAX_OBJECTS) c.state.door_position[e->arg] = e->value;
    else if (e->aux == CAMP_DOOR_POWER && e->arg < CAMPAIGN_MAX_OBJECTS) c.state.door_power[e->arg] = e->value;
}

/* route mode: the threads worth driving. The mission_* threads, and every thread that sets a global a driven thread waits on (to a fixed point): the story's helpers, not the whole map */
static uint8_t needed[CAMPAIGN_MAX_TRACKS];
static int extras_on, no_story;
static void needed_threads(void) {
    memset(needed, 0, sizeof needed);
    /* one story front at a time (the story is a line: a section script of mission_* erases and re-places the encounters of the one before): the first mission_* thread that runs and has not ended,
     * the dispatcher (the first mission_* thread, the one that wakes the others) only when none of them is open */
    uint32_t front = CAMPAIGN_NONE, dispatcher = CAMPAIGN_NONE;
    unsigned story_threads = 0;
    for (uint32_t t = 0; t < c.track_count; t++) story_threads += !strncmp(c.tracks[t].name, "mission_", 8);
    no_story = !story_threads;
    if (!story_threads) memset(needed, 1, c.track_count);   /* a map whose story is not in mission_* threads (c40, d40): every thread, the solver's rules for doors and looks */
    for (uint32_t t = 0; t < c.track_count; t++) {
        if (strncmp(c.tracks[t].name, "mission_", 8) || !track_runs(&c, t) || c.state.pc[t] == c.tracks[t].start + c.tracks[t].count - 1) continue;
        {   /* a thread that sleeps on a constant false (sleep -1: parked on purpose) is no front */
            const campaign_instruction_t *w = c.instructions + c.state.pc[t];
            if (w->op == CAMP_OP_WAIT && w->b == 1 && c.predicates[w->a].op == CAMP_P_CONST && c.predicates[w->a].value == 0.0f) continue;
        }
        if (dispatcher == CAMPAIGN_NONE) dispatcher = t;
        else if (front == CAMPAIGN_NONE) front = t;
    }
    if (extras_on && getenv("WALK_EXTRA")) {   /* (after the win, WALK_DRAIN) extra threads to drive besides the front (comma list), for finding what keeps them from ending */
        char list[512], key[48];
        snprintf(list, sizeof list, ",%s,", getenv("WALK_EXTRA"));
        for (uint32_t t = 0; t < c.track_count; t++) { snprintf(key, sizeof key, ",%s,", c.tracks[t].name); if (strstr(list, key)) needed[t] = 1; }
    }
    if (front != CAMPAIGN_NONE) needed[front] = 1;
    else if (dispatcher != CAMPAIGN_NONE) needed[dispatcher] = 1;
    for (uint32_t t = 0; t < c.track_count; t++)   /* the thread that ends the game (game_won) is part of the route once the story is done */
        for (uint32_t pc = c.tracks[t].start; front == CAMPAIGN_NONE && dispatcher == CAMPAIGN_NONE && pc < c.tracks[t].start + c.tracks[t].count; pc++)
            if (c.instructions[pc].op == CAMP_OP_EVENT && c.instructions[pc].a == CAMP_WIN) { needed[t] = 1; break; }
    for (int changed = 1, pass = 0; changed && pass < 12; pass++) {
        changed = 0;
        for (uint32_t t = 0; t < c.track_count; t++) {
            if (needed[t] && !track_runs(&c, t)) {   /* asleep: whoever wakes it is needed too */
                for (uint32_t u = 0; u < c.track_count; u++) {
                    if (needed[u]) continue;
                    for (uint32_t pc = c.tracks[u].start; pc < c.tracks[u].start + c.tracks[u].count; pc++)
                        if (c.instructions[pc].op == CAMP_OP_EVENT && c.instructions[pc].a == CAMP_WAKE && c.instructions[pc].b == t) { needed[u] = 1; changed = 1; break; }
                }
                continue;
            }
            if (!needed[t]) continue;
            const campaign_instruction_t *in = c.instructions + c.state.pc[t];
            if (in->op != CAMP_OP_WAIT) continue;
            for (uint32_t i = in->a; i < in->a + in->b; i++) {
                const campaign_predicate_t *p = c.predicates + i;
                uint32_t group = CAMPAIGN_NONE;
                if (p->op == CAMP_P_DEVICE || p->op == CAMP_P_DEVICE_POWER)
                    for (uint32_t d = 0; d < c.door_count; d++) if (c.doors[d].object_name == p->arg) group = p->op == CAMP_P_DEVICE ? c.doors[d].position_group : c.doors[d].power_group;
                for (uint32_t u = 0; u < c.track_count; u++) {
                    if (needed[u]) continue;
                    for (uint32_t pc = c.tracks[u].start; pc < c.tracks[u].start + c.tracks[u].count; pc++) {
                        const campaign_instruction_t *w = c.instructions + pc;
                        int hit = 0;
                        if (p->op == CAMP_P_GLOBAL) hit = w->op == CAMP_OP_SET && w->a == p->arg;   /* who sets the global */
                        else if (p->op == CAMP_P_LIVING || p->op == CAMP_P_AI_STATUS || p->op == CAMP_P_STRENGTH || p->op == CAMP_P_NONSWARM || p->op == CAMP_P_LIVING_FRACTION)
                            hit = w->op == CAMP_OP_EVENT && w->a == CAMP_SPAWN && p->arg < CAMP_SEE_DOOR && (w->b & 65535u) == (p->arg & 65535u);   /* who places the encounter */
                        else if (p->op == CAMP_P_DEVICE || p->op == CAMP_P_DEVICE_POWER)
                            hit = w->op == CAMP_OP_EVENT && w->a == CAMP_DOOR && (w->b == p->arg || (group != CAMPAIGN_NONE && w->b == group && (w->c == CAMP_DOOR_GROUP || w->c == CAMP_DOOR_GROUP_IMMEDIATE)));   /* who moves the device */
                        if (hit) { needed[u] = 1; changed = 1; break; }
                    }
                }
            }
        }
    }
}

/* the switch volume of the first hop on the shortest way from one BSP to another (a breadth first search over the switches); CAMPAIGN_NONE when there is none */
static uint32_t bsp_hop(uint32_t from, uint32_t to) {
    uint32_t first[CAMPAIGN_MAX_BSPS], queue[CAMPAIGN_MAX_BSPS], head = 0, tail = 0;
    for (uint32_t b = 0; b < CAMPAIGN_MAX_BSPS; b++) first[b] = CAMPAIGN_NONE - 1u;   /* unvisited */
    if (from >= CAMPAIGN_MAX_BSPS || to >= CAMPAIGN_MAX_BSPS || from == to) return CAMPAIGN_NONE;
    first[from] = CAMPAIGN_NONE;
    queue[tail++] = from;
    while (head < tail) {
        const uint32_t b = queue[head++];
        for (uint32_t s = 0; s < c.switch_count; s++) {
            const campaign_switch_t *w = c.switches + s;
            if (w->source != b || w->destination >= CAMPAIGN_MAX_BSPS || first[w->destination] != CAMPAIGN_NONE - 1u) continue;
            first[w->destination] = b == from ? w->volume : first[b];
            if (w->destination == to) return first[to];
            queue[tail++] = w->destination;
        }
    }
    return CAMPAIGN_NONE;
}

/* Solver story order for a map whose story is not in mission_* threads (c40, d40): the threads that end the game (a track with the win, and the tracks that wake one) are answered LAST, once
 * the story has shown no new beat (objective, bsp, movie) for ENDGAME_WAIT rounds. Without it the solver walks into the final volume as soon as it is woken and the game ends before the rest of the story ran (d40: the
 * finale checked the countdown that enc5_3_dialog / timer_begin start later, and "lost" fired). It stays a walker rule, the package is not changed. */
#define ENDGAME_WAIT 20   /* rounds without a new beat */
static uint8_t endgame[CAMPAIGN_MAX_TRACKS];
static void endgame_threads(void) {
    uint8_t wins[CAMPAIGN_MAX_TRACKS];
    memset(endgame, 0, sizeof endgame);
    memset(wins, 0, sizeof wins);
    for (uint32_t t = 0; t < c.track_count; t++)
        for (uint32_t pc = c.tracks[t].start; pc < c.tracks[t].start + c.tracks[t].count; pc++)
            if (c.instructions[pc].op == CAMP_OP_EVENT && c.instructions[pc].a == CAMP_WIN) wins[t] = endgame[t] = 1;
    for (uint32_t t = 0; t < c.track_count; t++)
        for (uint32_t pc = c.tracks[t].start; pc < c.tracks[t].start + c.tracks[t].count; pc++)
            if (c.instructions[pc].op == CAMP_OP_EVENT && c.instructions[pc].a == CAMP_WAKE && c.instructions[pc].b < c.track_count && wins[c.instructions[pc].b]) endgame[t] = 1;
}

static uint8_t wrecked[CAMPAIGN_MAX_OBJECTS];   /* vehicles the player has destroyed (health 0) */
static unsigned seated;   /* the player sits in a vehicle seat on odd rounds: the seat tests of the scripts answer yes, then no */
static int vehicle_query(void *user, uint32_t kind, uint32_t name, uint32_t code, float point[3]) {
    (void)user; (void)name; (void)point;
    if (kind == CAMP_VQ_SEAT_TEST) return (code >> 16) == 0 && seated;   /* list 0 = the players */
    if (kind == CAMP_VQ_HEALTH) return name < CAMPAIGN_MAX_OBJECTS && wrecked[name] ? 0 : 1000;
    return 0;
}

/* d40 (the Maw) shutdown: enc5_1_manager lights a switch (device_set_power on its light), waits for the player to press it (device position != 0), then watches the two generator vehicles of that
 * switch for health <= 0.1 (g32..g35, g18 counts them, enc5_1 waits g39 >= 1..4 -> timer_begin). No wait names these devices, so the solver cannot read them off a wait: this is the player's part,
 * modelled by hand, each switch pressed once its light is on, its generators wrecked a round later. Reachability only: that the scripts CAN get from there to the timer and the end. */
static const struct { uint32_t sw, light, gen[2]; } MAW[4] = { { 5, 9, { 23, 66 } }, { 3, 8, { 22, 65 } }, { 0, 6, { 20, 63 } }, { 2, 7, { 21, 64 } } };
static void maw_player(void) {
    static uint8_t step[4];
    for (unsigned i = 0; i < 4; i++) {
        if (step[i] == 1) { wrecked[MAW[i].gen[0]] = wrecked[MAW[i].gen[1]] = 1; step[i] = 2; }
        else if (step[i] == 0 && c.state.door_power[MAW[i].light] >= 1.0f) { c.state.door_position[MAW[i].sw] = 1.0f; step[i] = 1; }
    }
}

static void place_in(float p[3], const campaign_volume_t *v) {
    for (int k = 0; k < 3; k++) p[k] = v->origin[k] + 0.5f * (v->basis[k] * v->extent[0] + v->basis[3 + k] * v->extent[1] + v->basis[6 + k] * v->extent[2]);
    if (!campaign_contains(v, p)) memcpy(p, v->origin, 12);
}

/* a device value: the first of 1, 0, 0.5 that makes the whole wait true (a toggle by round would alias with the 30 tick poll); stays at the last tried if none does */
static void device_value(float *slot, const campaign_instruction_t *wait) {
    static const float TRY[3] = { 1.0f, 0.0f, 0.5f };
    for (unsigned k = 0; k < 3; k++) { *slot = TRY[k]; if (evaluate(&c, wait->a, wait->b)) return; }
}

/* route: a door that operates automatically (machine flag bit 0 clear, campaign.h campaign_door_t) and has power opens when the player is at it (OpenCE devices/device_machines.c:217-282 machine_update: every 4 ticks, any biped in the activation radius; a scenario group does not stop it; a script is a second opener). Modelled as the player reaching the door: logic only, the walk does not prove the geometry gets the player there */
static int auto_door(uint32_t object) {
    for (uint32_t d = 0; d < c.door_count; d++) {
        if (c.doors[d].object_name != object) continue;
        if ((c.doors[d].machine_flags & 1u)  || c.state.door_power[object] <= 0.0f) return 0;   /* not automatic (bit 0 set: script or control only), or without power */
        return 1;
    }
    return 0;
}

/* route: a control placement (campaign_door_t type 3) that drives the group and exists now (scripted object_create, or never destroyed): the player presses it and the group goes to the value it is asked for */
static int control_drives(uint32_t group) {
    for (uint32_t d = 0; d < c.door_count; d++)
        if (c.doors[d].type == 3 && (c.doors[d].position_group == group || c.doors[d].power_group == group) && campaign_object_alive(&c, c.doors[d].object_name, 1)) return 1;
    return 0;
}

/* a control press: the group goes to the first of 1, 0, 0.5 that makes the wait true, and its machines follow */
static void press_group(uint32_t group, const campaign_instruction_t *wait) {
    static const float TRY[3] = { 1.0f, 0.0f, 0.5f };
    for (unsigned k = 0; k < 3; k++) {
        c.group_value[group] = TRY[k];
        for (uint32_t d = 0; d < c.door_count; d++) if (c.doors[d].position_group == group && c.doors[d].object_name < CAMPAIGN_MAX_OBJECTS) c.state.door_position[c.doors[d].object_name] = TRY[k];
        if (evaluate(&c, wait->a, wait->b)) return;
    }
}

static void satisfy(const campaign_predicate_t *p, const campaign_instruction_t *wait, float player[3]) {
    switch (p->op) {
    case CAMP_P_VOLUME: place_in(player, c.volumes + p->arg); break;
    case CAMP_P_LIVING: case CAMP_P_NONSWARM: case CAMP_P_STRENGTH: case CAMP_P_LIVING_FRACTION:
        for (uint32_t i = 0; i < c.spawn_count; i++)
            if (campaign_spawn_matches(c.spawns + i, p->arg) && campaign_spawn_alive(&c, i)) campaign_set_dead(&c, i);
        break;
    case CAMP_P_CAN_SEE: if (route) look_at(p); break;
    case CAMP_P_GROUP:
        if (route && !control_drives(p->arg)) break;   /* a group moves by a control the player presses (it must exist) or by its script event */
        if (route) press_group(p->arg, wait);
        else device_value(c.group_value + p->arg, wait);
        break;
    case CAMP_P_DEVICE:
        if (route && !auto_door(p->arg)) {   /* not automatic: its group goes when the player presses an existing control that drives it, else only a script event moves it */
            for (uint32_t d = 0; d < c.door_count; d++)
                if (c.doors[d].object_name == p->arg && c.doors[d].position_group != CAMPAIGN_NONE && control_drives(c.doors[d].position_group)) press_group(c.doors[d].position_group, wait);
            break;
        }
        device_value(c.state.door_position + p->arg, wait);
        break;
    case CAMP_P_DEVICE_POWER: if (route) break; device_value(c.state.door_power + p->arg, wait); break;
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
        memset(wrecked, 0, sizeof wrecked);
        if (campaign_load(&c, path) != 0) { printf("{\"map\":\"%s\",\"error\":\"load: %s\"}\n", map, c.error); failed++; continue; }
        c.vehicle_query = vehicle_query;
        route = getenv("WALK_ROUTE") != NULL;
        if (route) c.ai_status = ai_status_stub;
        memset(c.view_dir, 0, sizeof c.view_dir);
        seated = 0;
        campaign_start(&c, 1);
        int headless = 0;
        const uint32_t opening = campaign_opening_bsp(&c, &headless);   /* level.c campaign_begin_state: an opening that is a scene starts at its BSP */
        if (opening != CAMPAIGN_NONE) c.state.bsp = opening;
        const campaign_point_t *start = campaign_start_point(&c, 0);
        float player[3] = { 0, 0, 0 };
        if (start) memcpy(player, start->pos, sizeof player);
        static char beats[MAX_BEATS][48];
        unsigned beat_count = 0, wins = 0, losts = 0, violations = 0, round = 0, stall = 0, last_beat = 0;
        int ordered = 1;   /* a map with no mission_* thread: its end waits for the rest (endgame_threads) */
        for (uint32_t t = 0; t < c.track_count; t++) if (!strncmp(c.tracks[t].name, "mission_", 8)) ordered = 0;
        endgame_threads();
        uint32_t tick = 0, win_tick = 0;
        int camera_left = 0;   /* camera_time (level.c: scam.timer * 30): the ticks left of the last camera_set transition, counted down; a30's extraction scenes sleep on (camera_time - 30) and a negative sleep ends the thread */
        char first[160] = "";
        /* one game tick: update, then answer every event the way the level does */
#define STEP() do { \
    c.game_ticks = tick; \
    if (camera_left > 0) camera_left--; \
    c.camera_ticks = (float)camera_left; \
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
    else if (e->type == CAMP_DOOR) door_event(e); \
    else if (e->type == CAMP_CAMERA && e->aux == CAMP_CAMERA_SET) camera_left = e->value > 0.0f ? (int)e->value : 0; \
    if (e->type == CAMP_WAKE && getenv("WALK_WAKE") && e->arg < c.track_count) printf("wake %s by %s tick %u\n", c.tracks[e->arg].name, c.pending_track < c.track_count ? c.tracks[c.pending_track].name : "-", tick); \
    if (e->type == CAMP_HUD_TIMER && getenv("WALK_WAKE")) printf("timer aux %u by %s tick %u\n", e->aux, c.pending_track < c.track_count ? c.tracks[c.pending_track].name : "-", tick); \
    if (b[0] && beat_count < MAX_BEATS) { memcpy(beats[beat_count++], b, sizeof b); last_beat = round; } \
    if (campaign_ack(&c, e->id) < 0) { violations++; snprintf(first, sizeof first, "ack refused for event type %u", e->type); break; } \
    } \
    if (c.state.timer_enabled && !c.state.timer_paused) c.state.timer_reference++; \
    tick++; \
    } while (0)
        uint32_t limit = MAX_TICKS; int drained = 0, won_before = 0;
    again:
        while (tick < limit && !wins && !losts && !violations) {
            STEP();
            if (++stall < ROUND) continue;
            stall = 0;
            round++;
            seated = round & 1u;
            /* a volume wait polls every 30 ticks and there is one player: tour the volumes the blocked waits name, a dwell of one period each */
            uint32_t tour[256];   /* d40 has 158 volumes and a wait on most of them: 64 starved the late tracks for ever */
            unsigned tours = 0;
            if (getenv("WALK_DEBUG") && round % 4 == 0 && round < 120) { unsigned al = 0, pl = 0; for (uint32_t i = 0; i < c.spawn_count; i++) if (c.spawns[i].encounter == (unsigned)atoi(getenv("WALK_DEBUG"))) { pl += campaign_spawn_placed(&c, i); al += campaign_spawn_alive(&c, i); } printf("round %u enc placed %u alive %u\n", round, pl, al); }
            if (route) needed_threads();
            if (!strcmp(map, "d40")) maw_player();
            int story_bsp = 0;   /* one player is in one BSP: while a story thread (mission_*) waits for a BSP, a loop thread that waits for another one (c10 flicker_bridge: bsp 3) must not pull the walker back and forth */
            for (uint32_t t = 0; t < c.track_count && !story_bsp; t++) {
                if (strncmp(c.tracks[t].name, "mission_", 8) || !track_runs(&c, t)) continue;
                const campaign_instruction_t *in = c.instructions + c.state.pc[t];
                if (in->op != CAMP_OP_WAIT || evaluate(&c, in->a, in->b)) continue;
                for (uint32_t i = in->a; i + 2 < in->a + in->b; i++)
                    if (c.predicates[i].op == CAMP_P_BSP && c.predicates[i + 1].op == CAMP_P_CONST && c.predicates[i + 2].op == CAMP_P_EQ) story_bsp = 1;
            }
            for (uint32_t t = 0; t < c.track_count; t++) {
                if (!track_runs(&c, t)) continue;
                const campaign_instruction_t *in = c.instructions + c.state.pc[t];
                if (in->op != CAMP_OP_WAIT || evaluate(&c, in->a, in->b)) continue;
                if (route && !needed[t]) continue;
                if (ordered && endgame[t] && round - last_beat < ENDGAME_WAIT) continue;   /* the end of the game waits for the rest of the story */
                for (uint32_t i = in->a; i < in->a + in->b; i++) {
                    const campaign_predicate_t *p = c.predicates + i;
                    uint32_t volume = p->op == CAMP_P_VOLUME ? p->arg : CAMPAIGN_NONE;
                    if (p->op == CAMP_P_BSP && i + 2 < in->a + in->b && c.predicates[i + 1].op == CAMP_P_CONST && c.predicates[i + 2].op == CAMP_P_EQ) {   /* bsp == n: walk into the switch volume that leads there */
                        if (story_bsp && strncmp(c.tracks[t].name, "mission_", 8)) continue;
                        volume = bsp_hop(c.state.bsp, (uint32_t)c.predicates[i + 1].value);
                    }
                    if (volume == CAMPAIGN_NONE) { satisfy(p, in, player); continue; }
                    unsigned k = 0;
                    while (k < tours && tour[k] != volume) k++;
                    if (k == tours && tours < 256) tour[tours++] = volume;
                }
            }
            if (route && no_story && !tours && round % 4 == 0) {   /* no story thread and nothing to do: the story goes on by walking on, through a BSP switch volume of this BSP (the player crossing into the next area) */
                for (uint32_t k = 0, seen = 0; k < c.switch_count && !tours; k++)
                    if (c.switches[k].source == c.state.bsp && seen++ == (round / 4) % 4u) tour[tours++] = c.switches[k].volume;
            }
            if (getenv("WALK_DEBUG") && round < 6) printf("round %u tick %u tours %u bsp %u\n", round, tick, tours, (unsigned)c.state.bsp);
            for (unsigned k = 0; k < tours && !wins && !losts && !violations; k++) {
                place_in(player, c.volumes + tour[k]);
                for (unsigned d = 0; d < ROUND + 2 && !wins && !losts && !violations; d++) STEP();
            }
            if (start) memcpy(player, start->pos, sizeof player);   /* park at the start: standing in a BSP switch volume would bounce the BSP for ever */
        }
        if (route && wins && getenv("WALK_DRAIN") && !drained) {   /* after the win: keep the world going so the helper threads (WALK_EXTRA) have time to end; the win stays counted */
            drained = 1; extras_on = 1; limit = tick + (uint32_t)atoi(getenv("WALK_DRAIN")); c.state.status = CAMP_PLAYING; wins = 0; won_before = 1; stall = 0;
            goto again;
        }
        printf("{\"map\":\"%s\",\"ticks\":%u,\"won\":%u,\"lost\":%u,\"win_tick\":%u,\"scenes\":%u,\"violations\":%u,\"beats\":[", map, tick, (unsigned)(wins || won_before), losts, win_tick, scenes, violations);
        for (unsigned i = 0; i < beat_count; i++) printf("%s\"%s\"", i ? "," : "", beats[i]);
        printf("],\"mode\":\"%s\",\"mission_open\":[", route ? "route" : "solver");
        for (uint32_t t = 0, n = 0; t < c.track_count; t++) {
            const campaign_instruction_t *in = c.instructions + c.state.pc[t];
            if (strncmp(c.tracks[t].name, "mission_", 8) || c.state.pc[t] == c.tracks[t].start + c.tracks[t].count - 1) continue;
            printf("%s{\"track\":\"%s\",\"dormant\":%d,\"pc\":%u,\"op\":%u,\"leaves\":[", n++ ? "," : "", c.tracks[t].name, !track_runs(&c, t), c.state.pc[t] - c.tracks[t].start, in->op);
            if (in->op == CAMP_OP_WAIT) for (uint32_t i = in->a; i < in->a + in->b; i++) printf("%s\"%s\"", i > in->a ? "," : "", c.predicates[i].op < sizeof OPS / sizeof *OPS ? OPS[c.predicates[i].op] : "?");
            printf("]}");
        }
        printf("],\"route_open\":[");
        if (route) needed_threads();
        for (uint32_t t = 0, n = 0; route && t < c.track_count; t++) {
            const campaign_instruction_t *in = c.instructions + c.state.pc[t];
            if (!needed[t] || c.state.pc[t] == c.tracks[t].start + c.tracks[t].count - 1) continue;
            printf("%s{\"track\":\"%s\",\"dormant\":%d,\"pc\":%u,\"op\":%u,\"leaves\":[", n++ ? "," : "", c.tracks[t].name, !track_runs(&c, t), c.state.pc[t] - c.tracks[t].start, in->op);
            if (in->op == CAMP_OP_WAIT) for (uint32_t i = in->a; i < in->a + in->b; i++) printf("%s\"%s\"", i > in->a ? "," : "", c.predicates[i].op < sizeof OPS / sizeof *OPS ? OPS[c.predicates[i].op] : "?");
            printf("]}");
        }
        printf("],\"hard\":[");
        unsigned hard = 0;
        for (uint32_t t = 0; t < c.track_count; t++) {
            const campaign_instruction_t *in = c.instructions + c.state.pc[t];
            if (c.state.pc[t] == c.tracks[t].start + c.tracks[t].count - 1 || in->op != CAMP_OP_WAIT || in->value >= 0) continue;
            printf("%s{\"track\":\"%s\",\"dormant\":%d,\"pc\":%u,\"ops\":[", hard++ ? "," : "", c.tracks[t].name, !track_runs(&c, t), c.state.pc[t] - c.tracks[t].start);
            for (uint32_t i = in->a; i < in->a + in->b; i++) printf("%s\"%s\"", i > in->a ? "," : "", c.predicates[i].op < sizeof OPS / sizeof *OPS ? OPS[c.predicates[i].op] : "?");
            printf("]}");
        }
        printf("]%s%s%s}\n", violations ? ",\"first\":\"" : "", violations ? first : "", violations ? "\"" : "");
        if (violations) failed++;
        campaign_free(&c);
    }
    return failed ? 1 : 0;
}

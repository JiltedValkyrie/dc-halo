/* Simulated bot walks (#586): the REAL bot brain (src/mp_bot.h mp_bots_think, mp_bots_plan_one) walking the REAL mover (src/actor_mover.c amove_step on bipmove.c) over a
 * built multiplayer map's collision and nav graph, with no fighting. Host only: nothing of it is on the disc. Driven by tools/assets/mp_simwalk.py, which writes the world file
 * and reads the rows back (the same node-to-node analysis as the booted play traces, tools/assets/mp_playtrace.py).
 *   mp_simwalk_probe personas
 *       prints one `PERSONA i aggression roam walk_pct hop camper` row per persona row of mp_bot.h.
 *   mp_simwalk_probe walk <map .dcc> <map .dcm> <mpnav.bin> <world file>
 *       world file rows (text, one per line; # comments):
 *         T ticks life seed      ticks to run, the ticks each life lasts (then the body dies and respawns at another start), the seed
 *         H h2                   1: a Halo 2 arena (its fall-kill speed), 0 a Halo CE map
 *         K primary secondary    the match's spawn guns (WPN_*, 255 none; src/mp_loadout.h): every body holds them, as a bot does at its spawn
 *         S x y z facing         a player start
 *         I x y z kind wpn value a bot item (mp_bot.h mp_item_t: kind MP_ITEM_*, wpn WPN_* or 255, value as mp_bot_items.h gives it)
 *         B persona skill trace  a body: persona row (255 none, 254 the explorer: walks to random nav nodes), skill 0..3, 1 its rows are printed
 * The body step is level.c mp_level_bot_act's on-foot path: turn at MP_LEVEL_TURN, the step clamped to the walk speed x the persona's walk_pct, amove_step, the jumper's
 * four-tick hop lift after mp_level_hop_room's room check. No fighting: every body wears camouflage over half on (mp_bot_sees never sees it, actor_perception.c:4183), the
 * radar is off and nobody is heard, so no bot ever takes a target and each walks its own roam, items, seek and unstick legs. Not modelled: vehicles, lifts, doors, the
 * game type's objective, teleporter flags (a TELEPORT link of a bot's route moves the body to the link's end when it comes within MP_SIM_TEL_WU of the start).
 * Output (stdout):
 *   PLAYTRACE SIM v1 bodies n ticks t life l seed s h2 h radius r speed v   the header: a booted-trace reader refuses a log with it (mp_playtrace.parse_all sim=False)
 *   ST bb tttt xxxx yyyy zzzz g        body bb, tick (hex, not wrapped), feet at 1/16 wu (int16 two's complement), grounded: a 4 Hz sample of a traced body
 *   SE bb tttt k                       an edge of a traced body: S spawn, D death (the life ended), F a fall death, J a hop, L a landing, B blocked (mp_bot_stuck), T teleport
 *   SW bb tttt at x y z ... to x y z (d wu) moved m   any body, a second into a push with no progress (halfway to mp_bot_stuck's BLOCKED): where it stands, what it walks at
 *   SB ...                             SIMWALK_VERBOSE only: the brain's state when the BLOCKED fires
 *   SR bb tttt link a b                any body: the route link a -> b walked when BLOCKED fired
 *   SP bb tttt link a b                any body: it reached the end of the route link a -> b
 *   line <dcc> <dcm> ax ay az bx by    one body walks a -> b for 3 s on the mover, LINE rows every 0.5 s (is a jam a wall or the brain)
 *   SIM END stuck n falls f hops h teleports t   the counts over all bodies */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actor_mover.h"
#include "collision.h"
#include "fall_damage.h"
#include "gameplay.h"
#include "mp_bot.h"
#include "player_motion.h"

#define MP_SIM_BODIES 16
#define MP_SIM_ITEMS 64
#define MP_SIM_STARTS 64
#define MP_SIM_SAMPLE 8          /* ticks between samples: 3.75 Hz, the booted trace's about 4 Hz */
#define MP_SIM_TEL_WU 0.8f
#define MP_SIM_NO_LINK 0xFFFFu   /* walk_a / walk_b: no route link */
#define MP_SIM_EXPLORER 254
#define MP_LEVEL_TURN (5.894f / 30.0f)   /* level.c */
#define MP_LEVEL_CLIMB_PITCH 0.7f        /* level.c */
#define MP_LEVEL_RAYS 4                  /* level.c */
#define MP_HOP_LIFT_TICKS 4              /* level.c */

static mp_nav_t nav;
static mp_nav_work_t work;
static mp_body_t body[MP_SIM_BODIES];
static mp_bot_t bot[MP_SIM_BODIES];
static mp_bot_self_t self[MP_SIM_BODIES];
static mp_bot_out_t out[MP_SIM_BODIES];
static mp_item_t item[MP_SIM_ITEMS];
static float start[MP_SIM_STARTS][4];
static float yaw[MP_SIM_BODIES];
static int jumpt[MP_SIM_BODIES];   /* ticks left of each body's jump air control */
static int hop[MP_SIM_BODIES], born[MP_SIM_BODIES], trace[MP_SIM_BODIES], persona[MP_SIM_BODIES], was_air[MP_SIM_BODIES], said_stuck[MP_SIM_BODIES];
static int16_t explore[MP_SIM_BODIES];
static uint16_t walk_a[MP_SIM_BODIES];   /* the route link each body walks: from node */
static uint16_t walk_b[MP_SIM_BODIES];   /* ... to node; MP_SIM_NO_LINK when it walks no link */
static uint32_t rng = 1;

static uint32_t next(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

static int los(void *user, const float a[3], const float b[3]) {   /* level.c ff_bot_los */
    (void)user;
    coll_trace_t t;
    memset(&t, 0, sizeof(t));
    t.fraction = 1.0f;
    coll_trace(a, b, 0.0f, &t);
    return t.fraction >= 0.999f;
}

static float turn(float from, float to, float step) {   /* level.c mp_level_turn */
    float d = to - from;
    while (d > 3.14159265f) d -= 6.28318531f;
    while (d < -3.14159265f) d += 6.28318531f;
    return from + shz_fmaxf(-step, shz_fminf(step, d));
}

static amove_body_t who(int i) {   /* level.c actor_who of a bot (mp_level_bot_spawn: MP_BOT_VARIANT_TAG, GP_MARINE) */
    amove_body_t w = { (uint32_t)(i + 1), 0u, GP_MARINE, 0, yaw[i], 0.0f };
    return w;
}

static int hop_room(int i, const mp_bot_out_t *o) {   /* level.c mp_level_hop_room */
    const float *p = body[i].pos;
    const float h = 0.7f, top[3] = { p[0], p[1], p[2] + h }, hi[3] = { p[0], p[1], p[2] + h + 0.6f };
    if (!los(NULL, top, hi)) return 0;
    float dx = o->move ? o->move_to[0] - p[0] : 0.0f, dy = o->move ? o->move_to[1] - p[1] : 0.0f;
    const float len = shz_vec2_magnitude(shz_vec2_init(dx, dy));
    if (len < 0.05f) return 1;
    dx /= len; dy /= len;
    for (int k = 1; k <= 2; k++) {
        const float from[3] = { p[0] + dx * (float)k, p[1] + dy * (float)k, p[2] + 0.5f }, to[3] = { from[0], from[1], p[2] - 0.25f };
        if (los(NULL, from, to)) return 0;
    }
    return 1;
}

static int jump(int i, const float delta[3]) {   /* level.c mp_level_bot_jump */
    const float *p = body[i].pos;
    if (amove_falling((unsigned)i) || (delta[0] == 0.0f && delta[1] == 0.0f))
        return 0;
    const float top[3] = { p[0], p[1], p[2] + 0.7f }, hi[3] = { p[0], p[1], p[2] + 1.4f };
    float v[3];
    if (!los(NULL, top, hi) || !amove_velocity((unsigned)i, v))
        return 0;
    const float dv[3] = { -v[0], -v[1], 2.1f - v[2] };
    amove_push((unsigned)i, dv);
    return 1;
}

/* level.c mp_level_bot_air_steer */
static void air_steer(int i, const float way[2], float step) {
    float v[3];
    if (!amove_velocity((unsigned)i, v) || v[2] > 0.0f)
        return;
    const float dv[3] = { way[0] * step * PM_TICKS - v[0], way[1] * step * PM_TICKS - v[1], 0.0f };
    amove_push((unsigned)i, dv);
}

static void row_sample(int i, int32_t tick) {
    const float *p = body[i].pos;
    int q[3];
    for (int k = 0; k < 3; k++) { const float v = p[k] * 16.0f; q[k] = (int)(v < 0.0f ? v - 0.5f : v + 0.5f) & 0xFFFF; }
    printf("ST %02x %04x %04x %04x %04x %d\n", i, (unsigned)tick, q[0], q[1], q[2], amove_falling((unsigned)i) ? 0 : 1);
}
static void row_event(int i, int32_t tick, char k) { if (trace[i]) printf("SE %02x %04x %c\n", i, (unsigned)tick, k); }

/* The route link a body walks: an SR row when it blocks on it, an SP row when it reaches the
 * link's end (mp_simwalk.py refused.tsv). The brain clears the route on the tick it blocks, so
 * the link is the one of the tick before. */
static void route_rows(int i, int32_t tick, const mp_bot_t *bt, int blocked) {
    const uint16_t a = walk_a[i];
    const uint16_t b = walk_b[i];
    if (blocked && a != MP_SIM_NO_LINK) {
        printf("SR %02x %04x link %u %u\n", i, (unsigned)tick, (unsigned)a, (unsigned)b);
    }
    uint16_t next_a = MP_SIM_NO_LINK;
    uint16_t next_b = MP_SIM_NO_LINK;
    if (bt->route_i > 0 && bt->route_i < bt->route_n) {
        next_a = bt->route[bt->route_i - 1];
        next_b = bt->route[bt->route_i];
    }
    if (a != MP_SIM_NO_LINK && next_a == b) {
        printf("SP %02x %04x link %u %u\n", i, (unsigned)tick, (unsigned)a, (unsigned)b);
    }
    walk_a[i] = next_a;
    walk_b[i] = next_b;
}

static void spawn(int i, int n_starts, int32_t tick) {
    const float *s = start[next() % (uint32_t)n_starts];
    memcpy(body[i].pos, s, 12);
    yaw[i] = s[3];
    body[i].alive = 1;
    hop[i] = 0;
    jumpt[i] = 0;
    born[i] = tick;
    was_air[i] = 0;
    explore[i] = MP_NAV_NONE;
    walk_a[i] = MP_SIM_NO_LINK;
    walk_b[i] = MP_SIM_NO_LINK;
    amove_reset((unsigned)i);
    row_event(i, tick, 'S');
}

static int load(const char *path, uint8_t **buf, long *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END); *size = ftell(f); fseek(f, 0, SEEK_SET);
    *buf = malloc((size_t)*size + 4);
    const int ok = *buf && fread(*buf, 1, (size_t)*size, f) == (size_t)*size;
    fclose(f);
    return ok ? 0 : -1;
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "personas")) {
        for (unsigned i = 0; i < MP_PERSONA_COUNT; i++) {
            const mp_bot_persona_t *p = mp_bot_persona_row(i);
            printf("PERSONA %u %u %u %u %u %u\n", i, p->aggression, p->roam_radius, p->walk_pct ? p->walk_pct : 100u, p->hop, p->camper);
        }
        return 0;
    }
    if (argc == 9 && !strcmp(argv[1], "line")) {   /* line <dcc> <dcm> ax ay az bx by: one body walks a -> b for 3 s at 2.25 wu/s, facing b; prints where it stood each 0.5 s */
        if (coll_load(argv[2]) || amove_load(argv[3]) || !amove_on()) { fprintf(stderr, "collision / mover did not load\n"); return 3; }
        float p[3] = { (float)atof(argv[4]), (float)atof(argv[5]), (float)atof(argv[6]) };
        const float b[2] = { (float)atof(argv[7]), (float)atof(argv[8]) };
        yaw[0] = shz_atan2f(b[1] - p[1], b[0] - p[0]);
        amove_reset(0);
        for (int t = 1; t <= 90; t++) {
            const float dx = b[0] - p[0], dy = b[1] - p[1], len = shz_vec2_magnitude(shz_vec2_init(dx, dy)), k = len > 0.05f ? shz_fminf(len, 2.25f * GP_STEP) / len : 0.0f;
            const float delta[3] = { dx * k, dy * k, 0.0f };
            const amove_body_t wh = who(0);
            const int blocked = amove_step(0, &wh, (uint32_t)t, p, delta);
            if (!(t % 15)) printf("LINE t %d at %.3f %.3f %.3f blocked %d falling %d\n", t, (double)p[0], (double)p[1], (double)p[2], blocked, amove_falling(0));
        }
        return 0;
    }
    if (argc != 6 || strcmp(argv[1], "walk")) { fprintf(stderr, "usage: mp_simwalk_probe personas | walk <dcc> <dcm> <mpnav.bin> <world file>\n"); return 2; }
    int32_t ticks = 0, life = 0, h2 = 0;
    int n = 0, ni = 0, ns = 0;
    uint8_t kit[2] = { WPN_RIFLE, WPN_PISTOL };   /* the spawn guns (mp_loadout.h mp_kit_of): the Halo CE kit unless a K row names the arena's */
    FILE *wf = fopen(argv[5], "r");
    if (!wf) { fprintf(stderr, "no world file %s\n", argv[5]); return 2; }
    char line[256];
    while (fgets(line, sizeof line, wf)) {
        float v[6];
        unsigned a, b, c;
        if (line[0] == 'T' && sscanf(line + 1, "%d %d %u", &ticks, &life, &a) == 3) rng = a ? a : 1;
        else if (line[0] == 'H' && sscanf(line + 1, "%d", &h2) == 1) {}
        else if (line[0] == 'K' && sscanf(line + 1, "%u %u", &a, &b) == 2) { kit[0] = (uint8_t)a; kit[1] = (uint8_t)b; }
        else if (line[0] == 'S' && ns < MP_SIM_STARTS && sscanf(line + 1, "%f %f %f %f", &v[0], &v[1], &v[2], &v[3]) == 4) memcpy(start[ns++], v, 16);
        else if (line[0] == 'I' && ni < MP_SIM_ITEMS && sscanf(line + 1, "%f %f %f %u %u %u", &v[0], &v[1], &v[2], &a, &b, &c) == 6) {
            mp_item_t *it = &item[ni++];
            memcpy(it->pos, v, 12); it->kind = (uint8_t)a; it->wpn = (uint8_t)b; it->value = (uint8_t)c; it->present = 1;
        } else if (line[0] == 'B' && n < MP_SIM_BODIES && sscanf(line + 1, "%u %u %u", &a, &b, &c) == 3) { persona[n] = (int)a; trace[n] = c != 0; bot[n].skill = (uint8_t)b; n++; }
    }
    fclose(wf);
    if (!n || !ns || ticks <= 0 || life <= 0) { fprintf(stderr, "world file: bodies %d starts %d ticks %d life %d\n", n, ns, ticks, life); return 2; }
    if (coll_load(argv[2]) || amove_load(argv[3]) || !amove_on()) { fprintf(stderr, "collision / mover did not load\n"); return 3; }
    amove_set_fall_limit(h2 ? FALL_H2_NO_LIMIT : AMOVE_MAX_FALL_VELOCITY);   /* level.c */
    uint8_t *nb;
    long nl;
    if (load(argv[4], &nb, &nl) || mp_nav_parse(nb, (uint32_t)nl, &nav)) { fprintf(stderr, "nav did not parse\n"); return 3; }
    bipmove_player_info_t pi;
    bipmove_kind_t pk;
    float speed = 0.0f, side = 0.0f, accel = 0.0f;
    if (amove_player_tags(&pi, &pk)) pm_desired(&pi, 1.0f, 0.0f, 0.0f, &speed, &side, &accel);
    if (!(speed > 0.0f)) speed = 1.6f;   /* level.c: no tag numbers, level_view's walk speed */
    const amove_body_t w0 = who(0);
    printf("PLAYTRACE SIM v1 bodies %d ticks %d life %d seed %u h2 %d radius %.3f speed %.3f\n", n, (int)ticks, (int)life, (unsigned)rng, h2, (double)amove_radius(&w0), (double)speed);
    for (int i = 0; i < n; i++) {
        const int skill = bot[i].skill;
        mp_bot_init(&bot[i], i, skill, next());
        bot[i].persona = persona[i] < MP_PERSONA_COUNT ? (uint8_t)persona[i] : MP_PERSONA_NONE;
        self[i].facing[0] = 1.0f; self[i].health = self[i].shield = 1.0f; self[i].range = 30.0f; self[i].fight = 12.0f;
        self[i].gun[0] = kit[0]; self[i].gun[1] = kit[1] < WPN_TYPES && kit[1] != kit[0] ? kit[1] : MP_PREF_NONE;   /* a bot spawns with the match's kit (level.c) */
        body[i].team = (int8_t)i; body[i].camo = 1;   /* no fights: nobody is seen (mp_bot_sees), the radar is off below */
        spawn(i, ns, 0);
    }
    unsigned stuck = 0, falls = 0, hops = 0, jumps = 0, tels = 0;
    const int verbose = getenv("SIMWALK_VERBOSE") != NULL;   /* SB rows: why each block happened (mp_simwalk.py reads none of them) */
    for (int32_t tick = 1; tick <= ticks; tick++) {
        mp_bot_world_t w;
        memset(&w, 0, sizeof w);
        w.body = body; w.count = n; w.item = item; w.item_count = ni; w.nav = &nav;
        w.los = los; w.tick = tick; w.stuck_watch = 1; w.kit[0] = kit[0]; w.kit[1] = kit[1];
        for (int i = 0; i < n; i++) {
            if (body[i].alive && tick - born[i] >= life) { body[i].alive = 0; row_event(i, tick, 'D'); }
            else if (!body[i].alive) spawn(i, ns, tick);
            memcpy(self[i].facing, (const float[3]){ shz_cosf(yaw[i]), shz_sinf(yaw[i]), 0.0f }, 12);
        }
        mp_bots_think(bot, n, &w, self, MP_LEVEL_RAYS, out);
        for (int i = 0; i < n; i++) {
            if (persona[i] != MP_SIM_EXPLORER || !body[i].alive) continue;
            if (explore[i] == MP_NAV_NONE || bot[i].plan_failed || shz_vec2_distance(shz_vec2_init(body[i].pos[0], body[i].pos[1]),
                    shz_vec2_init(nav.nodes[explore[i]].pos[0], nav.nodes[explore[i]].pos[1])) < 0.6f) explore[i] = (int16_t)(next() % nav.node_count);
            mp_bot_go(&bot[i], &w, nav.nodes[explore[i]].pos, &out[i]);
            mp_bot_climb(&bot[i], &w, &out[i]);
            mp_bot_step_jump(&bot[i], &w, &out[i]);
        }
        mp_bots_plan_one(bot, n, &w, &work, 1);
        for (int i = 0; i < n; i++) {
            if (!body[i].alive) continue;
            const mp_bot_out_t *o = &out[i];
            float *p = body[i].pos;
            if (o->move) yaw[i] = turn(yaw[i], shz_atan2f(o->move_to[1] - p[1], o->move_to[0] - p[0]), MP_LEVEL_TURN);
            float delta[3] = { 0.0f, 0.0f, 0.0f };
            const float step = speed * (float)mp_bot_speed_pct(&bot[i]) * 0.01f * GP_STEP;
            if (o->move) {
                const float dx = o->move_to[0] - p[0], dy = o->move_to[1] - p[1], len = shz_vec2_magnitude(shz_vec2_init(dx, dy));
                if (len > 0.05f) { const float k = shz_fminf(len, step) / len; delta[0] = dx * k; delta[1] = dy * k; }
            }
            const float was[3] = { p[0], p[1], p[2] };
            amove_body_t wh = who(i);
            wh.pitch = (float)o->climb * MP_LEVEL_CLIMB_PITCH;
            amove_step((unsigned)i, &wh, (uint32_t)tick, p, delta);   /* a still body too: level.c's settle pass gives it the same tick of gravity */
            for (int k = 0; k < 3; k++) body[i].vel[k] = (p[k] - was[k]) * 30.0f;
            if (o->hop && !hop[i] && !o->crouch && !amove_falling((unsigned)i) && hop_room(i, o)) { hop[i] = MP_HOP_LIFT_TICKS; hops++; row_event(i, tick, 'J'); }
            if (jumpt[i] && amove_falling((unsigned)i)) {
                air_steer(i, bot[i].unstick_dir, step);
                jumpt[i]--;
            } else {
                jumpt[i] = 0;
            }
            if (o->jump && !hop[i] && !jumpt[i] && jump(i, delta)) {
                jumpt[i] = 30;
                jumps++;
                row_event(i, tick, 'J');
            }
            if (hop[i]) {
                static const float lift[MP_HOP_LIFT_TICKS] = { 0.24f, 0.14f, 0.08f, 0.04f };
                p[2] += lift[MP_HOP_LIFT_TICKS - hop[i]];
                hop[i]--;
                amove_moved((unsigned)i, p);
            }
            const int air = amove_falling((unsigned)i);
            if (was_air[i] && !air) row_event(i, tick, 'L');
            was_air[i] = air;
            if (amove_fell((unsigned)i)) { falls++; row_event(i, tick, 'F'); body[i].alive = 0; continue; }
            const mp_bot_t *bt = &bot[i];
            if (bt->route_i < bt->route_n && bt->route_i > 0) {   /* a TELEPORT link of the route: the body goes to its end */
                const unsigned a = bt->route[bt->route_i - 1], b = bt->route[bt->route_i];
                for (unsigned l = nav.nodes[a].first; l < (unsigned)nav.nodes[a].first + nav.nodes[a].count; l++)
                    if (nav.links[l].to == b && nav.links[l].kind == MP_LINK_TELEPORT &&
                            shz_vec2_distance(shz_vec2_init(p[0], p[1]), shz_vec2_init(nav.nodes[a].pos[0], nav.nodes[a].pos[1])) < MP_SIM_TEL_WU) {
                        memcpy(p, nav.nodes[b].pos, 12); amove_reset((unsigned)i); tels++; row_event(i, tick, 'T'); break;
                    }
            }
            if (bt->stuck_walk == MP_BOT_PUSH_TICKS / 2 && o->move)   /* halfway to a BLOCKED: where it stands and what it walks at (mp_simwalk.py blocked.tsv) */
                printf("SW %02x %04x at %.2f %.2f %.2f state %u goal item %d node %d route %u/%u to %.2f %.2f %.2f (%.2f wu) moved %.3f\n", i, (unsigned)tick, (double)p[0], (double)p[1], (double)p[2],
                       (unsigned)bt->state, (int)bt->goal_item, (int)bt->goal_node, (unsigned)bt->route_i, (unsigned)bt->route_n, (double)o->move_to[0], (double)o->move_to[1], (double)o->move_to[2],
                       (double)shz_vec2_distance(shz_vec2_init(o->move_to[0], o->move_to[1]), shz_vec2_init(p[0], p[1])), (double)shz_vec2_distance(shz_vec2_init(p[0], p[1]), shz_vec2_init(was[0], was[1])));
            if (bt->stuck_why == MP_STUCK_BLOCKED && !said_stuck[i]) {
                stuck++; row_event(i, tick, 'B');
                if (verbose) printf("SB %02x %04x at %.2f %.2f %.2f state %u persona %u stuck_n %u move %u to %.2f %.2f %.2f (%.2f wu) route %u/%u unstick %u\n", i, (unsigned)tick,
                                    (double)p[0], (double)p[1], (double)p[2], (unsigned)bt->state, (unsigned)bt->persona, (unsigned)bt->stuck_n, (unsigned)o->move,
                                    (double)o->move_to[0], (double)o->move_to[1], (double)o->move_to[2],
                                    (double)shz_vec2_distance(shz_vec2_init(o->move_to[0], o->move_to[1]), shz_vec2_init(p[0], p[1])), (unsigned)bt->route_i, (unsigned)bt->route_n, (unsigned)bt->unstick_kind);
            }
            route_rows(i, tick, bt, bt->stuck_why == MP_STUCK_BLOCKED && !said_stuck[i]);
            said_stuck[i] = bt->stuck_why == MP_STUCK_BLOCKED;
            if (trace[i] && !(tick % MP_SIM_SAMPLE)) row_sample(i, tick);
        }
    }
    printf("SIM END stuck %u falls %u hops %u teleports %u jumps %u\n",
           stuck, falls, hops, tels, jumps);
    return 0;
}

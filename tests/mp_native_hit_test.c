/* Real gameplay/weapon/collision path. All definitions and geometry synthetic.
 * The shared damage fixture also checks the existing campaign and DN behavior. */
#define main damage_fixture_main
#include "mp_damage_test.c"
#undef main

#if DCE_MULTIPLAYER && defined(NATIVE_HOOK_BOUND)
static int disposition, observations, credited, observe;
static gameplay_native_hit_t seen[3];
static float points[3][3], normals[3][3], directions[3][3], muzzles[3][3];
static void credit(void *user, int victim, int attacker, float amount) {
    (void)user; (void)victim; (void)attacker; (void)amount; credited++;
}
int gameplay_native_hitscan_hit(const gameplay_t *game, const gameplay_native_hit_t *hit,
                                 const gameplay_world_t *w) {
    CHECK(game == &g && w);
    if (!observe) return GP_HIT_NOT_NATIVE;
    CHECK(observations < 3);
    CHECK(hit->node == -1 && hit->region == -1 && hit->material == -1);
    CHECK(hit->projectile_index == 0 && hit->projectile_tag == 200);
    CHECK(hit->scale >= 0 && hit->scale <= 1 && hit->distance >= 0);
    const int n = observations++;
    seen[n] = *hit; /* copy borrowed vectors now, never dereference after return */
    memcpy(points[n], hit->point, 12); memcpy(normals[n], hit->normal, 12);
    memcpy(directions[n], hit->direction, 12); memcpy(muzzles[n], hit->muzzle, 12);
    seen[n].point = points[n]; seen[n].normal = normals[n];
    seen[n].direction = directions[n]; seen[n].muzzle = muzzles[n];
    return disposition;
}
static void begin(int online, int result) {
    setup(online, 1, GP_AI_REMOTE_HUMAN, 10);
    observe = 1; disposition = result; observations = credited = 0;
    match.damage = credit;
    g.actors[slot].id = 0xabcd1234u;
    g.actors[slot].target = GP_TARGET_NONE;
    g.actors[slot].last_seen = 0;
}
static void body_authority(void) {
    begin(1, GP_HIT_NOT_NATIVE);
    shot(1);
    CHECK(observations == 1 && credited == 1 && g.actors[slot].health == 90);
    CHECK(seen[0].target_kind == GP_NATIVE_HIT_BODY && seen[0].target == slot);
    CHECK(seen[0].owner == -1 && seen[0].owner_actor_id == GP_INVALID_ID);
    CHECK(seen[0].target_actor_id == 0xabcd1234u);
    CHECK(seen[0].direction[0] > .999f && seen[0].direction[1] == 0);
    CHECK(seen[0].point[0] > 2 && seen[0].point[0] < 3);
    CHECK(seen[0].muzzle[0] == 0 && seen[0].point[2] == .25f);
    CHECK(seen[0].normal[0] < 0 && magnitude(seen[0].normal) > .999f);
    release();
    for (int mode = 1; mode <= 3; mode++) {
        /* Unknown nonzero outcome also must never grant local authority. */
        begin(1, mode == 3 ? -99 : mode);
        const uint32_t rng = g.rng;
        shot(1);
        CHECK(observations == 1 && !credited && !stun_events);
        CHECK(g.actors[slot].health == 100 && g.actors[slot].shield == 0);
        CHECK(g.actors[slot].target == GP_TARGET_NONE && g.actors[slot].last_seen == 0);
        CHECK(magnitude(g.knock_actor[slot]) == 0 && g.rng == rng);
        CHECK(g.events & GP_EVENT_BODY_IMPACT);
        CHECK(!(g.events & GP_EVENT_ACTOR_DEAD));
        release();
    }
    begin(0, GP_HIT_NATIVE_REPORTED); shot(1);
    CHECK(!observations && g.actors[slot].health == 90); release();
    begin(1, GP_HIT_NATIVE_DROPPED);
    const float second[3] = {5, 0, 0};
    int other = gameplay_spawn(&g, 0xdef05678u, 0, 0, GP_MARINE, GP_HUMAN, second, 0);
    CHECK(other >= 0);
    g.actors[other].faction = GP_MP_FACTION0;
    g.actors[other].health = g.actors[other].max_body = 100;
    g.actors[other].shield = g.actors[other].max_shield = 0;
    wpn_response_t response = { .default_action = WPN_RESP_OVERPENETRATE,
        .default_sound = WPN_NONE, .potential_sound = WPN_NONE, .detonation_sound = WPN_NONE };
    gameplay_set_projectile_defs(table.projectiles, 1, &response, 1);
    gameplay_shot_t result;
    const float origin[3] = {0,0,.25f}, direction[3] = {2,0,0};
    CHECK(gameplay_hitscan_def(&g, 0, origin, direction, -1, &world, &result) == slot);
    CHECK(result.bodies == 2 && observations == 2 && !credited);
    CHECK(seen[1].target == other && seen[1].target_actor_id == 0xdef05678u);
    CHECK(seen[1].distance > seen[0].distance && seen[1].point[0] > seen[0].point[0]);
    CHECK(g.actors[slot].health == 100 && g.actors[other].health == 100);
    release();
    /* Non-local shooter identity is also lossless; backend owns local eligibility. */
    setup(1, 0, 0, 10); disposition = GP_HIT_NATIVE_DROPPED; observations = 0;
    g.actors[slot].id = 0xbeefcafeu; shot(0);
    CHECK(observations == 1 && seen[0].owner == slot && seen[0].owner_actor_id == 0xbeefcafeu);
    CHECK(seen[0].target == -1 && seen[0].target_actor_id == GP_INVALID_ID);
    CHECK(g.player.health == 100); release();
}
static float wall(void *user, const float from[3], const float to[3], float radius) {
    (void)user; (void)radius;
    if (to[0] > from[0] && from[0] < 1 && to[0] > 1) return (1 - from[0]) / (to[0] - from[0]);
    return 1;
}
static void no_invented_hits(void) {
    begin(1, GP_HIT_NATIVE_REPORTED);
    const float origin[3] = {0,0,.25f}, direction[3] = {1,0,0}, miss[3] = {0,1,0};
    gameplay_world_t blocked = world; blocked.trace = wall;
    gameplay_shot_t result;
    CHECK(gameplay_hitscan_def(&g, 0, origin, direction, -1, &blocked, &result) == -1);
    CHECK(!observations && result.hit_world && !result.bodies);
    CHECK(gameplay_hitscan_def(&g, 0, origin, miss, -1, &world, &result) == -1);
    CHECK(!observations && !result.bodies);
    CHECK(gameplay_hitscan_def(&g, 99, origin, direction, -1, &world, &result) == -1);
    CHECK(!observations);
    /* The bit-pattern check must work under -ffast-math too. */
    float invalid[3] = {0,0,0}; uint32_t nan_bits = 0x7fc00000u;
    memcpy(invalid, &nan_bits, 4);
    CHECK(gameplay_hitscan_def(&g, 0, origin, invalid, -1, &world, &result) == -1);
    CHECK(!observations);
    table.projectiles[0].impact_hi = 0;
    gameplay_hitscan_def(&g, 0, origin, direction, -1, &world, &result);
    CHECK(!observations && result.bodies == 1 && g.actors[slot].health == 100);
    release();
    begin(1, GP_HIT_NATIVE_REPORTED);
    table.projectiles[0].v0 = 2; table.projectiles[0].vf = 1;
    table.projectiles[0].dmg_dist_lo = 1; table.projectiles[0].dmg_dist_hi = 5;
    shot(1); CHECK(observations == 1);
    CHECK(fabsf(seen[0].scale - (1 - (seen[0].distance - 1) / 4)) < .00001f);
    release();
}
static int hull_calls;
static int hull_ray(void *user, const float from[3], const float dir[3], float max,
                    float radius, int skip, float *distance, float normal[3]) {
    (void)user; (void)radius; (void)skip;
    if (dir[0] <= 0 || from[0] >= 2) return -1;
    float d = (2-from[0])/dir[0]; if (d >= max) return -1;
    *distance = d; normal[0] = -1; normal[1] = normal[2] = 0; return 0;
}
static int hull_info(void *user, int id, gameplay_vehicle_info_t *out) {
    (void)user; CHECK(id == 0);
    *out = (gameplay_vehicle_info_t){.max_body = 100, .body_mult = 1,
        .material = 0, .faction = GP_MP_FACTION0, .driver = -1}; return 1;
}
static int hull_damage(void *user, int id, float fraction) {
    (void)user; CHECK(id == 0 && fraction > 0); hull_calls++; return 0;
}
static void hull_authority(void) {
    const gameplay_vehicle_ops_t ops = {.ray = hull_ray, .info = hull_info, .damage = hull_damage, .count = 1};
    const float origin[3] = {0,0,.25f}, direction[3] = {1,0,0};
    for (int mode = GP_HIT_NOT_NATIVE; mode <= GP_HIT_NATIVE_DROPPED; mode++) {
        begin(1, mode); hull_calls = 0; gameplay_set_vehicle_ops(&ops);
        gameplay_shot_t result;
        gameplay_hitscan_def(&g, 0, origin, direction, -1, &world, &result);
        CHECK(observations == 1 && hull_calls == (mode == GP_HIT_NOT_NATIVE));
        CHECK(seen[0].target_kind == GP_NATIVE_HIT_VEHICLE && seen[0].target == 0);
        CHECK(seen[0].target_actor_id == GP_INVALID_ID && seen[0].body_part == GP_PART_UNKNOWN);
        CHECK(result.hit_world && !result.bodies && result.point[0] == 2);
        CHECK(g.actors[slot].health == 100);
        gameplay_set_vehicle_ops(NULL); release();
    }
}
#endif
int main(void) {
    int result = damage_fixture_main();
#if DCE_MULTIPLAYER && defined(NATIVE_HOOK_BOUND)
    body_authority(); no_invented_hits(); hull_authority();
    printf("PASS native collision seam; transient observation %u B\n", (unsigned)sizeof(gameplay_native_hit_t));
#endif
    return result;
}

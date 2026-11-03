/* Host test for the 9c P3 part of src/vehicle.c: ai_vehicle_enterable_* slots, ai_vehicle_encounter's fake encounter rows, the migrated riders, and the impromptu entry
 * (OpenCE ai/actions.c :3787 actor_action_handle_vehicle_entry, ai/action_vehicle.c :942 action_vehicle_setup_impromptu, :643 find_impromptu_seat, :261 evaluate_seat, :775 perform).
 *   vehicle_impromptu_test <vehicles.bin>   (tests/test_vehicle.py passes the Warthog fixture; nothing here needs a built map)
 * vehicle.c is included, not linked, as tests/vehicle_test.c does. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static vehicle_defs_t defs;
static vehicles_t vs;
static int placements[64], placement_count;

/* a flat floor at z = 0 */
static int w_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx;
    const float s0 = a[2] - radius, s1 = b[2] - radius;
    if (s0 < 0.0f || s1 >= 0.0f) { out->fraction = 1.0f; return 0; }
    out->fraction = s0 / (s0 - s1);
    out->normal[0] = out->normal[1] = 0.0f; out->normal[2] = 1.0f; out->material = VEHICLE_MATERIAL_NONE;
    return 1;
}
static const vehicle_world_t world = { w_trace, NULL };
static vehicle_marker_t markers[16 * VEHICLE_MAX_SEATS];

static int spawn_at(int n, float x, float y) {
    float pos[3] = { x, y, 0.0f }, rot[3] = { 0, 0, 0 };
    int vi = vehicle_create(&vs, &defs, &world, placements[n], pos, rot, 0);
    CHECK(vi >= 0, "vehicle_create %d", vi);
    if (vi >= 0) { memset(vs.v[vi].vel, 0, 12); vs.v[vi].up[0] = vs.v[vi].up[1] = 0.0f; vs.v[vi].up[2] = 1.0f; }
    return vi;
}
static int seat_named(const char *label) {
    const dcvh_type_t *t = &defs.types[0];
    for (unsigned s = 0; s < t->seat_count; s++) if (campaign_label_hash(defs.seats[t->first_seat + s].label) == campaign_label_hash(label)) return (int)s;
    return -1;
}
static void set_kinds(int seat, unsigned kinds) { ((dcvh_seat_t *)&defs.seats[defs.types[0].first_seat + (unsigned)seat])->ai_kinds = (uint16_t)kinds; }
static vehicle_ai_actor_t actor(unsigned spawn, unsigned kind, unsigned faction, float x, float y) {
    vehicle_ai_actor_t a;
    memset(&a, 0, sizeof(a));
    a.spawn = (uint16_t)spawn; a.kind = (uint8_t)kind; a.faction = (uint8_t)faction; a.pos[0] = x; a.pos[1] = y;
    return a;
}

static void test_slots(void) {
    vehicles_init(&vs);
    CHECK(vs.ai.enterable_count == 0 && !vehicle_enterable_find(&vs, 3), "a newly placed vehicle has no slot (ai_script.c :1765: not enterable)");
    vehicle_enterable_kind(&vs, 3, 2);
    const vehicle_enterable_t *e = vehicle_enterable_find(&vs, 3);
    CHECK(e && e->radius == 8.0f && e->kinds == 1u << 2 && e->factions == 0 && e->count == 0 && vs.ai.enterable_count == 1, "the first op makes the slot: radius 8 and the type bit");
    vehicle_enterable_kind(&vs, 3, 4); vehicle_enterable_kind(&vs, 3, -1);
    CHECK(e->kinds == ((1u << 2) | (1u << 4) | VEHICLE_ENTERABLE_NONE_KIND), "type bits accumulate; a type with no port kind sets the mask and matches nobody");
    vehicle_enterable_distance(&vs, 3, 7.0f);
    vehicle_enterable_faction(&vs, 3, 2); vehicle_enterable_faction(&vs, 3, -1);
    CHECK(e->radius == 7.0f && e->factions == ((1u << 2) | VEHICLE_ENTERABLE_NONE_FACTION) && vs.ai.enterable_count == 1, "distance replaces the radius, team bits accumulate, one slot");
    for (int k = 0; k < 8; k++) vehicle_enterable_actors(&vs, 3, (uint32_t)k);
    vehicle_enterable_actors(&vs, 3, 0xffffffffu);
    CHECK(e->count == VEHICLE_ENTERABLE_ACTORS && e->ai[5] == 5u, "six ai indices, the seventh and eighth are refused, NONE is ignored");
    vehicle_enterable_distance(&vs, 5, 9.0f); vehicle_enterable_distance(&vs, 6, 10.0f);
    vehicle_enterable_disable(&vs, 3);
    CHECK(vs.ai.enterable_count == 2 && vs.ai.enterable[0].placement1 == 7 && vs.ai.enterable[0].radius == 10.0f && vs.ai.enterable[1].placement1 == 6 && !vehicle_enterable_find(&vs, 3),
          "disable: the last slot takes the freed one's place (:1910-1915)");
    vehicle_enterable_disable(&vs, 3);
    CHECK(vs.ai.enterable_count == 2, "disabling a vehicle without a slot does nothing");
    for (int p = 10; p < 10 + VEHICLE_ENTERABLE_MAX; p++) vehicle_enterable_distance(&vs, p, 1.0f);
    CHECK(vs.ai.enterable_count == VEHICLE_ENTERABLE_MAX && !vehicle_enterable_find(&vs, 10 + VEHICLE_ENTERABLE_MAX - 2), "past the cap a new slot is refused");
    vehicle_enterable_distance(&vs, -1, 3.0f);
    CHECK(vs.ai.enterable_count == VEHICLE_ENTERABLE_MAX, "NONE is ignored");

    /* fake encounters */
    vehicles_init(&vs);
    unsigned fe = 0, fq = 0;
    CHECK(!vehicle_fake_get(&vs, 4, &fe, &fq) && vehicle_fake_set(&vs, 4, 12, 3) == -1, "no fake encounter, then one: the previous is NONE");
    CHECK(vehicle_fake_get(&vs, 4, &fe, &fq) && fe == 12 && fq == 3, "the placement's fake encounter and squad");
    CHECK(vehicle_fake_set(&vs, 4, 13, 0) == 12 && vehicle_fake_get(&vs, 4, &fe, &fq) && fe == 13 && fq == 0, "a new one replaces it and returns the previous");
    CHECK(vehicle_fake_set(&vs, 4, -1, -1) == 13 && !vehicle_fake_get(&vs, 4, NULL, NULL), "an invalid reference clears it (:3168)");
    for (int p = 0; p < VEHICLE_FAKE_MAX + 2; p++) vehicle_fake_set(&vs, 100 + p, p, 0);
    CHECK(vs.ai.fake_refused == 2 && !vehicle_fake_get(&vs, 100 + VEHICLE_FAKE_MAX, NULL, NULL), "past the cap a call does nothing and is counted");

    /* migrated riders: stored once */
    CHECK(vehicle_migrated_store(&vs, 7, 2, 1) && vehicle_migrated_store(&vs, 7, 9, 9), "store, then a second store of the same unit");
    CHECK(vehicle_migrated_get(&vs, 7, &fe, &fq) && fe == 2 && fq == 1, "the first encounter stays stored (actors.c :1678 !stored_prevehicle_encounter)");
    vehicle_migrated_clear(&vs, 7);
    CHECK(!vehicle_migrated_get(&vs, 7, NULL, NULL), "cleared on the exit");

    vehicle_ai_certain_tick(&vs, 3, 1); vehicle_ai_certain_tick(&vs, 3, 1);
    CHECK(vehicle_ai_certain(&vs, 3) == 2, "the certain combat timer counts engaged ticks");
    vehicle_ai_certain_tick(&vs, 3, 0);
    CHECK(vehicle_ai_certain(&vs, 3) == 0 && vehicle_ai_certain(&vs, 99) == 0, "and restarts when the actor is not engaged");
}

static int ignore_vi = -1;
static int ignored(const vehicles_t *v, unsigned spawn, int vi) { (void)v; (void)spawn; return vi == ignore_vi; }

static void test_pick(void) {
    vehicles_init(&vs);
    const int a = spawn_at(0, 0.0f, 0.0f), b = spawn_at(1, 6.0f, 0.0f);
    vehicle_ai_actor_t m = actor(20, 1 /* marine */, 1 /* human */, 4.0f, 0.0f);
    float att = 0, cont = 0;
    CHECK(vehicle_impromptu_pick(&vs, &m, NULL, &att, &cont) == -1, "no enterable slot: nothing");
    vehicle_enterable_distance(&vs, vs.v[a].placement, 8.0f);
    vehicle_enterable_distance(&vs, vs.v[b].placement, 8.0f);
    const float dz_a = vs.v[a].com[2];
    const int got = vehicle_impromptu_pick(&vs, &m, NULL, &att, &cont);
    CHECK(got == b && att == 11.0f && cont == 14.0f, "the nearer of two enterable vehicles, attempt radius + 3, continue radius + 6 (:3971-3972): %d", got);
    m.pos[0] = 30.0f;
    CHECK(vehicle_impromptu_pick(&vs, &m, NULL, NULL, NULL) == -1, "outside every radius: nothing");
    m.pos[0] = 0.5f; m.pos[2] = dz_a;
    ignore_vi = a;
    CHECK(vehicle_impromptu_pick(&vs, &m, ignored, NULL, NULL) == b, "an ignored vehicle (the 180 tick window after an exit) is skipped");
    ignore_vi = -1;
    vehicle_enterable_kind(&vs, vs.v[a].placement, 2);   /* grunts only */
    CHECK(vehicle_impromptu_pick(&vs, &m, NULL, NULL, NULL) == b, "a type mask without the marine: the farther vehicle");
    vehicle_ai_actor_t g = actor(21, 2, 2, 0.5f, 0.0f);
    g.pos[2] = dz_a;
    CHECK(vehicle_impromptu_pick(&vs, &g, NULL, NULL, NULL) == a, "the grunt matches it");
    vehicle_enterable_faction(&vs, vs.v[b].placement, 1);   /* humans only */
    g.pos[0] = 6.0f;
    CHECK(vehicle_impromptu_pick(&vs, &g, NULL, NULL, NULL) == a, "a team mask without the covenant: the grunt takes the farther one");
    /* ai indices: encounter 5, then squad 2 of encounter 6 (campaign.h encoding) */
    vehicles_init(&vs);
    const int c = spawn_at(0, 0.0f, 0.0f);
    vehicle_enterable_actors(&vs, vs.v[c].placement, 5u);
    vehicle_enterable_actors(&vs, vs.v[c].placement, 0x80020006u);
    vehicle_ai_actor_t u = actor(30, 4, 2, 1.0f, 0.0f);
    u.encounter = 5;
    CHECK(vehicle_impromptu_pick(&vs, &u, NULL, NULL, NULL) == c, "an actor of encounter 5");
    u.encounter = 6; u.squad = 1;
    CHECK(vehicle_impromptu_pick(&vs, &u, NULL, NULL, NULL) == -1, "encounter 6 squad 1: no index matches");
    u.squad = 2;
    CHECK(vehicle_impromptu_pick(&vs, &u, NULL, NULL, NULL) == c, "encounter 6 squad 2 matches the squad index");
    vehicle_destroy(&vs, c);
    CHECK(vehicle_impromptu_pick(&vs, &u, NULL, NULL, NULL) == -1 && vs.ai.enterable_count == 1, "the vehicle is gone: its slot stays and is skipped (vehicle_try_and_get)");
}

static int tb_state[64];
static float tb_pos[64][3];
static int tb_floor_ok = 1, tb_done_seated = -1, tb_done_spawn = -1;
static int tb_actor(void *user, unsigned spawn, float pos[3]) { (void)user; memcpy(pos, tb_pos[spawn], 12); return tb_state[spawn]; }
static int tb_floor(void *user, const float p[3], float out[3]) { (void)user; if (!tb_floor_ok) return 0; out[0] = p[0]; out[1] = p[1]; out[2] = 0.0f; return 1; }
static void tb_done(void *user, unsigned spawn, int seated) { (void)user; tb_done_spawn = (int)spawn; tb_done_seated = seated; }
static const vehicle_board_ops_t tb_ops = { tb_actor, tb_floor, tb_done };
static int slot_of_14(void *user, unsigned spawn) { (void)user; return spawn == 14 ? 4 : -1; }

static void test_seat_and_walk(void) {
    const int driver = seat_named("w-driver"), passenger = seat_named("w-passenger"), gunner = seat_named("w-gunner");
    CHECK(driver >= 0 && passenger >= 0 && gunner >= 0, "the fixture has the Warthog's three seats");
    vehicles_init(&vs);
    const int v0 = spawn_at(0, 0.0f, 0.0f);
    vehicle_t *v = &vs.v[v0];
    defs.seat_markers = markers;
    memset(markers, 0, sizeof(markers));
    markers[driver].ok = markers[passenger].ok = markers[gunner].ok = 1;
    markers[driver].pos[1] = 0.0f; markers[passenger].pos[1] = 1.0f; markers[gunner].pos[1] = 2.0f;   /* driver, passenger, gunner one wu apart along the model's left axis */
    const unsigned marine = 1u << 1;
    set_kinds(driver, marine); set_kinds(passenger, marine); set_kinds(gunner, marine);
    float w[3][3];
    for (int k = 0; k < 3; k++) vehicle_model_to_world(&defs, v, markers[k].pos, w[k]);   /* indexed by seat (the fixture's seats are 0..2) */
    vehicle_ai_actor_t m = actor(10, 1, 1, w[passenger][0], w[passenger][1]);   /* on the passenger seat's marker */
    m.pos[2] = v->com[2];
    /* weights: passenger 10 / 1 = 10; gunner 10 / (1 + 1) + 3.5 = 8.5; driver 10 / 2 = 5 */
    int s = vehicle_impromptu_seat(&vs, &defs, v0, &m, 14.0f);
    CHECK(s == passenger, "the nearest seat outweighs the gunner bonus at 1 wu: %d", s);
    m.pos[0] = 0.5f * (w[passenger][0] + w[gunner][0]); m.pos[1] = 0.5f * (w[passenger][1] + w[gunner][1]);   /* passenger 10 / 1.5 = 6.67; gunner 6.67 + 3.5 */
    s = vehicle_impromptu_seat(&vs, &defs, v0, &m, 14.0f);
    CHECK(s == gunner, "at equal distance the gunner seat wins by 3.5 (:393-404): %d", s);
    m.prefers_passenger = 1;
    s = vehicle_impromptu_seat(&vs, &defs, v0, &m, 14.0f);
    CHECK(s == passenger, "a variant that prefers passenger seats gets the 3.5 on the non-gunner seats: %d", s);
    m.prefers_passenger = 0;
    set_kinds(gunner, 1u << 4);   /* only elites have the gunner seat's animation */
    CHECK(vehicle_impromptu_seat(&vs, &defs, v0, &m, 14.0f) == -1, "the best seat has no enter animation for a marine: no second choice (:986)");
    set_kinds(gunner, marine);
    v->vel[0] = 0.02f;
    CHECK(vehicle_impromptu_seat(&vs, &defs, v0, &m, 14.0f) == -1, "a moving vehicle (|v|^2 > 1/3600) is not boarded impromptu");
    v->vel[0] = 0.0f; v->up[2] = 0.4f;
    CHECK(vehicle_impromptu_seat(&vs, &defs, v0, &m, 14.0f) == -1, "a vehicle on its side is not boarded");
    v->up[2] = 1.0f;
    v->flags |= VEH_F_DEAD;
    CHECK(vehicle_impromptu_seat(&vs, &defs, v0, &m, 14.0f) == -1, "a dead vehicle is not boarded");
    v->flags &= ~VEH_F_DEAD;
    CHECK(vehicle_impromptu_seat(&vs, &defs, v0, &m, 0.5f) == -1, "beyond the continue distance: no");

    /* the walk: an impromptu row with the attempt distance; another unit's seat is no candidate */
    CHECK(vehicle_board_impromptu(&vs, &defs, v0, gunner, 10, 11.0f) >= 0, "unit 10 walks to the gunner seat");
    const int r = vehicle_board_find(&vs, 10);
    CHECK(r >= 0 && vs.board[r].impromptu == 1 && vs.board[r].attempt_q == 88, "the row is impromptu with attempt 11 wu (88 eighths)");
    CHECK(vehicle_board_impromptu(&vs, &defs, v0, gunner, 11, 11.0f) == -1, "one walker per seat");
    {   /* action_vehicle.c:326-360: two marines, one seat: the closer takes it, the farther does not */
        int row10 = vehicle_board_find(&vs, 10);
        float seat_at[3];
        seat_world(&defs, &vs.v[v0], gunner, seat_at);
        const float near[3] = { seat_at[0] + 1.0f, seat_at[1], seat_at[2] }, far[3] = { seat_at[0] + 8.0f, seat_at[1], seat_at[2] };
        vehicle_board_yield(&vs, &defs, v0, gunner, near);
        CHECK(vs.board[row10].age == 0, "a walker not yet stepped holds the seat");
        vs.board[row10].seat_q = 40;   /* 5 wu off */
        vehicle_board_yield(&vs, &defs, v0, gunner, far);
        CHECK(vs.board[row10].age == 0, "a farther unit does not take the seat");
        vehicle_board_yield(&vs, &defs, v0, gunner, near);
        CHECK(vs.board[row10].age == VEHICLE_BOARD_MAX_TICKS, "a closer unit ends the farther walk");
        CHECK(vehicle_board_impromptu(&vs, &defs, v0, gunner, 11, 11.0f) >= 0, "and walks to the seat itself");
        vehicle_board_cancel(&vs, 11);
        memset(&vs.board[row10], 0, sizeof(vs.board[row10]));
        CHECK(vehicle_board_impromptu(&vs, &defs, v0, gunner, 10, 11.0f) >= 0, "unit 10 walks again");
    }
    vehicle_ai_actor_t m2 = m;
    m2.spawn = 11;
    CHECK(vehicle_impromptu_seat(&vs, &defs, v0, &m2, 14.0f) == passenger, "the gunner seat that unit 10 walks to is no candidate for unit 11");
    CHECK(vehicle_impromptu_seat(&vs, &defs, v0, &m, 14.0f) == -1, "unit 10 already walks: it is not set up again");
    tb_state[10] = 1; tb_pos[10][0] = 5.0f; tb_pos[10][1] = 2.0f;
    tb_done_spawn = -1;
    vehicle_board_step(&vs, &defs, &tb_ops, NULL);
    CHECK(vehicle_board_find(&vs, 10) == r && tb_done_spawn == -1, "5 wu away it walks");
    tb_pos[10][0] = 11.5f;
    vehicle_board_step(&vs, &defs, &tb_ops, NULL);
    CHECK(vehicle_board_find(&vs, 10) == -1 && tb_done_spawn == 10 && tb_done_seated == 0, "past the attempt distance the impromptu walk fails (:234-237)");
    /* within range it sits */
    CHECK(vehicle_board_impromptu(&vs, &defs, v0, gunner, 10, 11.0f) >= 0, "again");
    float seat_w[3];
    vehicle_model_to_world(&defs, v, markers[gunner].pos, seat_w);
    tb_pos[10][0] = seat_w[0] + 0.2f; tb_pos[10][1] = seat_w[1]; tb_pos[10][2] = 0.0f;
    vehicle_board_step(&vs, &defs, &tb_ops, NULL);
    CHECK(tb_done_spawn == 10 && tb_done_seated == 1 && v->rider[gunner] == 2 && v->rider_spawn[gunner] == 11 && vehicle_unit_rides(&vs, 10), "within 0.7 wu it takes the seat");
    CHECK(vehicle_impromptu_seat(&vs, &defs, v0, &m, 14.0f) == -1, "a unit that rides is not set up");
    /* five floor failures end an impromptu walk, a scripted one keeps going */
    tb_floor_ok = 0;
    tb_state[12] = 1; tb_pos[12][0] = 4.0f;
    CHECK(vehicle_board_impromptu(&vs, &defs, v0, passenger, 12, 11.0f) >= 0, "unit 12 walks impromptu");
    vehicle_board_cand_t one = { 13, 1.0f };
    tb_state[13] = 1; tb_pos[13][0] = 4.0f;
    CHECK(vehicle_board_order(&vs, &defs, v0, 1u << driver, &one, 1, 0) == 1, "unit 13 is sent by a script");
    for (int t = 0; t < 5; t++) vehicle_board_step(&vs, &defs, &tb_ops, NULL);
    CHECK(vehicle_board_find(&vs, 12) >= 0, "five failures: still walking");
    vehicle_board_step(&vs, &defs, &tb_ops, NULL);
    CHECK(vehicle_board_find(&vs, 12) == -1 && vehicle_board_find(&vs, 13) >= 0, "the sixth ends the impromptu walk (> 5, :908-915); the scripted one has 50");
    tb_floor_ok = 1;
    /* an actor that took a driver seat on its own is the vehicle's AI driver once bound (vehicle_driver_actor: VEHICLES P4's vehicle_ai_frame drives what it returns) */
    {
        const int v1 = spawn_at(1, 20.0f, 0.0f);
        float dw[3];
        vehicle_model_to_world(&defs, &vs.v[v1], markers[driver].pos, dw);
        CHECK(vehicle_board_impromptu(&vs, &defs, v1, driver, 14, 11.0f) >= 0, "unit 14 walks to the driver seat");
        tb_state[14] = 1; tb_pos[14][0] = dw[0] + 0.1f; tb_pos[14][1] = dw[1]; tb_pos[14][2] = 0.0f;
        vehicle_board_step(&vs, &defs, &tb_ops, NULL);
        CHECK(vs.v[v1].driver == VEHICLE_RESERVED_SLOT && vehicle_driver_actor(&vs.v[v1]) == -1, "seated, reserved until it is bound");
        vehicle_ride_bind(&vs, slot_of_14, NULL);
        CHECK(vehicle_driver_actor(&vs.v[v1]) == 4, "bound to actor slot 4: the AI driver the P4 driver loop takes");
    }
    defs.seat_markers = NULL;
    set_kinds(driver, 0); set_kinds(passenger, 0); set_kinds(gunner, 0);
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: vehicle_impromptu_test <vehicles.bin>\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { printf("cannot open %s\n", argv[1]); return 2; }
    fseek(f, 0, SEEK_END);
    const size_t size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *blob = malloc(size + 16);
    if (!blob || fread(blob, 1, size, f) != size) return 2;
    fclose(f);
    const int r = vehicles_load(&defs, blob, size);
    if (r != VEHICLE_LOAD_OK) { printf("load failed %d\n", r); return 2; }
    for (unsigned i = 0; i < defs.placement_count && placement_count < 64; i++) if (defs.placements[i].type == 0) placements[placement_count++] = (int)i;
    if (placement_count < 2) { printf("need two Warthog placements\n"); return 2; }
    CHECK(sizeof(vehicles_t) <= VEHICLES_T_MAX_BYTES && sizeof(vehicle_ai_t) == 996 && sizeof(vehicle_board_t) == 36 && sizeof(dcvh_seat_t) == 152, "the sizes the checkpoint and the file rely on");
    test_slots();
    test_pick();
    test_seat_and_walk();
    printf("%d checks, %d failures\n", checks, failures);
    printf(failures ? "FAILED\n" : "ok\n");
    return failures ? 1 : 0;
}

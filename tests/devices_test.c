/* OpenCE device model (devices.c device_update / groups, device_machines.c machine_update).
 *   gcc -std=gnu17 -Wall -Wextra -Werror -Isrc -Ithird_party/sh4zam/include tests/devices_test.c src/devices.c -lm
 * coll_model_trace is stubbed below (a plane x=0 in the node's own space), so the live to_node is what moves the wall. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "devices.h"

/* Stub node collision: a wall at x=0 of the NODE space, hit by a segment that crosses it. */
int coll_model_trace(const coll_model_t *m, const float a[3], const float b[3], float radius, coll_trace_t *t) {
    (void)m; (void)radius;
    t->fraction = 1; t->normal[0] = t->normal[1] = t->normal[2] = 0;
    if ((a[0] < 0) == (b[0] < 0)) return 0;
    t->fraction = a[0] / (a[0] - b[0]);
    t->normal[0] = a[0] < 0 ? -1.0f : 1.0f;
    return 1;
}

static const float IDENT[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
static const float SMALL_V = 0.0416667f, SMALL_A = 0.1666667f;   /* door small: inverse position transition / acceleration time */

static campaign_door_t row(unsigned id, unsigned type, unsigned pg, unsigned ng) {
    campaign_door_t r; memset(&r, 0, sizeof(r));
    r.object_name = id; r.type = type; r.power_group = pg; r.position_group = ng;
    r.v_pos = SMALL_V; r.a_pos = SMALL_A; r.v_pow = 0.1f; r.a_pow = 0.1f;
    r.door_open_ticks = 45; r.bound_radius = 0.9f; r.bound_offset[2] = 0.55f; r.position = 0; r.power = 1;
    r.object_name = id;
    return r;
}
static void ticks(devices_t *d, int n, const device_biped_t *b, unsigned nb) { for (int i = 0; i < n; i++) devices_update(d, DEVICE_TICK, b, nb); }
static devices_t *make(const campaign_door_t *rows, unsigned n, const campaign_group_t *g, unsigned ng) {
    static devices_t d;
    devices_init(&d);
    devices_load_scenario(&d, rows, n, g, ng);
    for (unsigned i = 0; i < n; i++) devices_bind(&d, rows[i].object_name, (float[3]){0, 0, 0}, IDENT);
    return &d;
}
static device_biped_t at(float x, float y, float z) { device_biped_t b = {{x, y, z}, DEVICE_BIPED_RADIUS, 0}; return b; }

int main(void) {
    /* initial state: a grouped device takes the group's value, placement flags only decide ungrouped ones */
    {
        campaign_group_t g[2] = {{"ship_power", 1.0f, 0}, {"pos", 0.5f, 0}};
        campaign_door_t r[3] = {row(1, 1, 0, 1), row(2, 0, CAMPAIGN_NONE, CAMPAIGN_NONE), row(3, 0, CAMPAIGN_NONE, CAMPAIGN_NONE)};
        r[0].device_flags = 2;                       /* initially off, but the group says 1.0: the group wins */
        r[1].device_flags = 1 | 2;                   /* ungrouped: open and off */
        devices_t *d = make(r, 3, g, 2);
        assert(d->dev[1].power == 1 && d->dev[1].position == .5f);
        assert(d->dev[2].position == 1 && d->dev[2].power == 0);
        assert(d->dev[3].position == 0 && d->dev[3].power == 1);
        assert(d->group_count == 2 + 4);             /* two scenario groups, two runtime groups each for ids 2 and 3 */
    }
    /* accelerate_to_position, call-site (A, V): door small crosses 0 -> 1 in a handful of ticks and lands on exactly 1 */
    {
        campaign_door_t r = row(4, 1, CAMPAIGN_NONE, CAMPAIGN_NONE);
        devices_t *d = make(&r, 1, NULL, 0);
        assert(devices_set_desired_position(d, 4, 1) == 1);
        int n = 0; float last = 0, vmax = 0;
        while (d->dev[4].position < 1 && n < 200) {
            ticks(d, 1, NULL, 0); n++;
            assert(d->dev[4].position >= last);       /* monotonic */
            last = d->dev[4].position;
            if (d->dev[4].position_velocity > vmax) vmax = d->dev[4].position_velocity;
        }
        printf("door small 0->1 in %d ticks, peak velocity %.4f\n", n, vmax);
        assert(d->dev[4].position == 1.0f && d->dev[4].position_velocity == 0);
        assert(n >= 20 && n <= 30 && vmax <= SMALL_V + 1e-6f);   /* ~0.8 s */
        assert(d->dev[4].changed);
    }
    /* the platform case: airlock V .00667 A .0111 takes about 5 s */
    {
        campaign_door_t r = row(5, 1, CAMPAIGN_NONE, CAMPAIGN_NONE);
        r.v_pos = 0.00667f; r.a_pos = 0.0111f;
        devices_t *d = make(&r, 1, NULL, 0);
        devices_set_desired_position(d, 5, 1);
        int n = 0; while (d->dev[5].position < 1 && n < 1000) { ticks(d, 1, NULL, 0); n++; }
        printf("airlock 0->1 in %d ticks\n", n);
        assert(n >= 140 && n <= 200 && d->dev[5].position == 1);
    }
    /* depowered V/A of 0 freezes the door; repowering lets it finish */
    {
        campaign_door_t r = row(6, 1, CAMPAIGN_NONE, CAMPAIGN_NONE);
        devices_t *d = make(&r, 1, NULL, 0);
        devices_set_power(d, 6, 0);
        assert(d->dev[6].power == 0 && devices_group_get(d, d->dev[6].power_group) == 0);
        devices_set_desired_position(d, 6, 1);
        ticks(d, 60, NULL, 0);
        assert(d->dev[6].position == 0);
        devices_set_power(d, 6, 1);
        ticks(d, 60, NULL, 0);
        assert(d->dev[6].position == 1);
    }
    /* power eases through its own group: set_power on a shared group moves two devices */
    {
        campaign_group_t g[1] = {{"p", 1, 0}};
        campaign_door_t r[2] = {row(7, 1, 0, CAMPAIGN_NONE), row(8, 1, 0, CAMPAIGN_NONE)};
        devices_t *d = make(r, 2, g, 1);
        devices_set_power(d, 7, 0);                   /* device 7 at once; 8 eases there through the group */
        assert(d->dev[7].power == 0 && d->dev[8].power == 1);
        ticks(d, 80, NULL, 0);
        assert(d->dev[8].power == 0);
    }
    /* delay ticks: nothing moves until delay_ticks have passed (only from position 0 while opening) */
    {
        campaign_door_t r = row(9, 1, CAMPAIGN_NONE, CAMPAIGN_NONE);
        r.delay_ticks = 5;
        devices_t *d = make(&r, 1, NULL, 0);
        devices_set_desired_position(d, 9, 1);
        ticks(d, 5, NULL, 0);
        assert(d->dev[9].position == 0 && d->dev[9].delay_ticks == 5);
        ticks(d, 1, NULL, 0);
        assert(d->dev[9].position > 0);
        ticks(d, 60, NULL, 0);
        assert(d->dev[9].position == 1);
        devices_set_desired_position(d, 9, 0);        /* closing is never delayed */
        ticks(d, 1, NULL, 0);
        assert(d->dev[9].position < 1);
    }
    /* auto-open only type 0 && !(mflags & 1) && sphere overlap; closes open_max ticks after the biped leaves */
    {
        campaign_door_t r[3] = {row(10, 0, CAMPAIGN_NONE, CAMPAIGN_NONE), row(11, 1, CAMPAIGN_NONE, CAMPAIGN_NONE), row(12, 0, CAMPAIGN_NONE, CAMPAIGN_NONE)};
        r[2].machine_flags = 1;
        devices_t *d = make(r, 3, NULL, 0);
        device_biped_t near_ = at(0, 0, 0), far_ = at(5, 0, 0);
        ticks(d, 4, &far_, 1);
        assert(d->dev[10].position == 0);
        ticks(d, 40, &near_, 1);
        assert(d->dev[10].position == 1.0f);          /* opened */
        assert(d->dev[11].position == 0 && d->dev[12].position == 0);   /* platform and "does not operate automatically" stay */
        ticks(d, 40, &near_, 1);
        assert(d->dev[10].position == 1.0f);          /* biped present keeps it open */
        int n = 0; while (d->dev[10].position == 1.0f && n < 200) { ticks(d, 1, &far_, 1); n++; }
        printf("small door started closing %d ticks after the biped left\n", n);
        assert(n >= 45 && n <= 60);
        ticks(d, 60, &far_, 1);
        assert(d->dev[10].position == 0);
        /* a scripted partial position is not auto-closed below 1.0 (the close rule needs position == 1) */
        devices_set_actual_position(d, 11, .3f);
        ticks(d, 200, &far_, 1);
        assert(fabsf(d->dev[11].position - .3f) < 1e-6f);
    }
    /* stagger: ((tick + id) & 3) == 0, so ids 0..3 react on different ticks */
    {
        campaign_door_t r[4];
        for (int i = 0; i < 4; i++) r[i] = row(20 + i, 0, CAMPAIGN_NONE, CAMPAIGN_NONE);
        devices_t *d = make(r, 4, NULL, 0);
        device_biped_t near_ = at(0, 0, 0);
        int first[4] = {-1, -1, -1, -1};
        for (int t = 0; t < 4; t++) {
            devices_update(d, DEVICE_TICK, &near_, 1);
            for (int i = 0; i < 4; i++) if (first[i] < 0 && d->groups[d->dev[20 + i].position_group].value == 1) first[i] = t;
        }
        int seen = 0; for (int i = 0; i < 4; i++) { assert(first[i] >= 0); seen |= 1 << first[i]; }
        assert(seen == 15);
    }
    /* one-sided: a friendly unit in front of a closed door is ignored, behind opens, an enemy opens from the front */
    {
        campaign_door_t r = row(30, 0, CAMPAIGN_NONE, CAMPAIGN_NONE);
        r.machine_flags = 2; r.bound_offset[2] = 0;
        devices_t *d = make(&r, 1, NULL, 0);
        device_biped_t front = at(.3f, 0, 0), back = at(-.3f, 0, 0);
        ticks(d, 8, &front, 1);
        assert(d->groups[d->dev[30].position_group].value == 0);
        front.enemy = 1; ticks(d, 8, &front, 1);
        assert(d->groups[d->dev[30].position_group].value == 1);
        d->groups[d->dev[30].position_group].value = 0; d->dev[30].position = 0; d->dev[30].door_open_ticks = 0;
        ticks(d, 8, &back, 1);
        assert(d->groups[d->dev[30].position_group].value == 1);
    }
    /* gear (type 2) spins and wraps, mirroring into its group */
    {
        campaign_door_t r = row(40, 2, CAMPAIGN_NONE, CAMPAIGN_NONE);
        r.v_pos = .3f;
        devices_t *d = make(&r, 1, NULL, 0);
        ticks(d, 2, NULL, 0);
        assert(fabsf(d->dev[40].position - .6f) < 1e-5f);
        ticks(d, 1, NULL, 0);
        assert(fabsf(d->dev[40].position - .9f) < 1e-5f);
        ticks(d, 1, NULL, 0);
        assert(fabsf(d->dev[40].position - .2f) < 1e-5f);
        assert(fabsf(d->groups[d->dev[40].position_group].value - d->dev[40].position) < 1e-6f);
    }
    /* a group moves two devices; change-once blocks a second change but not a snap; a snap zeroes velocity */
    {
        campaign_group_t g[2] = {{"shared", 0, 0}, {"once", 0, 1}};
        campaign_door_t r[3] = {row(50, 1, CAMPAIGN_NONE, 0), row(51, 1, CAMPAIGN_NONE, 0), row(52, 1, CAMPAIGN_NONE, 1)};
        devices_t *d = make(r, 3, g, 2);
        assert(devices_group_set(d, 0, 1) == 1);
        ticks(d, 40, NULL, 0);
        assert(d->dev[50].position == 1 && d->dev[51].position == 1);
        assert(devices_group_set(d, 0, 1) == 0);      /* unchanged: reports FALSE */
        assert(devices_set_desired_position(d, 52, 1) == 1);
        assert(devices_set_desired_position(d, 52, 0) == 0);   /* changed once */
        assert(devices_group_get(d, 1) == 1);
        ticks(d, 5, NULL, 0);
        assert(d->dev[52].position_velocity != 0);
        devices_group_set_immediate(d, 1, 0);         /* ignores the flag */
        assert(d->dev[52].position == 0 && d->dev[52].position_velocity == 0 && devices_group_get(d, 1) == 0);
        ticks(d, 5, NULL, 0);
        assert(d->dev[52].position == 0);
        devices_set_actual_position(d, 50, .25f);
        assert(d->dev[51].position == .25f);
    }
    /* box pose: the collision wall lives in the node's CURRENT space, so an open pose lets a body through */
    {
        campaign_door_t r = row(60, 1, CAMPAIGN_NONE, CAMPAIGN_NONE);
        devices_t *d = make(&r, 1, NULL, 0);
        float p[3] = {0, 0, 0}, lo[3] = {-1, -1, -1}, hi[3] = {1, 1, 1}, bind[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        float a[3] = {-2, 0, 0}, b[3] = {2, 0, 0}, n[3] = {0};
        assert(!devices_add_model(d, 60, p, IDENT, (const coll_model_t *)d, bind, 2, lo, hi));
        assert(devices_trace(d, a, b, .2f, n) < .6f && n[0] < 0);
        /* skin translates the panel +3 in x (out of the way); inverse skin is -3 */
        float skin[12] = {1, 0, 0, 3, 0, 1, 0, 0, 0, 0, 1, 0}, inv[12] = {1, 0, 0, -3, 0, 1, 0, 0, 0, 0, 1, 0};
        devices_box_pose(d, 0, inv, skin);
        assert(fabsf(d->boxes[0].to_node[3] + 3) < 1e-6f);
        assert(devices_trace(d, a, b, .2f, n) == 1);
        float c[3] = {2.5f, 0, 0}, e[3] = {4, 0, 0};
        assert(devices_trace(d, c, e, .2f, n) < 1);   /* the wall is now at x=3 */
        assert(d->boxes[0].world_lo[0] == 2 && d->boxes[0].world_hi[0] == 4);
        float id[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        devices_box_pose(d, 0, id, id);
        assert(devices_trace(d, a, b, .2f, n) < .6f);
    }
    /* plain box fallback and limits */
    {
        devices_t *d = make(NULL, 0, NULL, 0);
        float p[3] = {0, 0, 0}, lo[3] = {-.1f, -1, 0}, hi[3] = {.1f, 1, 2};
        float a[3] = {-2, 0, 1}, b[3] = {2, 0, 1}, n[3] = {0};
        assert(!devices_add(d, 4, p, IDENT, lo, hi));
        assert(devices_trace(d, a, b, .2f, n) < .43f && n[0] < 0);
        assert(devices_add(d, DEVICE_NAMES, p, IDENT, lo, hi) < 0);
        devices_clear_area(d); assert(d->count == 0);
        for (int i = 0; i < DEVICE_MAX; i++) assert(!devices_add(d, 4, p, IDENT, lo, hi));
        assert(devices_add(d, 4, p, IDENT, lo, hi) < 0);
        /* the player is already inside a box: escape instead of being trapped */
        devices_clear_area(d);
        assert(!devices_add(d, 4, p, IDENT, lo, hi));
        float in[3] = {0, 0, 1};
        assert(devices_trace(d, in, b, .2f, n) == 1);
    }
    /* update never runs more than DEVICE_MAX_TICKS per call and keeps the remainder small */
    {
        campaign_door_t r = row(70, 0, CAMPAIGN_NONE, CAMPAIGN_NONE);
        devices_t *d = make(&r, 1, NULL, 0);
        devices_update(d, 10.0f, NULL, 0);
        assert(d->tick == DEVICE_MAX_TICKS);
        devices_update(d, 0, NULL, 0);
        assert(d->tick == DEVICE_MAX_TICKS);
    }
    puts("devices test passed");
    return 0;
}

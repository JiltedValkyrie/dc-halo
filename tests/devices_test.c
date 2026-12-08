/* OpenCE device model (devices.c device_update / groups, device_machines.c machine_update).
 *   gcc -std=gnu17 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/devices_test.c src/devices.c -lm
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
    /* ---- controls: device_controls.c control_toggle / control_touched, devices.c device_can_change_position / device_frontfacing,
     * players.c player_examine_nearby_device. a30's bridge_control: a type 3 row on position group 1 (change only once), no power group, usable from both sides ---- */
    {
        uint8_t blob[8 + 3 * 40];
        device_control_t c0 = { .id = 5, .model_tag = 1947, .type = DEVICE_CONTROL_TOGGLE, .triggers_when = DEVICE_CONTROL_TOUCHED, .flags = DEVICE_CONTROL_BOTH_SIDES, .custom_name = 0, .icon_text = 0 };
        c0.pos[0] = -178.0f;
        device_controls_t t;
        memcpy(blob, "DCCT", 4);
        uint32_t one = 1;
        memcpy(blob + 4, &one, 4);
        memcpy(blob + 8, &c0.id, 4); memcpy(blob + 12, &c0.model_tag, 4); memcpy(blob + 16, &c0.type, 2); memcpy(blob + 18, &c0.triggers_when, 2);
        memcpy(blob + 20, &c0.call_value, 4); memcpy(blob + 24, &c0.flags, 4); memcpy(blob + 28, &c0.custom_name, 4); memcpy(blob + 32, &c0.icon_text, 4);
        memcpy(blob + 36, c0.pos, 12);
        assert(device_controls_parse(&t, blob, 8 + 40) == 0 && t.count == 1 && t.c[0].id == 5 && t.c[0].model_tag == 1947 && t.c[0].type == DEVICE_CONTROL_TOGGLE &&
               t.c[0].flags == DEVICE_CONTROL_BOTH_SIDES && t.c[0].custom_name == 0 && t.c[0].pos[0] == -178.0f);
        assert(device_controls_parse(&t, blob, 8 + 39) < 0 && t.count == 0);                 /* wrong size */
        assert(device_controls_parse(&t, NULL, 0) < 0 && device_controls_parse(&t, blob, 4) < 0);
        uint8_t bad[sizeof(blob)];
        memcpy(bad, blob, sizeof(blob)); bad[0] = 'X';
        assert(device_controls_parse(&t, bad, 8 + 40) < 0);                                   /* magic */
        memcpy(bad, blob, sizeof(blob)); bad[16] = 4;
        assert(device_controls_parse(&t, bad, 8 + 40) < 0 && t.count == 0);                  /* type 4 */
        memcpy(bad, blob, sizeof(blob)); bad[18] = 2;
        assert(device_controls_parse(&t, bad, 8 + 40) < 0);                                   /* triggers_when 2 */
        memcpy(bad, blob, sizeof(blob)); bad[8] = 0x80; bad[9] = 0x02;                       /* id 640 == DEVICE_NAMES */
        assert(device_controls_parse(&t, bad, 8 + 40) < 0);
        memcpy(bad, blob, sizeof(blob)); one = DEVICE_CONTROL_MAX + 1; memcpy(bad + 4, &one, 4);
        assert(device_controls_parse(&t, bad, 8 + 40) < 0);                                   /* more rows than the table holds */
    }
    {
        campaign_group_t g[2] = {{"first_beam_emitter_power_group", 0.0f, 0}, {"bridge_control_position", 0.0f, 1}};
        campaign_door_t r[2] = { row(10, 1, CAMPAIGN_NONE, 1), row(5, 3, CAMPAIGN_NONE, 1) };   /* the bridge machine (a platform) and the control share the group */
        r[1].bound_radius = 0.35f; r[1].bound_offset[2] = 0.0f; r[1].device_flags = 4; r[1].v_pos = r[1].a_pos = 0.0333f; r[1].door_open_ticks = 0;
        devices_t *d = make(r, 2, g, 2);
        const float zero[3] = {0, 0, 0};
        devices_bind(d, 5, zero, IDENT);
        assert(d->dev[5].valid && d->dev[5].type == 3 && d->dev[5].position_group == 1 && d->dev[10].position_group == 1);
        assert(d->groups[d->dev[5].power_group].value == 1.0f && d->dev[5].power_group >= 2);   /* an ungrouped control gets a runtime power group, on */
        device_controls_t t;
        memset(&t, 0, sizeof(t));
        t.count = 1;
        t.c[0] = (device_control_t){ .id = 5, .type = DEVICE_CONTROL_TOGGLE, .triggers_when = DEVICE_CONTROL_TOUCHED, .flags = DEVICE_CONTROL_BOTH_SIDES, .custom_name = 0 };
        device_control_bind(&t, 0, IDENT, NULL);
        const float body[3] = {-0.5f, 0, 0}, cam[3] = {-0.6f, 0, 0.1f}, toward[3] = {1, 0, 0}, away[3] = {-1, 0, 0};
        assert(device_control_examine(d, &t, body, DEVICE_BIPED_RADIUS, cam, toward) == 0);   /* looking at it, close: on offer */
        assert(device_control_examine(d, &t, body, DEVICE_BIPED_RADIUS, cam, away) == -1);    /* looking the other way: the ray starts outside and points off */
        const float far_body[3] = {-2.0f, 0, 0}, far_cam[3] = {-2.1f, 0, 0};
        assert(device_control_examine(d, &t, far_body, DEVICE_BIPED_RADIUS, far_cam, toward) == -1);   /* bounding spheres (0.35 + 0.45) do not overlap */
        const float body2[3] = {-0.7f, 0, 0}, cam2[3] = {-1.6f, 0, 0};
        assert(device_control_examine(d, &t, body2, DEVICE_BIPED_RADIUS, cam2, toward) == -1);   /* fast_vector_intersects_sphere is the 1 wu segment: it falls short */
        const float cam3[3] = {-0.9f, 0, 0};
        assert(device_control_examine(d, &t, body2, DEVICE_BIPED_RADIUS, cam3, toward) == 0);    /* 0.9 wu from the centre: the segment reaches the sphere's edge */
        t.c[0].bound = 0;
        assert(device_control_examine(d, &t, body, DEVICE_BIPED_RADIUS, cam, toward) == -1);     /* not bound into the loaded BSP */
        t.c[0].bound = 1;
        devices_set_absent(d, 5, 1);
        assert(device_control_examine(d, &t, body, DEVICE_BIPED_RADIUS, cam, toward) == -1);     /* not object_created yet: no object, no offer */
        devices_set_absent(d, 5, 0);
        assert(device_control_examine(d, &t, body, DEVICE_BIPED_RADIUS, cam, toward) == 0);      /* its object_create: on offer */
        /* device_frontfacing: without "usable from both sides" and with a front marker facing +x, the player must look against it (from the +x side) */
        t.c[0].flags = 0; t.c[0].has_front = 1; t.c[0].front[0] = 1;
        assert(device_control_examine(d, &t, body, DEVICE_BIPED_RADIUS, cam, toward) == -1);     /* looking along the front: from behind */
        assert(device_control_frontfacing(&t.c[0], away) && !device_control_frontfacing(&t.c[0], toward));
        const float body_f[3] = {0.5f, 0, 0}, cam_f[3] = {0.6f, 0, 0.1f};
        assert(device_control_examine(d, &t, body_f, DEVICE_BIPED_RADIUS, cam_f, away) == 0);    /* in front of it, looking at it */
        t.c[0].has_front = 0;
        assert(device_control_frontfacing(&t.c[0], toward));                                     /* a model with no "front" marker: always front facing */
        t.c[0].flags = DEVICE_CONTROL_BOTH_SIDES;
        assert(device_can_change_position(d, 5) && !device_can_change_position(d, 77));
        /* use it: control_touched -> control_toggle sets the shared position group once; the bridge machine follows it */
        assert(d->groups[1].value == 0 && d->dev[10].position == 0);
        assert(device_control_touch(d, &t.c[0]) == 1 && d->groups[1].value == 1.0f && (d->groups[1].flags & DEVICE_GROUP_CHANGED));
        ticks(d, 400, NULL, 0);
        assert(d->dev[10].position == 1.0f && d->dev[5].position == 1.0f);
        /* the group is change-only-once and now spent: no offer, a second touch is denied (control_toggle -> the denied effect) */
        assert(!device_can_change_position(d, 5));
        assert(device_control_examine(d, &t, body, DEVICE_BIPED_RADIUS, cam, toward) == -1);
        assert(device_control_touch(d, &t.c[0]) == 0 && d->groups[1].value == 1.0f);
    }
    {   /* control_toggle: type toggle / on button / off button / call button, triggers_when, usability, power; the nearer of two controls is the offer */
        campaign_door_t r[3] = { row(1, 3, CAMPAIGN_NONE, CAMPAIGN_NONE), row(2, 3, CAMPAIGN_NONE, CAMPAIGN_NONE), row(3, 3, CAMPAIGN_NONE, CAMPAIGN_NONE) };
        for (int i = 0; i < 3; i++) { r[i].bound_radius = 0.35f; r[i].bound_offset[2] = 0; }
        r[2].device_flags = 16;                       /* not usable from any side (bit 4) */
        devices_t *d = make(r, 3, NULL, 0);
        device_control_t c = { .id = 1, .type = DEVICE_CONTROL_TOGGLE, .triggers_when = DEVICE_CONTROL_TOUCHED, .flags = DEVICE_CONTROL_BOTH_SIDES };
        unsigned pg = (unsigned)d->dev[1].position_group;
        assert(device_control_touch(d, &c) == 1 && d->groups[pg].value == 1.0f);   /* toggle 0 -> 1 */
        assert(device_control_touch(d, &c) == 1 && d->groups[pg].value == 0.0f);   /* 1 -> 0 (the group is not change-once) */
        c.type = DEVICE_CONTROL_ON;
        assert(device_control_touch(d, &c) == 1 && d->groups[pg].value == 1.0f && device_control_touch(d, &c) == 0 && d->groups[pg].value == 1.0f);   /* already on: denied */
        c.type = DEVICE_CONTROL_OFF;
        assert(device_control_touch(d, &c) == 1 && d->groups[pg].value == 0.0f);
        c.type = DEVICE_CONTROL_CALL; c.call_value = 0.25f;
        assert(device_control_touch(d, &c) == 1 && d->groups[pg].value == 0.25f);
        c.type = DEVICE_CONTROL_TOGGLE; c.triggers_when = DEVICE_CONTROL_DESTROYED;
        assert(device_control_touch(d, &c) == 0 && d->groups[pg].value == 0.25f);  /* triggers when destroyed: a touch does nothing */
        c.type = DEVICE_CONTROL_TOGGLE;
        assert(device_control_toggle(d, &c) == 1 && d->groups[pg].value == 1.0f);  /* 0.25 is not above 0.5: a toggle switches on ... */
        assert(device_control_toggle(d, &c) == 1 && d->groups[pg].value == 0.0f);  /* ... and off again */
        device_control_t missing = { .id = 99, .type = DEVICE_CONTROL_ON };
        assert(device_control_toggle(d, &missing) == 0);                           /* no such device */
        assert(!device_can_change_position(d, 3));                                 /* device flag not usable */
        devices_set_power(d, 1, 0.0f);
        assert(!device_can_change_position(d, 1) && device_can_change_position(d, 2));   /* depowered: power group != 1 */
        /* two controls in reach: the nearer wins */
        device_controls_t t;
        memset(&t, 0, sizeof(t));
        t.count = 2;
        t.c[0] = (device_control_t){ .id = 2, .flags = DEVICE_CONTROL_BOTH_SIDES };
        t.c[1] = (device_control_t){ .id = 3, .flags = DEVICE_CONTROL_BOTH_SIDES };
        d->dev[3].dflags = 0;                                                      /* usable again for this part */
        devices_bind(d, 2, (float[3]){0.0f, 0.3f, 0}, IDENT);
        devices_bind(d, 3, (float[3]){0.0f, -0.2f, 0}, IDENT);
        device_control_bind(&t, 0, IDENT, NULL); device_control_bind(&t, 1, IDENT, NULL);
        const float body[3] = {-0.5f, 0, 0}, cam[3] = {-0.6f, 0, 0}, aim[3] = {1, 0, 0};
        assert(device_control_examine(d, &t, body, DEVICE_BIPED_RADIUS, cam, aim) == 1);   /* id 3 is nearer the body */
    }
    /* device sounds (devices.c device_effect_new through device_update, group changes and control_toggle; the DCDX table) */
    {
        uint8_t blob[8 + 3 * 48];
        uint32_t none = 0xFFFFFFFFu, rows[3][12] = {
            {5, 100, 101, 102, 103, 104, 105, 106, none, none, none, 900},       /* a door: every effect has a sound; machine tag 900 */
            {6, none, none, none, none, none, 207, none, 300, 301, 302, 901},    /* a control: repowered, on, off, denied */
            {7, none, none, none, none, none, none, none, none, none, none, 902}};   /* a machine with only a looping sound: no effect */
        memcpy(blob, "DCDX", 4); memcpy(blob + 4, (uint32_t[]){3}, 4); memcpy(blob + 8, rows, sizeof(rows));
        assert(device_fx_load(blob, sizeof(blob)) == 0);
        uint32_t tags[32], object, machine;
        assert(device_fx_tags(tags, 32) == 11);
        assert(device_fx_count() == 3 && device_fx_row(2, &object, &machine) && object == 7 && machine == 902 && !device_fx_row(3, &object, &machine));                                   /* distinct tags of both rows */
        assert(device_fx_load(blob, sizeof(blob) - 1) == -1 && device_fx_tags(tags, 32) == 0);   /* a bad file empties the table */
        assert(device_fx_load(blob, sizeof(blob)) == 0);
        {   /* the optional 'DDST' section: {tag, min, max} per sound (devices.h device_fx_distance); an older file has none and the caller falls back to the device_door class */
            float mn = -1, mx = -1;
            assert(!device_fx_distance(100, &mn, &mx));
            uint8_t big[8 + 3 * 48 + 8 + 2 * 12];
            memcpy(big, blob, sizeof(blob));
            memcpy(big + sizeof(blob), "DDST", 4);
            memcpy(big + sizeof(blob) + 4, (uint32_t[]){2}, 4);
            memcpy(big + sizeof(blob) + 8, (struct { uint32_t t; float a, b; }[]){ {100, 2.0f, 10.0f}, {300, 100.0f, 100.0f} }, 24);
            assert(device_fx_load(big, sizeof(big)) == 0);
            assert(device_fx_distance(100, &mn, &mx) && mn == 2.0f && mx == 10.0f);
            assert(device_fx_distance(300, &mn, &mx) && mn == 100.0f && mx == 100.0f);
            assert(!device_fx_distance(101, &mn, &mx));
            assert(device_fx_load(big, sizeof(big) - 1) == -1 && !device_fx_distance(100, &mn, &mx));   /* a cut section refuses the file and empties the table */
            big[sizeof(blob)] = 'X';
            assert(device_fx_load(big, sizeof(big)) == -1);   /* trailing bytes that are no 'DDST' section */
            assert(device_fx_load(blob, sizeof(blob)) == 0 && !device_fx_distance(100, &mn, &mx));   /* back to a file without it */
        }
        {   /* the optional 'DBSP' section: {object name, bsp mask}; device_fx_tags_in lists the sound tags of the machines placed in that BSP (after or before 'DDST') */
            uint8_t more[8 + 3 * 48 + 8 + 2 * 8];
            uint32_t some[32], all = 0xFFFFFFFFu;
            memcpy(more, blob, sizeof(blob));
            memcpy(more + sizeof(blob), "DBSP", 4);
            memcpy(more + sizeof(blob) + 4, (uint32_t[]){2}, 4);
            memcpy(more + sizeof(blob) + 8, (uint32_t[]){ 5, 1u << 2, 6, 1u << 3 }, 16);   /* the door in BSP 2, the control in BSP 3; the loop-only machine (7) has no row: everywhere */
            assert(device_fx_load(more, sizeof(more)) == 0);
            assert(device_fx_tags(some, 32) == 11 && device_fx_tags_in(some, 32, 40) == 11);   /* all, and bsp >= 32 is all */
            assert(device_fx_tags_in(some, 32, 2) == 7 && device_fx_tags_in(some, 32, 3) == 4 && device_fx_tags_in(some, 32, 0) == 0);   /* the door's 7 sounds; the control's 4; machine 7 has none */
            assert(device_fx_load(more, sizeof(more) - 1) == -1);
            assert(device_fx_load(blob, sizeof(blob)) == 0);   /* the plain file again for the tests below */
            (void)all;
        }

        campaign_group_t g[2] = {{"power", 1.0f, 0}, {"pos", 0.0f, 0}};
        campaign_door_t r[2] = {row(5, 1, 0, 1), row(6, 3, CAMPAIGN_NONE, CAMPAIGN_NONE)};   /* a platform: no auto open or close */
        r[0].delay_ticks = 2;
        devices_t *d = make(r, 2, g, 2);
        device_sound_t s;
        assert(!devices_pop_sound(d, &s));
        assert(devices_set_desired_position(d, 5, 1) == 1);
        int seen[DEVICE_FX_KINDS] = {0}, order[8], n = 0;
        for (int i = 0; i < 200; i++) {
            devices_update(d, DEVICE_TICK, NULL, 0);
            while (devices_pop_sound(d, &s)) { assert(s.id == 5 && s.tag == 100u + s.kind); seen[s.kind]++; if (n < 8) order[n++] = s.kind; }
        }
        assert(n == 3 && order[0] == DEVICE_FX_DELAY && order[1] == DEVICE_FX_OPEN && order[2] == DEVICE_FX_OPENED);   /* delay once, start once, stop once */
        assert(devices_set_desired_position(d, 5, 0) == 1);
        for (int i = 0; i < 200; i++) {
            devices_update(d, DEVICE_TICK, NULL, 0);
            while (devices_pop_sound(d, &s)) { seen[s.kind]++; if (n < 8) order[n++] = s.kind; }
        }
        assert(seen[DEVICE_FX_CLOSE] == 1 && seen[DEVICE_FX_CLOSED] == 1 && seen[DEVICE_FX_DELAY] == 1);   /* the delay runs only from rest at 0 going up */
        assert(devices_group_set(d, 0, 0.0f) == 1);                                 /* the power group drops: depowered of the device on it */
        assert(devices_pop_sound(d, &s) && s.kind == DEVICE_FX_DEPOWERED && s.id == 5 && s.tag == 104);
        assert(devices_group_set(d, 0, 1.0f) == 1);
        assert(devices_pop_sound(d, &s) && s.kind == DEVICE_FX_REPOWERED && s.tag == 105 && !devices_pop_sound(d, &s));
        /* a control: the on effect when its group changes to > 0.5, off back, denied when it cannot change */
        device_control_t c = { .id = 6, .type = DEVICE_CONTROL_TOGGLE };
        assert(device_control_toggle(d, &c) == 1 && devices_pop_sound(d, &s) && s.kind == DEVICE_FX_ON && s.tag == 300);
        assert(device_control_toggle(d, &c) == 1 && devices_pop_sound(d, &s) && s.kind == DEVICE_FX_OFF && s.tag == 301);
        c.type = DEVICE_CONTROL_OFF;
        assert(device_control_toggle(d, &c) == 0 && devices_pop_sound(d, &s) && s.kind == DEVICE_FX_DENY && s.tag == 302);   /* already off: the group does not change */
        devices_clear_area(d);                                                     /* another BSP: its devices are out of earshot */
        assert(devices_set_desired_position(d, 5, 1) == 1);
        for (int i = 0; i < 20; i++) devices_update(d, DEVICE_TICK, NULL, 0);
        assert(!devices_pop_sound(d, &s));
        device_fx_load(NULL, 0);
        assert(device_fx_tags(tags, 32) == 0);
    }
    /* a graph-less door's baked model box (level.c add_door_boxes, open_hidden): its mesh is hidden at position 1 and not closing (door_open_hidden), so the box must not
     * stand in the doorway either; the posed-open door (open_hidden 0) and a closing door keep it, and a platform (type 1) never hides. */
    {
        static devices_t dd;
        static coll_model_t fake;
        const float ident12[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        const float zero[3] = {0, 0, 0}, lo[3] = {-1, -1, -1}, hi[3] = {1, 1, 1}, a[3] = {-0.5f, 0, 0}, b[3] = {0.5f, 0, 0};
        float n[3];
        devices_init(&dd);
        dd.dev[7].valid = 1; dd.dev[7].type = 0;
        assert(devices_add_model(&dd, 7, zero, IDENT, &fake, ident12, 0, lo, hi) == 0);
        dd.boxes[0].open_hidden = 1;
        dd.dev[7].position = 0; dd.dev[7].position_velocity = 0;
        assert(!devices_box_open_passable(&dd, 0) && devices_trace(&dd, a, b, 0.2f, n) < 1);     /* closed: the box stands */
        dd.dev[7].position = 1;
        assert(devices_box_open_passable(&dd, 0) && devices_trace(&dd, a, b, 0.2f, n) == 1);      /* open and at rest: no collision */
        dd.dev[7].position_velocity = -0.5f;
        assert(!devices_box_open_passable(&dd, 0) && devices_trace(&dd, a, b, 0.2f, n) < 1);     /* closing: it stands again (the mesh is drawn) */
        dd.dev[7].position_velocity = 0;
        dd.dev[7].type = 1;
        assert(!devices_box_open_passable(&dd, 0) && devices_trace(&dd, a, b, 0.2f, n) < 1);     /* not a door (type 1) */
        dd.dev[7].type = 0;
        dd.boxes[0].open_hidden = 0;
        assert(!devices_box_open_passable(&dd, 0) && devices_trace(&dd, a, b, 0.2f, n) < 1);     /* posed boxes (open_hidden 0) follow their panel instead */
    }
    {   /* hs device_one_sided_set / device_set_never_appears_locked / device_group_change_only_once_more_set (devices.c:803, :568, :834) at run time */
        campaign_group_t g[1] = {{"pos", 0.0f, 0}};
        campaign_door_t r[1] = {row(5, 0, CAMPAIGN_NONE, 0)};
        devices_t *d = make(r, 1, g, 1);
        assert(!(d->dev[5].mflags & 6u));
        devices_set_machine_flag(d, 5, 1, 1);
        assert((d->dev[5].mflags & 2u) && !(d->dev[5].mflags & 4u));                    /* one sided */
        devices_set_machine_flag(d, 5, 2, 1);
        assert((d->dev[5].mflags & 6u) == 6u);                                          /* and never appears locked */
        devices_set_machine_flag(d, 5, 1, 0);
        assert((d->dev[5].mflags & 6u) == 4u);                                          /* one sided cleared, the other bit kept */
        devices_set_machine_flag(d, 99999, 1, 1);                                        /* an unknown device: nothing */
        devices_set_machine_flag(d, 4, 1, 1);                                            /* a device that is not bound / valid: nothing */
        assert(!d->dev[4].mflags);
        d->groups[0].flags = DEVICE_GROUP_CHANGED;
        devices_group_once_more(d, 0, 1);
        assert((d->groups[0].flags & DEVICE_GROUP_ONCE) && !(d->groups[0].flags & DEVICE_GROUP_CHANGED));   /* can change once more: not spent */
        d->groups[0].flags |= DEVICE_GROUP_CHANGED;
        devices_group_once_more(d, 0, 0);
        assert(!(d->groups[0].flags & (DEVICE_GROUP_ONCE | DEVICE_GROUP_CHANGED)));      /* change as often as it likes */
        devices_group_once_more(d, 7, 1);                                                /* no such group: nothing */
    }
    {   /* a10 containment_1_door_1 (her blast door report 2026-11-05; probe on the real a10 rows): a type 1 machine, change-once position group, open from the start.
         * Nothing but the script moves it: a biped at the door never closes or reopens it, the script's close is taken once, a second change is refused (devices.c:803 device_group_change). */
        campaign_group_t g[1] = {{"door_1", 1.0f, 1}};
        campaign_door_t r[1] = {row(32, 1, CAMPAIGN_NONE, 0)};
        r[0].position = 1.0f;
        devices_t *d = make(r, 1, g, 1);
        device_biped_t near = at(0.5f, 0, 0), far = at(500, 500, 0);
        ticks(d, 120, &far, 1);
        assert(d->dev[32].position == 1.0f && devices_group_get(d, 0) == 1.0f);          /* open and stays open with nobody there */
        ticks(d, 120, &near, 1);
        assert(d->dev[32].position == 1.0f);                                             /* a biped at it does not close a type 1 machine */
        assert(devices_set_desired_position(d, 32, 0.0f) == 1);                          /* the script's device_set_position: taken */
        ticks(d, 120, &far, 1);
        assert(d->dev[32].position == 0.0f && devices_group_get(d, 0) == 0.0f);         /* closed */
        ticks(d, 120, &near, 1);
        assert(d->dev[32].position == 0.0f);                                             /* a biped at it does not reopen it */
        assert(devices_set_desired_position(d, 32, 1.0f) == 0 && d->dev[32].position == 0.0f);   /* change-once: spent */
    }
    puts("devices test passed");
    return 0;
}

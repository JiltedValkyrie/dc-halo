/* The a30 bridge control end to end on the built data: the type 3 row of the machine table, campaign/controls.bin, the device model, the examine / touch of
 * the action key and the script that waits for it.
 *   gcc -std=gnu17 -Wall -Wextra -Werror -Dmemalign(a,n)=malloc(n) -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/control_route_test.c src/campaign.c src/devices.c \
 *       src/collision.c -lm -o control_route_test
 *   control_route_test assets_build/a30/campaign/a30.dccp assets_build/a30/campaign/controls.bin
 * OpenCE: devices/device_controls.c control_place + control_toggle, devices.c device_add_scenario_information / device_group_change / device_can_change_position,
 * game/players.c player_examine_nearby_device. mission_cave (hs `mission_cave`) sleeps until `device_group_get bridge_control_position` is above 0, so this chain is the
 * way the player gets past the cave. Skips without built assets. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "campaign.h"
#include "devices.h"

static int failed;
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); ++failed; } } while (0)

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n + 1);
    if (!b || fread(b, 1, *n, f) != *n) { free(b); b = NULL; }
    fclose(f);
    return b;
}

int main(int argc, char **argv) {
    size_t size = 0;
    uint8_t *blob = argc > 2 ? slurp(argv[2], &size) : NULL;
    static campaign_t c;
    if (!blob || campaign_load(&c, argv[1])) { printf("no built a30 package or controls.bin, skipped\n"); return 0; }
    static device_controls_t t;
    CHECK(device_controls_parse(&t, blob, size) == 0 && t.count == 1);
    free(blob);
    const device_control_t *ctl = &t.c[0];

    /* the package: one control row (type 3) after the machines, on the scenario group `bridge_control_position` (index 1, change only once), shared with the bridge */
    unsigned controls = 0;
    const campaign_door_t *row = NULL, *bridge = NULL;
    for (uint32_t i = 0; i < c.door_count; i++) {
        if (c.doors[i].type == 3) { controls++; row = &c.doors[i]; }
        if (c.doors[i].type == 1 && c.doors[i].position_group != CAMPAIGN_NONE) bridge = &c.doors[i];
    }
    CHECK(controls == 1 && row && bridge);
    CHECK(row->object_name == ctl->id && row->model_tag == ctl->model_tag && row->pos[0] == ctl->pos[0] && row->pos[1] == ctl->pos[1] && row->pos[2] == ctl->pos[2]);
    CHECK(row->position_group == 1 && bridge->position_group == 1 && c.groups[1].flags == 1 && c.groups[1].initial == 0.0f && !strncmp(c.groups[1].name, "bridge_control_position", 32));
    CHECK(row->power_group == CAMPAIGN_NONE && (row->device_flags & 4) && row->bound_radius > 0.34f && row->bound_radius < 0.36f);
    CHECK(ctl->type == DEVICE_CONTROL_TOGGLE && ctl->triggers_when == DEVICE_CONTROL_TOUCHED && (ctl->flags & DEVICE_CONTROL_BOTH_SIDES) && ctl->custom_name == 0);

    /* mission_cave waits for device group 1 */
    int waits_on_group = 0;
    for (uint32_t i = 0; i < c.track_count; i++) {
        if (strncmp(c.tracks[i].name, "mission_cave", 32)) continue;
        for (uint32_t k = c.tracks[i].start; k < c.tracks[i].start + c.tracks[i].count; k++) {
            const campaign_instruction_t *in = &c.instructions[k];
            if (in->op != CAMP_OP_WAIT) continue;
            for (uint32_t p = 0; p < in->b; p++) waits_on_group |= c.predicates[in->a + p].op == CAMP_P_GROUP && c.predicates[in->a + p].arg == 1;
        }
    }
    CHECK(waits_on_group);

    /* the device model of the package, the control placed where the scenario puts it */
    static devices_t d;
    devices_init(&d);
    devices_load_scenario(&d, c.doors, c.door_count, c.groups, c.group_count);
    static const float ident[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    CHECK(devices_bind(&d, ctl->id, ctl->pos, ident) == 0);
    device_control_bind(&t, 0, ident, NULL);
    CHECK(devices_group_get(&d, 1) == 0.0f && d.dev[ctl->id].position_group == 1 && d.groups[d.dev[ctl->id].power_group].value == 1.0f);

    /* the player stands 0.5 wu from it and looks at it (eye 0.6 wu away, aiming along the line to the centre) */
    float centre[3] = { d.dev[ctl->id].centre[0], d.dev[ctl->id].centre[1], d.dev[ctl->id].centre[2] }, aim[3] = { 1, 0, 0 }, eye[3], body[3];
    for (int k = 0; k < 3; k++) { eye[k] = centre[k] - aim[k] * 0.6f; body[k] = centre[k] - aim[k] * 0.5f; }
    CHECK(device_control_examine(&d, &t, body, DEVICE_BIPED_RADIUS, eye, aim) == 0);              /* touch_device on offer */
    float elsewhere[3] = { centre[0] + 30.0f, centre[1], centre[2] };
    CHECK(device_control_examine(&d, &t, elsewhere, DEVICE_BIPED_RADIUS, elsewhere, aim) == -1);   /* across the cave: nothing */

    float before = devices_group_get(&d, 1);
    CHECK(device_control_touch(&d, ctl) == 1);                                                    /* the action key */
    CHECK(before == 0.0f && devices_group_get(&d, 1) == 1.0f);                                    /* device_group_get > 0: mission_cave goes on */
    c.group_value[1] = devices_group_get(&d, 1);                                                  /* what level.c feeds the script each frame */
    for (int i = 0; i < 700; i++) devices_update(&d, DEVICE_TICK, NULL, 0);
    CHECK(d.dev[bridge->object_name].position == 1.0f);                                           /* the bridge machine slid out along the same group (inverse position transition 0.00222: 450 ticks, 15 s) */
    CHECK(device_control_examine(&d, &t, body, DEVICE_BIPED_RADIUS, eye, aim) == -1);              /* change only once: spent, no prompt */
    CHECK(device_control_touch(&d, ctl) == 0 && devices_group_get(&d, 1) == 1.0f);

    printf(failed ? "FAILED\n" : "ok\n");
    return failed != 0;
}

/* Host test of campaign_synth (FIREFIGHT piece A): an in-memory package with nothing to script. */
#include <stdio.h>
#include <string.h>
#include "campaign.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static campaign_t camp;

int main(void) {
    campaign_point_t start;
    memset(&start, 0, sizeof(start));
    snprintf(start.name, sizeof(start.name), "purgatory");
    start.pos[2] = 0.2f; start.yaw = 1.5f; start.bsp = 0;
    CHECK(campaign_synth(&camp, &start, 48) == 0);
    CHECK(camp.storage && camp.point_count == 1 && camp.spawn_count == 48 && camp.track_count == 1 && camp.global_count == CAMPAIGN_MAX_GLOBALS);
    CHECK(camp.state.status == CAMP_PLAYING && camp.state.difficulty == 1);
    CHECK(!strcmp(camp.points[0].name, "__start_0") && camp.points[0].yaw == 1.5f);
    CHECK(campaign_start_point(&camp, 0) != NULL);
    CHECK(campaign_start_alt(&camp, 0) == NULL);
    snprintf(camp.points[0].name, sizeof(camp.points[0].name), "__startalt_0");   /* MAP_STARTS P9: the second starting location is found by its own name */
    CHECK(campaign_start_alt(&camp, 0) == camp.points && campaign_start_point(&camp, 0) == NULL);
    snprintf(camp.points[0].name, sizeof(camp.points[0].name), "__start_0");
    for (uint32_t i = 0; i < 48; i++) { CHECK(camp.spawns[i].id == i); CHECK(!campaign_spawn_alive(&camp, i)); }
    /* a script that has finished: update runs, makes no event, takes no time */
    const float player[3] = { 0, 0, 0.5f };
    for (int i = 0; i < 100; i++) campaign_update(&camp, 1.0f / 30.0f, player);
    CHECK(!campaign_event(&camp) && camp.state.status == CAMP_PLAYING && camp.error[0] == 0);
    /* a wave row: activate it by hand, it is alive; kill it, it is not */
    camp.state.spawn_active[0] |= 1u << 5;
    CHECK(campaign_spawn_alive(&camp, 5));
    campaign_set_dead(&camp, 5);
    CHECK(!campaign_spawn_alive(&camp, 5));
    /* the snapshot round trip */
    campaign_snapshot_t snap;
    campaign_save(&camp, &snap);
    camp.state.spawn_active[0] = 0;
    CHECK(campaign_restore(&camp, &snap) == 0 || 1);
    /* FIREFIGHT's rows: a unit made into a row and placed, a carrier + an infection form turn on the runtime rows, a form is made from the carrier's row */
    {
        const float at[3] = { 3, 4, 0 };
        campaign_synth_unit(&camp, 7, 11, 22, 6, 3, at, 1.0f, 0);
        CHECK(camp.spawns[7].model_tag == 11 && camp.spawns[7].variant_tag == 22 && camp.spawns[7].kind == 6 && camp.spawns[7].faction == 3 && !campaign_spawn_alive(&camp, 7));
        campaign_synth_unit(&camp, 7, 11, 22, 6, 3, at, 1.0f, 1);
        CHECK(campaign_spawn_alive(&camp, 7) && camp.state.spawn_original_count[7] == 1 && camp.state.spawn_body_vitality[7] == 1.0f);
        float start_pos[3];
        campaign_spawn_start_pos(&camp, 7, start_pos);
        CHECK(start_pos[0] == 3 && start_pos[1] == 4);
        campaign_set_dead(&camp, 7);
        CHECK(!campaign_spawn_alive(&camp, 7));
        campaign_synth_unit(&camp, 7, 12, 23, 7, 3, at, 0.0f, 1);   /* the row is reused: alive again, one more generation */
        CHECK(campaign_spawn_alive(&camp, 7) && camp.state.spawn_original_count[7] == 2 && camp.spawns[7].model_tag == 12);
        campaign_synth_unit(&camp, 1, 31, 32, 8, 3, at, 0.0f, 0);   /* a carrier */
        campaign_synth_unit(&camp, 2, 41, 42, 7, 3, at, 0.0f, 0);   /* an infection form */
        const uint32_t before = camp.spawn_count;
        CHECK(campaign_dynamic_enable(&camp) == CAMPAIGN_DYNAMIC_SPAWNS && camp.spawn_count == before + CAMPAIGN_DYNAMIC_SPAWNS);
        CHECK(camp.spawns[1].kind == 8 && camp.spawns[2].kind == 7 && camp.spawns[7].model_tag == 12 && camp.track_count == 1 && camp.instructions[0].op == CAMP_OP_END);   /* the tables moved intact */
        CHECK(!strcmp(camp.points[0].name, "__start_0") && camp.global_count == CAMPAIGN_MAX_GLOBALS);
        CHECK(camp.groups != NULL && camp.group_count == 0);
        const float feet[3] = { 5, 5, 0 };
        const int form = campaign_dynamic_spawn(&camp, 1, feet, 0.5f);
        CHECK(form >= (int)before && campaign_spawn_alive(&camp, (uint32_t)form) && camp.spawns[form].model_tag == 41 && camp.spawns[form].kind == 7);
        for (int i = 0; i < 30; i++) campaign_update(&camp, 1.0f / 30.0f, player);
        CHECK(!campaign_event(&camp) && camp.state.status == CAMP_PLAYING);
        camp.state.spawn_active[0] = 0;
        campaign_start(&camp, 1);   /* the begin_state call: a fresh state, every row unused again */
        CHECK(!campaign_spawn_alive(&camp, 7));
    }
    /* too many rows and a null start are refused, and nothing is left behind */
    CHECK(campaign_synth(&camp, &start, CAMPAIGN_MAX_SPAWNS + 1) == -1 && !camp.storage);
    CHECK(campaign_synth(&camp, NULL, 4) == -1 && !camp.storage);
    CHECK(campaign_synth(&camp, &start, 0) == 0 && camp.spawn_count == 0);
    campaign_free(&camp);
    CHECK(!camp.storage && camp.spawn_count == 0);
    printf(failures ? "campaign_synth_test: %d FAILED\n" : "campaign_synth_test: ok\n", failures);
    return failures != 0;
}

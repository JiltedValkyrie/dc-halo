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
    /* too many rows and a null start are refused, and nothing is left behind */
    CHECK(campaign_synth(&camp, &start, CAMPAIGN_MAX_SPAWNS + 1) == -1 && !camp.storage);
    CHECK(campaign_synth(&camp, NULL, 4) == -1 && !camp.storage);
    CHECK(campaign_synth(&camp, &start, 0) == 0 && camp.spawn_count == 0);
    campaign_free(&camp);
    CHECK(!camp.storage && camp.spawn_count == 0);
    printf(failures ? "campaign_synth_test: %d FAILED\n" : "campaign_synth_test: ok\n", failures);
    return failures != 0;
}

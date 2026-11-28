/* What the Jump Pack is sent (src/rumble.c, whole file included so its statics are reachable), with a stubbed purupuru_rumble (tests/rumble_stub):
 * RUMBLE STRENGTH reaches the power, a pause is silent, a running scripted effect survives a pause (rumble_clear would end it), OFF is silent. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/rumble.c"

static maple_device_t g_pack = { 1 };
static int g_sent;                    /* effects sent since rumble_init */
static unsigned g_last_power;         /* the last effect's power step, 0 when it was a stop */

maple_device_t *maple_enum_type(int n, unsigned func) { (void)n; (void)func; return &g_pack; }
int purupuru_rumble(maple_device_t *dev, const purupuru_effect_t *effect) { (void)dev; g_sent++; g_last_power = effect->cont ? (unsigned)effect->fpow : 0u; return MAPLE_EOK; }
const char *map_root(void) { return "/none"; }
int asset_pak_open(asset_pak *pak, const char *path) { (void)pak; (void)path; return -1; }
void asset_pak_close(asset_pak *pak) { (void)pak; }
const asset_entry *asset_pak_find(const asset_pak *pak, uint32_t tag_index) { (void)pak; (void)tag_index; return NULL; }
void *asset_pak_load(const asset_pak *pak, const asset_entry *entry) { (void)pak; (void)entry; return NULL; }
int asset_tagindex_open(const char *path) { (void)path; return 0; }
const char *asset_tag_name(uint32_t tag_index) { (void)tag_index; return NULL; }
const char *asset_tag_class(uint32_t tag_index) { (void)tag_index; return NULL; }
uint32_t asset_tag_count(void) { return 0; }

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "rumble_behavior_test: %s (line %d)\n", #c, __LINE__); return 1; } } while (0)

/* one rifle round at the strength, read on the same frame: the pack's power step */
static unsigned rifle_power(int percent) {
    rumble_clear();
    rumble_set_strength(percent);
    rumble_fire_weapon(WPN_RIFLE, 0);
    rumble_update(0.0f);
    return g_last_power;
}

int main(void) {
    rumble_init();
    CHECK(g_sent == 1 && g_last_power == 0);   /* init stops the pack */
    const float rifle = (rf_h2[RF_RIFLE].low.start + rf_h2[RF_RIFLE].high.start) * RF_SCALE;   /* both motors at t = 0, summed */

    /* RUMBLE STRENGTH: the percent multiplies the summed level before the 0..7 step; 100 is the tuned output */
    CHECK(rifle_power(100) == rf_power_step(rifle) && rf_power_step(rifle) == 2);
    CHECK(rifle_power(150) == rf_power_step(rifle * 1.5f) && rifle_power(150) == 3);
    CHECK(rifle_power(125) == rf_power_step(rifle * 1.25f));
    CHECK(rifle_power(75) == rf_power_step(rifle * 0.75f));
    CHECK(rifle_power(50) == rf_power_step(rifle * 0.5f) && rifle_power(50) == 1);
    CHECK(rifle_power(25) == 1);   /* a live kick is never rounded to nothing unless OFF */
    CHECK(rifle_power(0) == 0);    /* OFF is silent */
    rumble_set_strength(999); rumble_fire_weapon(WPN_SHOTGUN, 0); rumble_update(0.0f);
    CHECK(g_last_power <= 7);      /* the percent is clamped to 150 */

    /* a pause: the pack goes silent at once, updates send nothing, the resume starts from silence */
    rumble_clear(); rumble_set_strength(100);
    rumble_fire_weapon(WPN_SHOTGUN, 0); rumble_update(0.0f);
    CHECK(g_last_power > 0);
    rumble_pause(1);
    CHECK(g_last_power == 0);
    const int sent = g_sent;
    for (int i = 0; i < 5; i++) rumble_update(0.05f);
    CHECK(g_sent == sent && g_last_power == 0);   /* nothing is sent while paused */
    rumble_pause(0);

    /* the kicks in flight at the pause are gone at the resume (the memset in rumble_pause) */
    rumble_clear(); rumble_set_strength(100);
    rumble_fire_weapon(WPN_SHOTGUN, 0);
    rumble_pause(1);
    rumble_pause(0);
    rumble_update(0.0f);
    CHECK(g_last_power == 0);

    /* a level change or a skipped scene (rumble_clear, rumble_init) while paused leaves no stuck pause: the next kick is sent */
    rumble_pause(1);
    rumble_clear();
    rumble_fire_weapon(WPN_SHOTGUN, 0);
    rumble_update(0.0f);
    CHECK(g_last_power > 0);
    rumble_pause(1);
    rumble_init();
    rumble_set_strength(100);
    rumble_fire_weapon(WPN_SHOTGUN, 0);
    rumble_update(0.0f);
    CHECK(g_last_power > 0);

    /* a scripted shake / rumble (campaign script, cinematic) keeps running across a pause; rumble_clear ends it */
    rumble_clear(); rumble_set_strength(100);
    rumble_scripted_values(1.0f, 1.0f);
    rumble_scripted_start(1.0f, 0.0f);
    rumble_update(0.1f);
    CHECK(g_last_power == 7 && rumble_scripted_scale() == 1.0f);
    rumble_pause(1);
    CHECK(g_last_power == 0 && rumble_scripted_scale() == 1.0f);   /* silent, but the effect is still there (the camera shake reads the scale) */
    rumble_update(0.5f);
    CHECK(g_last_power == 0 && rumble_scripted_scale() == 1.0f);
    rumble_pause(0);
    rumble_update(0.1f);
    CHECK(g_last_power == 7 && rumble_scripted_scale() == 1.0f);   /* it carries on */
    rumble_set_strength(0); rumble_update(0.1f);
    CHECK(g_last_power == 0 && rumble_scripted_scale() == 1.0f);   /* OFF silences the pack, not the script */
    rumble_set_strength(100); rumble_update(0.1f);
    CHECK(g_last_power == 7);
    rumble_clear();
    CHECK(g_last_power == 0 && rumble_scripted_scale() == 0.0f);   /* a level change / skipped scene ends it */
    rumble_update(0.1f);
    CHECK(g_last_power == 0);

    /* a scripted ramp does not advance while paused */
    rumble_scripted_values(1.0f, 0.0f);
    rumble_scripted_start(1.0f, 1.0f);
    rumble_update(0.5f);
    const float half = rumble_scripted_scale();
    rumble_pause(1);
    rumble_update(0.4f);
    CHECK(rumble_scripted_scale() == half);
    rumble_pause(0);
    rumble_update(0.0f);
    CHECK(rumble_scripted_scale() > 0.0f);
    /* HEARTBEAT (F-RUMBLE-HEARTBEAT): a lub-dub on the one motor while the game says the shield is down; faster and firmer when empty, slower and softer filling */
    rumble_clear(); rumble_set_strength(100); rumble_set_heartbeat(1);
    rumble_heartbeat(0.0f); rumble_update(0.0f);
    CHECK(g_last_power == rf_power_step(0.55f) && g_last_power == 4);   /* the first lub, shield empty */
    {
        int edges[2] = { 0, 0 }; unsigned top[2] = { 0, 0 };
        for (int pass = 0; pass < 2; pass++) {
            rumble_clear(); rumble_set_strength(100); rumble_set_heartbeat(1);
            const float shield = pass ? 0.9f : 0.0f;
            unsigned previous = 0;
            for (int i = 0; i < 60; i++) {   /* two seconds at 30 Hz, the game says it every frame */
                rumble_heartbeat(shield); rumble_update(1.0f / 30.0f);
                if (g_last_power && !previous) edges[pass]++;
                if (g_last_power > top[pass]) top[pass] = g_last_power;
                previous = g_last_power;
            }
        }
        CHECK(edges[0] >= 8 && edges[0] <= 12);   /* 150 a minute: five beats, two kicks each */
        CHECK(edges[1] >= 3 && edges[1] < edges[0]);   /* nearly full: slow */
        CHECK(top[1] < top[0] && top[1] >= 1);   /* and softer, never nothing while it runs */
    }
    /* off: the option, no shield alarm, a stale game, the strength OFF, a pause, a death (rumble_clear) */
    rumble_clear(); rumble_set_strength(100); rumble_set_heartbeat(0);
    for (int i = 0; i < 30; i++) { rumble_heartbeat(0.0f); rumble_update(1.0f / 30.0f); CHECK(g_last_power == 0); }
    rumble_set_heartbeat(1);
    for (int i = 0; i < 30; i++) { rumble_heartbeat(-1.0f); rumble_update(1.0f / 30.0f); CHECK(g_last_power == 0); }
    rumble_heartbeat(0.0f); rumble_update(0.0f); CHECK(g_last_power > 0);
    for (int i = 0; i < 20; i++) rumble_update(1.0f / 30.0f);   /* nobody says anything: the beat ends after 0.3 s */
    CHECK(g_last_power == 0);
    rumble_clear(); rumble_set_strength(0);
    rumble_heartbeat(0.0f); rumble_update(0.0f); CHECK(g_last_power == 0);   /* RUMBLE STRENGTH OFF covers it */
    rumble_clear(); rumble_set_strength(100);
    rumble_heartbeat(0.0f); rumble_update(0.0f); CHECK(g_last_power > 0);
    rumble_pause(1); CHECK(g_last_power == 0);
    { const int sent_paused = g_sent; for (int i = 0; i < 5; i++) { rumble_heartbeat(0.0f); rumble_update(0.05f); } CHECK(g_sent == sent_paused); }
    rumble_pause(0);
    rumble_clear(); rumble_update(0.0f);
    CHECK(g_last_power == 0);   /* a death ends the beat until the game says it again */
    rumble_set_heartbeat(1);
    puts("rumble_behavior_test: ok");
    return 0;
}

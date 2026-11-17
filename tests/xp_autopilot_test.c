/* QA autopilot (xp_autopilot.h) against a model host: one Warthog, the host seats a press within reach after a delay and unseats a press when
 * seated; a driver moves along its yaw. Host fixtures only, not live gameplay. */
#include "net/xp_autopilot.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static unsigned checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

typedef struct {
    xpa_self_t self;
    xpa_seat_t seat[3];
    int answers;          /* 0: the host never answers */
    int pending, pending_tick, presses;
    uint8_t last_action;
    char text[16384];
} sim_t;

static void sim_init(sim_t *w, int answers) {
    memset(w, 0, sizeof *w);
    w->self.alive = 1; w->self.vehicle = w->self.seat = -1; w->self.pos[0] = -20.0f;
    const float at[3][2] = { { 10.0f, 0.0f }, { 10.0f, 1.6f }, { 8.8f, 0.8f } };   /* driver, passenger, gunner */
    for (int i = 0; i < 3; i++) { w->seat[i] = (xpa_seat_t){ { at[i][0], at[i][1], 0 }, 0, (int8_t)i, (uint8_t)(i == 0), 1 }; }
    w->answers = answers;
}

static void sim_step(sim_t *w, xpa_t *a) {
    xpa_cmd_t c; char log[200];
    xpa_tick(a, &w->self, w->seat, 3, &c, log, sizeof log);
    if (log[0] && strlen(w->text) + strlen(log) + 2 < sizeof w->text) { strcat(w->text, log); strcat(w->text, "\n"); }
    const uint8_t press = c.action && !w->last_action;   /* the host sees a press on its rising edge */
    w->last_action = c.action;
    if (press) w->presses++;
    w->self.yaw = c.yaw;
    if (w->self.vehicle < 0) {
        w->self.pos[0] += 0.18f * (c.forward * cosf(c.yaw) - c.strafe * sinf(c.yaw));
        w->self.pos[1] += 0.18f * (c.forward * sinf(c.yaw) + c.strafe * cosf(c.yaw));
        if (press && w->answers) {
            int best = -1; float bd = 1.3f;
            for (int i = 0; i < 3; i++) { const float d = hypotf(w->seat[i].pos[0] - w->self.pos[0], w->seat[i].pos[1] - w->self.pos[1]); if (w->seat[i].free && d < bd) { bd = d; best = i; } }
            if (best >= 0) { w->pending = best + 1; w->pending_tick = (int)w->self.tick + 10; }
        }
        if (w->pending > 0 && (int)w->self.tick >= w->pending_tick) {
            const int i = w->pending - 1; w->pending = 0;
            w->self.vehicle = 0; w->self.seat = (int8_t)i; w->self.driver = w->seat[i].driver; w->seat[i].free = 0;
            memcpy(w->self.pos, w->seat[i].pos, 12);
        }
    } else {
        if (w->self.driver && c.forward > 0) { w->self.pos[0] += 0.3f * cosf(c.yaw); w->self.pos[1] += 0.3f * sinf(c.yaw); }
        if (press && w->answers) { w->pending = -1; w->pending_tick = (int)w->self.tick + 8; }
        if (w->pending < 0 && (int)w->self.tick >= w->pending_tick) {
            w->pending = 0; w->seat[w->self.seat].free = 1;
            if (w->self.driver) { for (int i = 0; i < 3; i++) { w->seat[i].pos[0] = w->self.pos[0] + (i == 2 ? -1.2f : 0.0f); w->seat[i].pos[1] = w->self.pos[1] + (i == 1 ? 1.6f : i == 2 ? 0.8f : 0.0f); } }
            w->self.vehicle = w->self.seat = -1; w->self.driver = 0;
            w->self.pos[1] += 1.5f;
        }
    }
    w->self.tick++;
}

static void test_script_passes(void) {
    static sim_t w; xpa_t a;
    sim_init(&w, 1); xpa_init(&a, XPA_SCRIPT, 7, 4, 6);
    for (int i = 0; i < 2400; i++) sim_step(&w, &a);
    CHECK(strstr(w.text, "XPQA enter-requested vehicle 0 seat 1 (passenger)") || strstr(w.text, "XPQA enter-requested vehicle 0 seat 2 (passenger)"));
    CHECK(strstr(w.text, "PASS host-seated vehicle 0") && strstr(w.text, "driver 0"));
    CHECK(strstr(w.text, "XPQA exit-requested after riding"));
    CHECK(strstr(w.text, "PASS host-unseated"));
    CHECK(strstr(w.text, "(driver) press"));
    CHECK(strstr(w.text, "driver 1 (asked vehicle 0 seat 0)"));
    CHECK(strstr(w.text, "PASS drive moved"));
    CHECK(strstr(w.text, "XPQA step ROAM") || a.step == XPA_ROAM || a.round > 0);
    CHECK(a.fail == 0 && a.pass >= 5);
    if (failures) printf("%s", w.text);
}

static void test_silent_host_fails_and_moves_on(void) {
    static sim_t w; xpa_t a;
    sim_init(&w, 0); xpa_init(&a, XPA_SCRIPT, 3, 4, 6);
    for (int i = 0; i < 2400; i++) sim_step(&w, &a);
    CHECK(strstr(w.text, "FAIL no host seat (passenger) after 3 presses"));
    CHECK(strstr(w.text, "FAIL no host seat (driver) after 3 presses"));
    CHECK(w.presses >= 6 && w.self.vehicle < 0);
    CHECK(a.pass == 0 && a.fail >= 2);
}

static void test_wander_never_presses_and_moves(void) {
    static sim_t w; xpa_t a;
    sim_init(&w, 1); xpa_init(&a, XPA_WANDER, 11, 0, 0);
    float far = 0;
    for (int i = 0; i < 3000; i++) { sim_step(&w, &a); const float d = hypotf(w.self.pos[0] + 20.0f, w.self.pos[1]); if (d > far) far = d; }
    CHECK(w.presses == 0 && w.self.vehicle < 0);
    CHECK(far > 4.0f && far < XPA_WANDER_RADIUS + 3.0f);
}

static void test_death_waits_for_respawn(void) {
    static sim_t w; xpa_t a;
    sim_init(&w, 1); xpa_init(&a, XPA_SCRIPT, 5, 4, 6);
    for (int i = 0; i < 60; i++) sim_step(&w, &a);
    w.self.alive = 0;
    for (int i = 0; i < 30; i++) sim_step(&w, &a);
    CHECK(strstr(w.text, "XPQA note dead during GOTO_RIDE") && a.step == XPA_SPAWN_WAIT);
    w.self.alive = 1;
    sim_step(&w, &a);
    CHECK(a.step == XPA_GOTO_RIDE);
}

int main(void) {
    test_script_passes();
    test_silent_host_fails_and_moves_on();
    test_wander_never_presses_and_moves();
    test_death_waits_for_respawn();
    printf("xp_autopilot: %u checks, %u failures\n", checks, failures);
    return failures != 0;
}

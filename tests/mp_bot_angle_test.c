/* Host test of src/mp_bot.h: does a bot shoot a target that is off its facing (her ask 2026-11-03: bots shooting from behind / the side)?
 * A bot at the origin faces +x; the target stands 15 wu away at an angle off the facing (0 / 45 / 60 / 70 / 80 / 90 / 100 / 135 / 180 degrees), for every skill and three
 * ways the bot can know of it: SILENT (still, no shot: only the eyes can find it), WALKING (radar: moving, no shot), FIRING (radar + hearing: it shoots at the bot).
 * The level's turn (level.c mp_level_bot_act: MP_LEVEL_TURN 5.894/30 rad a tick toward aim_at while o.aim) is modelled here. Prints the first tick a shot is asked for
 * (o.fire), counted from the tick the target appears, or "never" within 300 ticks. Run by tests/test_mp_engine.py (MpBotAngle). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "mp_bot.h"

#define TURN (5.894f / 30.0f)   /* level.c MP_LEVEL_TURN: cyborg_mp moving_turning_speed 5.894 rad/s */
#define SPAN 300
#define DIST 15.0f

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

static int los(void *user, const float a[3], const float b[3]) { (void)user; (void)a; (void)b; return 1; }

enum { SILENT, WALKING, FIRING };
static const char *const mode_name[] = { "silent", "walking", "firing" };
static const char *const skill_name[] = { "EASY", "NORMAL", "HEROIC", "LEGENDARY" };

/* first tick (0 = the tick the target appears) the bot asks for a shot; -1 never. *eyes_at: first tick its eyes saw the target (-1 never). */
static int first_fire(int skill, int mode, float deg, int turning, int *eyes_at) {
    mp_body_t body[2];
    memset(body, 0, sizeof(body));
    body[0].alive = body[1].alive = 1;
    body[0].team = 0; body[1].team = 1;
    const float rad = deg * 3.14159265f / 180.0f;
    body[1].pos[0] = DIST * cosf(rad); body[1].pos[1] = DIST * sinf(rad);
    if (mode == FIRING) { body[1].firing = 1; body[1].noise = MP_SOUND_LOUD; }
    mp_bot_world_t w;
    memset(&w, 0, sizeof(w));
    w.body = body; w.count = 2; w.radar_range = 25.0f; w.radar_speed2 = 0.25f; w.hearing = 30.0f; w.los = los;
    mp_bot_self_t self;
    memset(&self, 0, sizeof(self));
    self.health = self.shield = 1.0f; self.range = 40.0f; self.fight = 12.0f;
    mp_bot_t b;
    mp_bot_init(&b, 0, skill, 99);
    float yaw = 0.0f;
    *eyes_at = -1;
    for (int t = 0; t < SPAN; t++) {
        w.tick = 100 + t;
        if (mode == WALKING) { body[1].vel[0] = 0.0f; body[1].vel[1] = 1.0f; }   /* 1 wu a tick: over the radar's sensitivity (0.5) */
        self.facing[0] = cosf(yaw); self.facing[1] = sinf(yaw); self.facing[2] = 0.0f;
        int rays = 8;
        mp_bot_out_t o;
        mp_bot_think(&b, &w, &self, &rays, &o);
        if (b.target_eyes && *eyes_at < 0) *eyes_at = t;
        if (o.fire) return t;
        if (turning && o.aim) {
            const float dx = o.aim_at[0] - body[0].pos[0], dy = o.aim_at[1] - body[0].pos[1];
            float d = atan2f(dy, dx) - yaw;
            while (d > 3.14159265f) d -= 6.28318531f;
            while (d < -3.14159265f) d += 6.28318531f;
            yaw += d > TURN ? TURN : d < -TURN ? -TURN : d;
        }
    }
    return -1;
}

int main(void) {
    static const float angles[] = { 0, 45, 60, 70, 80, 90, 100, 135, 180 };
    const unsigned na = sizeof(angles) / sizeof(angles[0]);
    printf("mp_bot_angle: first tick a shot is asked for (30 ticks = 1 s), target %.0f wu away, level turn %.4f rad a tick\n", (double)DIST, (double)TURN);
    for (int mode = SILENT; mode <= FIRING; mode++) {
        printf("  target %s:\n    skill      ", mode_name[mode]);
        for (unsigned a = 0; a < na; a++) printf("%6.0f", (double)angles[a]);
        printf("   (degrees off the bot's facing; 'eyes' = tick its eyes first saw it)\n");
        for (int skill = 0; skill < MP_SKILL_COUNT; skill++) {
            printf("    %-10s ", skill_name[skill]);
            for (unsigned a = 0; a < na; a++) {
                int eyes;
                const int t = first_fire(skill, mode, angles[a], 1, &eyes);
                if (t < 0) printf("%6s", "never"); else printf("%6d", t);
            }
            printf("\n");
        }
    }
    printf("  widest angle the eyes ever find a SILENT target without any turn (field of view, half angle):\n");
    for (int skill = 0; skill < MP_SKILL_COUNT; skill++) {
        float widest = -1.0f;
        for (float deg = 0.0f; deg <= 180.0f; deg += 1.0f) {
            int eyes;
            first_fire(skill, SILENT, deg, 0, &eyes);
            if (eyes >= 0) widest = deg;
        }
        printf("    %-10s sees up to %.0f degrees\n", skill_name[skill], (double)widest);
    }

    int eyes;
    /* the pins: what the numbers above mean */
    CHECK(first_fire(MP_SKILL_NORMAL, SILENT, 0.0f, 1, &eyes) >= 0, "a target dead ahead is shot");
    CHECK(first_fire(MP_SKILL_NORMAL, SILENT, 180.0f, 1, &eyes) < 0 && eyes < 0, "a silent, still target behind is never found (no eyes, no radar, no sound)");
    CHECK(first_fire(MP_SKILL_LEGENDARY, SILENT, 135.0f, 1, &eyes) < 0, "even LEGENDARY (90 degree half angle) does not see 135 degrees off");
    CHECK(first_fire(MP_SKILL_NORMAL, FIRING, 180.0f, 1, &eyes) >= 0, "a target that fires from behind is turned to and shot (radar + hearing, then the eyes)");
    printf("mp_bot_angle: %d failures\n", failures);
    return failures ? 1 : 0;
}

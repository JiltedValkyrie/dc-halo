/* Host: gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/firefight_hog_test.c -lm
 * FIREFIGHT / OUTPOST HOGDRV (Halo: DCE DEPARTURE): the bots' seat choice for the Warthog (src/firefight_hog.h): who drives, who guns, who rides, who gets out. */
#include <stdio.h>
#include <string.h>
#include "firefight_hog.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

static ffh_in_t hog(int player_role) {
    ffh_in_t in;
    memset(&in, 0, sizeof(in));
    in.player_role = (int8_t)player_role;
    in.has[0] = in.has[1] = in.has[2] = 1;
    in.usable = 1;
    return in;
}
static ffh_bot_t bot(int pref, float dist) { ffh_bot_t b = { 1, -1, (uint8_t)pref, FFB_DRIVE_NONE, 0, dist, 0, 0, 0 }; return b; }

int main(void) {
    ffh_out_t o;
    /* REEF loves to drive, KILN drives if nobody will, QUILL refuses (the roster's first three) */
    ffh_bot_t b[FFA_BOTS] = { bot(FFB_PREF_LOVES, 8), bot(FFB_PREF_IF_NOBODY, 5), bot(FFB_PREF_REFUSES, 6) };
    ffh_in_t in = hog(-1);
    ffh_assign(&in, b, &o);
    CHECK(o.bot[0].act == FFH_STAY && o.bot[1].act == FFH_STAY && o.bot[2].act == FFH_STAY, "the player on foot: nobody boards");

    in = hog(FFH_ROLE_PASSENGER);   /* the player in the passenger seat: REEF drives, QUILL guns */
    ffh_assign(&in, b, &o);
    CHECK(o.bot[0].act == FFH_BOARD && o.bot[0].role == FFH_ROLE_DRIVER, "REEF (loves) takes the wheel");
    CHECK(o.bot[2].act == FFH_BOARD && o.bot[2].role == FFH_ROLE_GUNNER, "QUILL (refuses) takes the gun");
    CHECK(o.bot[1].act == FFH_STAY && o.bot[1].role == -1, "KILN: no seat left");

    in = hog(FFH_ROLE_GUNNER);      /* the player on the gun: REEF drives, KILN rides */
    ffh_assign(&in, b, &o);
    CHECK(o.bot[0].role == FFH_ROLE_DRIVER && o.bot[1].role == FFH_ROLE_PASSENGER && o.bot[2].role == -1, "player gunner: REEF drives, the nearer of the rest rides");

    in = hog(FFH_ROLE_DRIVER);      /* the player drives: QUILL guns, KILN rides (nearer than REEF) */
    ffh_assign(&in, b, &o);
    CHECK(o.bot[2].role == FFH_ROLE_GUNNER && o.bot[1].role == FFH_ROLE_PASSENGER && o.bot[0].role == -1, "player driver: QUILL guns, KILN rides");

    /* without REEF, KILN (if nobody) drives; with only QUILL nobody drives */
    ffh_bot_t c[FFA_BOTS] = { bot(FFB_PREF_LOVES, 8), bot(FFB_PREF_IF_NOBODY, 5), bot(FFB_PREF_REFUSES, 6) };
    c[0].alive = 0;
    in = hog(FFH_ROLE_GUNNER);
    ffh_assign(&in, c, &o);
    CHECK(o.bot[1].role == FFH_ROLE_DRIVER, "no lover: KILN drives if nobody else does");
    c[1].alive = 0;
    ffh_assign(&in, c, &o);
    CHECK(o.bot[2].role != FFH_ROLE_DRIVER, "QUILL refuses the wheel unordered");
    c[2].order = FFB_DRIVE_DRIVE;
    ffh_assign(&in, c, &o);
    CHECK(o.bot[2].role == FFH_ROLE_DRIVER, "ordered to DRIVE, QUILL drives (her chat line says so)");

    /* an order sends a bot to the wheel with the player on foot (PICK_UP); nobody else boards */
    ffh_bot_t d[FFA_BOTS] = { bot(FFB_PREF_LOVES, 8), bot(FFB_PREF_IF_NOBODY, 5), bot(FFB_PREF_REFUSES, 6) };
    d[1].order = FFB_DRIVE_PICK_UP;
    in = hog(-1);
    ffh_assign(&in, d, &o);
    CHECK(o.bot[1].role == FFH_ROLE_DRIVER && o.bot[0].act == FFH_STAY && o.bot[0].role == -1 && o.bot[2].role == -1, "PICK_UP: KILN takes the wheel alone");
    d[1].order = FFB_DRIVE_NONE;
    d[0].order = FFB_DRIVE_GUNNER;
    in = hog(FFH_ROLE_PASSENGER);
    ffh_assign(&in, d, &o);
    CHECK(o.bot[0].role == FFH_ROLE_GUNNER && o.bot[1].role == FFH_ROLE_DRIVER, "REEF ordered GUNNER guns; KILN drives");

    /* seated bots: stay; the player takes the driver's seat (P1 eviction): the bot gets out; the player leaves: all out */
    ffh_bot_t e[FFA_BOTS] = { bot(FFB_PREF_LOVES, 1), bot(FFB_PREF_IF_NOBODY, 1), bot(FFB_PREF_REFUSES, 1) };
    e[0].role = FFH_ROLE_DRIVER; e[2].role = FFH_ROLE_GUNNER;
    in = hog(FFH_ROLE_PASSENGER);
    ffh_assign(&in, e, &o);
    CHECK(o.bot[0].act == FFH_STAY && o.bot[0].role == FFH_ROLE_DRIVER && o.bot[2].act == FFH_STAY && o.bot[1].role == -1, "seated bots keep their seats");
    in = hog(FFH_ROLE_DRIVER);
    ffh_assign(&in, e, &o);
    CHECK(o.bot[0].act == FFH_EXIT && o.bot[2].act == FFH_STAY, "the player takes the wheel: the bot driver gets out (9c P1)");
    in = hog(-1);
    ffh_assign(&in, e, &o);
    CHECK(o.bot[0].act == FFH_EXIT && o.bot[2].act == FFH_EXIT, "the player left: the bots follow him out");
    e[0].order = FFB_DRIVE_DRIVE;
    ffh_assign(&in, e, &o);
    CHECK(o.bot[0].act == FFH_STAY && o.bot[2].act == FFH_EXIT, "...unless ordered to DRIVE: the driver stays at the wheel");
    e[0].order = FFB_DRIVE_STOP;
    in = hog(FFH_ROLE_PASSENGER);
    ffh_assign(&in, e, &o);
    CHECK(o.driver_hold && o.bot[0].act == FFH_STAY, "STOP: the bot driver holds");
    e[0].order = FFB_DRIVE_GET_OUT;
    ffh_assign(&in, e, &o);
    CHECK(o.bot[0].act == FFH_EXIT, "GET_OUT: out");
    e[0].order = FFB_DRIVE_NONE; e[0].reviver = 1;
    ffh_assign(&in, e, &o);
    CHECK(o.bot[0].act == FFH_EXIT && o.bot[1].role != FFH_ROLE_DRIVER, "the chosen reviver leaves the wheel; KILN (if nobody) takes it only on the next check");
    e[0].reviver = 0;
    in.usable = 0;
    ffh_assign(&in, e, &o);
    CHECK(o.bot[0].act == FFH_EXIT && o.bot[2].act == FFH_EXIT && o.bot[1].act == FFH_STAY, "a dead or upside down vehicle: everyone out, nobody boards");

    /* range and a taken seat */
    ffh_bot_t f[FFA_BOTS] = { bot(FFB_PREF_LOVES, 40), bot(FFB_PREF_IF_NOBODY, 5), bot(FFB_PREF_REFUSES, 6) };
    in = hog(FFH_ROLE_PASSENGER);
    in.taken[FFH_ROLE_GUNNER] = 1;
    ffh_assign(&in, f, &o);
    CHECK(o.bot[0].role == -1 && o.bot[1].role == FFH_ROLE_DRIVER && o.bot[2].role == -1, "REEF 40 wu away does not board; a marine on the gun: QUILL stays out");

    /* OUTPOST O3: drive_skill breaks a tie of the driving rank (the higher drives, before the nearer); a GUNNER (turret_first) takes the gun before a REFUSES bot */
    ffh_bot_t g[FFA_BOTS] = { bot(FFB_PREF_LOVES, 3), bot(FFB_PREF_LOVES, 9), bot(FFB_PREF_IF_NOBODY, 4) };
    g[1].drive_skill = 3;
    in = hog(FFH_ROLE_PASSENGER);
    ffh_assign(&in, g, &o);
    CHECK(o.bot[1].role == FFH_ROLE_DRIVER && o.bot[2].role == FFH_ROLE_GUNNER && o.bot[0].role == -1, "two lovers: the DRIVER (skill 3) drives though farther; the nearer gets no seat");
    ffh_bot_t h[FFA_BOTS] = { bot(FFB_PREF_LOVES, 8), bot(FFB_PREF_IF_NOBODY, 9), bot(FFB_PREF_REFUSES, 6) };
    h[1].turret_first = 1;
    ffh_assign(&in, h, &o);
    CHECK(o.bot[1].role == FFH_ROLE_GUNNER && o.bot[2].role == -1, "KILN the GUNNER takes the gun before QUILL (refuses)");
    h[1].turret_first = 0;
    ffh_assign(&in, h, &o);
    CHECK(o.bot[2].role == FFH_ROLE_GUNNER, "without the skill: QUILL guns, as before");

    /* a rider does not leave a rolling Warthog (physics.c:1141: over 0.0667 wu a tick = 2 wu a second hurts a biped); an unusable vehicle lets it go; never longer than 5 s */
    CHECK(ffh_exit_ok(1, 0.0f, 0) && ffh_exit_ok(1, 2.0f, 0), "stopped or crawling at 2 wu/s: it may get out");
    CHECK(!ffh_exit_ok(1, 2.01f, 0) && !ffh_exit_ok(1, 12.0f, 10) && !ffh_exit_ok(1, 20.0f, 149), "rolling faster than 2 wu/s: it stays in, up to 149 ticks");
    CHECK(ffh_exit_ok(1, 20.0f, FFH_EXIT_FORCE_TICKS) && ffh_exit_ok(1, 20.0f, 4000), "after 150 ticks (5 s) it gets out whatever the speed");
    CHECK(ffh_exit_ok(0, 20.0f, 0), "a destroyed or flipped vehicle: the rider is out whatever the speed");

    printf("firefight_hog_test: %d checks, %d failures\n", checks, failures);
    if (!failures) printf("firefight_hog_test: ok\n");
    return failures ? 1 : 0;
}

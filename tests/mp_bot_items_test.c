/* tests/mp_bot_items_test.c (F15.r wiring): src/mp_bot_items.h, the bots' item rows from weapons.bin item records and the persona of a bot's name. Run by
 * tests/test_mp_engine.py MpBotItems. */
#include <stdio.h>
#include "mp_bot_items.h"
#include "mp_hud.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static wpn_item_t item(unsigned kind, unsigned weapon_kind) {
    wpn_item_t w;
    memset(&w, 0, sizeof(w));
    w.kind = (uint8_t)kind; w.weapon_kind = (uint8_t)weapon_kind;
    return w;
}

int main(void) {
    const float at[3] = { 1.0f, 2.0f, 3.0f };
    mp_item_t r;
    wpn_item_t w;

    w = item(WPN_ITEM_WEAPON, WPN_ROCKET);
    mp_bot_item_row(&r, &w, at, 1, 900, 10, 1);
    CHECK(r.kind == MP_ITEM_POWER && r.wpn == WPN_ROCKET && r.value == MP_BOT_ITEM_POWER_VALUE && r.present && r.respawn_tick == 0 && r.pos[2] == 3.0f);
    w = item(WPN_ITEM_WEAPON, WPN_SNIPER);
    mp_bot_item_row(&r, &w, at, 1, 900, 10, 1);
    CHECK(r.kind == MP_ITEM_POWER && r.wpn == WPN_SNIPER && r.value == MP_BOT_ITEM_POWER_VALUE);   /* #169 S4: a power item; only a persona that prefers it wants it (mp_bot.h mp_bot_gun_ok) */
    w = item(WPN_ITEM_WEAPON, WPN_PLASMA_RIFLE);
    mp_bot_item_row(&r, &w, at, 1, 900, 10, 1);
    CHECK(r.kind == MP_ITEM_WEAPON && r.wpn == WPN_PLASMA_RIFLE && r.value == MP_BOT_ITEM_WEAPON_VALUE);   /* #230: a heat gun bots fire, wanted */
    w = item(WPN_ITEM_WEAPON, WPN_SHOTGUN);
    mp_bot_item_row(&r, &w, at, 1, 900, 10, 1);
    CHECK(r.kind == MP_ITEM_WEAPON && r.wpn == WPN_SHOTGUN && r.value == MP_BOT_ITEM_WEAPON_VALUE);
    w = item(WPN_ITEM_POWERUP, 0);   /* active camouflage */
    mp_bot_item_row(&r, &w, at, 1, 900, 10, 1);
    CHECK(r.kind == MP_ITEM_POWER && r.wpn == MP_PREF_NONE && r.value == MP_BOT_ITEM_POWER_VALUE);
    w = item(WPN_ITEM_SHIELD, 0);    /* over shield */
    mp_bot_item_row(&r, &w, at, 1, 900, 10, 1);
    CHECK(r.kind == MP_ITEM_POWER && r.value == MP_BOT_ITEM_POWER_VALUE);
    w = item(WPN_ITEM_HEALTH, 0);
    mp_bot_item_row(&r, &w, at, 1, 900, 10, 1);
    CHECK(r.kind == MP_ITEM_HEALTH && r.value == 0 && r.present);   /* the retreat finds it by kind */
    w = item(WPN_ITEM_GRENADE, 0);
    mp_bot_item_row(&r, &w, at, 1, 900, 10, 1);
    CHECK(r.kind == MP_ITEM_WEAPON && r.value == 0 && r.wpn == MP_PREF_NONE);
    w = item(WPN_ITEM_AMMO, WPN_RIFLE);
    mp_bot_item_row(&r, &w, at, 1, 900, 10, 1);
    CHECK(r.kind == MP_ITEM_AMMO && r.wpn == WPN_RIFLE && r.value == 0);   /* wanted only by a low bot of that gun (mp_bot_ammo_wanted) */
    mp_bot_item_row(&r, NULL, at, 1, 900, 10, 1);   /* no record: never wanted */
    CHECK(r.value == 0 && r.kind == MP_ITEM_WEAPON);

    /* the gate: weapons and power at 0, health packs listed as before */
    w = item(WPN_ITEM_WEAPON, WPN_ROCKET);
    mp_bot_item_row(&r, &w, at, 1, 900, 10, 0);
    CHECK(r.value == 0 && r.kind == MP_ITEM_POWER);
    w = item(WPN_ITEM_HEALTH, 0);
    mp_bot_item_row(&r, &w, at, 1, 900, 10, 0);
    CHECK(r.kind == MP_ITEM_HEALTH && r.present);

    /* a taken spot: back at its next period tick (game_time % period == 0) */
    w = item(WPN_ITEM_WEAPON, WPN_ROCKET);
    mp_bot_item_row(&r, &w, at, 0, 2700, 100, 1);
    CHECK(!r.present && r.respawn_tick == 2700);
    mp_bot_item_row(&r, &w, at, 0, 2700, 2700, 1);
    CHECK(r.respawn_tick == 5400);
    mp_bot_item_row(&r, &w, at, 0, 0, 100, 1);
    CHECK(r.respawn_tick == 0);

    /* the persona is the name's row, Zealot .. Grunt = mp_bot_persona_row 0 .. 13 (#169 S0) */
    CHECK(MP_BOT_NAME_ROWS == MP_PERSONA_COUNT);
    for (unsigned k = 0; k < MP_BOT_NAME_ROWS; k++) {
        CHECK(mp_bot_persona_of(mp_hud_bot_names[k], mp_hud_bot_names, MP_BOT_NAME_ROWS) == k);
        CHECK(mp_bot_persona_row(k) != NULL);
    }
    CHECK(mp_bot_persona_of("Spartan", mp_hud_bot_names, MP_BOT_NAME_ROWS) == MP_PERSONA_NONE);
    CHECK(mp_bot_persona_of(NULL, mp_hud_bot_names, MP_BOT_NAME_ROWS) == MP_PERSONA_NONE);
    /* Team Slayer: every bot gets a row, no two the same */
    static mp_game_t g;
    memset(&g, 0, sizeof(g));
    g.v.teams = 1; g.count = 8;
    for (int p = 0; p < 8; p++) g.p[p].team = (int8_t)(p & 1);
    unsigned seen = 0;
    for (int p = 1; p < 8; p++) {
        const uint8_t k = mp_bot_persona_of(mp_hud_name(&g, p), mp_hud_bot_names, MP_BOT_NAME_ROWS);
        CHECK(k < MP_PERSONA_COUNT && !(seen >> k & 1u));
        seen |= 1u << k;
    }
    CHECK(seen == 0x7Fu);
    /* #169 S0: with the match's draw the seven bots are seven different personas of the 14, as drawn */
    mp_hud_bot_draw(&g, 0x1234567u);
    seen = 0;
    unsigned want = 0;
    for (unsigned k = 0; k < 7; k++) want |= 1u << mp_hud_bot_row(&g, k);
    for (int p = 1; p < 8; p++) {
        const uint8_t k = mp_bot_persona_of(mp_hud_name(&g, p), mp_hud_bot_names, MP_BOT_NAME_ROWS);
        CHECK(k < MP_PERSONA_COUNT && !(seen >> k & 1u));
        seen |= 1u << k;
    }
    CHECK(seen == want);

    /* F15.camo: only the active camouflage (powerup type 3) is a bot's to take; the touch is mp_bot_items_touch's (1 wu in 2D, 0.62 wu in height) */
    w = item(WPN_ITEM_POWERUP, 0); w.powerup = 3;
    CHECK(mp_bot_item_is_camo(&w));
    w.powerup = 1;
    CHECK(!mp_bot_item_is_camo(&w));                       /* double speed */
    w = item(WPN_ITEM_SHIELD, 0);
    CHECK(!mp_bot_item_is_camo(&w) && !mp_bot_item_is_camo(NULL));
    w = item(WPN_ITEM_HEALTH, 0);
    CHECK(!mp_bot_item_is_camo(&w));
    {
        const float feet[3] = { 10.0f, 20.0f, 5.0f };
        const float on[3] = { 10.5f, 20.5f, 5.3f }, far2d[3] = { 11.2f, 20.0f, 5.0f }, above[3] = { 10.0f, 20.0f, 5.7f }, edge[3] = { 11.0f, 20.0f, 5.62f };
        CHECK(mp_bot_item_reach(feet, on));
        CHECK(!mp_bot_item_reach(feet, far2d));            /* 1.2 wu away */
        CHECK(!mp_bot_item_reach(feet, above));            /* the floor above: not touched (Parity 2026-11-03) */
        CHECK(mp_bot_item_reach(feet, edge));              /* exactly the radius and the height: touched */
    }

    printf("mp_bot_items: %d failures\n", failures);
    return failures != 0;
}

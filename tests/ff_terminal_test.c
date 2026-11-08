/* src/ff_terminal.h: the BUY TERMINAL's rules (FIREFIGHT / OUTPOST, Halo: DCE DEPARTURE). Host test: tests/test_ff_terminal.py. */
#include <stdio.h>
#include "ff_terminal.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    /* the BALANCE: the saved SUPPLY first, then the run's crates; short = nothing changes */
    uint32_t saved = 30, spent = 0;
    CHECK(fft_balance(saved, 25, spent) == 55, "balance = saved + crates");
    CHECK(fft_spend(&saved, 25, &spent, 40) && saved == 0 && spent == 10, "40 = 30 saved + 10 crates");
    CHECK(fft_balance(saved, 25, spent) == 15, "15 left");
    CHECK(!fft_spend(&saved, 25, &spent, 20) && saved == 0 && spent == 10, "short: nothing spent");

    /* row states and the offered rows */
    CHECK(fft_row_state(10, FFT_COST_SNIPER, 0, 0) == FFT_SHORT && fft_row_state(100, FFT_COST_SNIPER, 0, 0) == FFT_OK, "short / ok");
    CHECK(fft_row_state(100, 1, 1, 0) == FFT_OWNED && fft_row_state(100, 1, 0, 1) == FFT_LIMIT, "owned, limit");
    uint8_t rows[FFT_ROWS_MAX];
    CHECK(fft_rows(FFT_TAB_WEAPONS, (1u << WPN_SHOTGUN) | (1u << WPN_ROCKET), 0, rows) == 2 && fft_weapons[rows[0]].item == WPN_SHOTGUN && fft_weapons[rows[1]].item == WPN_ROCKET, "weapons in tier order");
    CHECK(fft_rows(FFT_TAB_VEHICLES, 0, 1u << FFT_V_GHOST, rows) == 1 && fft_vehicles[rows[0]].cost == FFT_COST_GHOST, "the Ghost only");

    /* #80 GEAR: both rows every run; ADRENALINE stops at FFT_ADRENALINE_MAX bought; OVERSHIELD refuses while charged; short and ok otherwise */
    CHECK(fft_rows(FFT_TAB_GEAR, 0, 0, rows) == 2 && fft_gear[rows[0]].item == FFT_G_ADRENALINE && fft_gear[rows[1]].item == FFT_G_OVERSHIELD, "gear rows");
    CHECK(FFT_COST_ADRENALINE == 250 && FFT_COST_OVERSHIELD == 150 && FFT_ADRENALINE_MAX == 3 && FFT_TABS == 3, "her numbers");
    CHECK(fft_gear_state(249, FFT_COST_ADRENALINE, FFT_G_ADRENALINE, 0, 0) == FFT_SHORT && fft_gear_state(250, FFT_COST_ADRENALINE, FFT_G_ADRENALINE, 0, 0) == FFT_OK, "adrenaline short / ok");
    CHECK(fft_gear_state(999, FFT_COST_ADRENALINE, FFT_G_ADRENALINE, 2, 0) == FFT_OK && fft_gear_state(999, FFT_COST_ADRENALINE, FFT_G_ADRENALINE, 3, 0) == FFT_MAX, "the third is the last, then MAX with money");
    CHECK(fft_gear_state(999, FFT_COST_ADRENALINE, FFT_G_ADRENALINE, 0, 1) == FFT_OK, "a charged shield does not stop ADRENALINE");
    CHECK(fft_gear_state(999, FFT_COST_OVERSHIELD, FFT_G_OVERSHIELD, 3, 1) == FFT_CHARGED && fft_gear_state(149, FFT_COST_OVERSHIELD, FFT_G_OVERSHIELD, 3, 0) == FFT_SHORT && fft_gear_state(150, FFT_COST_OVERSHIELD, FFT_G_OVERSHIELD, 3, 0) == FFT_OK, "overshield charged / short / ok");
    uint32_t sv = 400, lsp = 0;   /* two buys: 250 saved first, then 150 of the saved rest; nothing is taken when short */
    CHECK(fft_spend(&sv, 0, &lsp, FFT_COST_ADRENALINE) && sv == 150 && fft_spend(&sv, 0, &lsp, FFT_COST_OVERSHIELD) && sv == 0 && !fft_spend(&sv, 0, &lsp, 1), "spends");
    /* #117: the charges held (bought + EASY's free - used), the hold that keeps him DOWNED, the get-up on the action key */
    CHECK(FFT_ADRENALINE_FREE_EASY == 1, "EASY: one free");
    CHECK(fft_adrenaline_held(0, 1, 0) == 1 && fft_adrenaline_held(3, 1, 0) == 4 && fft_adrenaline_held(3, 1, 4) == 0 && fft_adrenaline_held(0, 0, 0) == 0 && fft_adrenaline_held(1, 0, 3) == 0, "held: bought + free - used, never under 0");
    CHECK(fft_gear_state(999, FFT_COST_ADRENALINE, FFT_G_ADRENALINE, 2, 0) == FFT_OK, "the free one is not a bought one: the max counts bought only");
    CHECK(fft_adrenaline_hold(1, 0) && !fft_adrenaline_hold(0, 0) && !fft_adrenaline_hold(3, 1), "hold: a charge, not blocked");
    CHECK(fft_adrenaline_use(1, 1, 0, 1) && !fft_adrenaline_use(1, 1, 0, 0) && !fft_adrenaline_use(0, 1, 0, 1) && !fft_adrenaline_use(1, 0, 0, 1) && !fft_adrenaline_use(1, 1, 1, 1), "use: downed + charge + press, not blocked");
    {   /* presses while down: each one a charge, never more than held; blocked burns none */
        unsigned used = 0; int blocked = 1;
        for (int k = 0; k < 10; k++) if (fft_adrenaline_use(1, fft_adrenaline_held(3, 1, used), blocked, 1)) used++;
        CHECK(used == 0, "blocked: 0 of 4 charges burnt");
        blocked = 0;
        for (int k = 0; k < 10; k++) if (fft_adrenaline_use(1, fft_adrenaline_held(3, 1, used), blocked, 1)) used++;
        CHECK(used == 4, "open: exactly the 3 bought + 1 free");
    }
    /* L / LEFT go back a tab, R / RIGHT forward, wrapping over three */
    fft_t g = { 0 };
    fft_open(&g, 0); fft_input(&g, 0, 2);
    CHECK(fft_input(&g, INPUT_TAB_PREV, 2) == FFT_ACT_MOVE && g.tab == FFT_TAB_GEAR, "L from WEAPONS wraps to GEAR");
    fft_input(&g, 0, 2);
    CHECK(fft_input(&g, INPUT_TAB_NEXT, 2) == FFT_ACT_MOVE && g.tab == FFT_TAB_WEAPONS, "R from GEAR wraps to WEAPONS");

    /* the menu: A buys, B closes, a tab switch resets the row, UP wraps */
    fft_t t = { 0 };
    fft_open(&t, 1);
    CHECK(t.paused && fft_input(&t, INPUT_ACCEPT, 3) == FFT_ACT_NONE, "a held A at the open is no press");
    CHECK(fft_input(&t, 0, 3) == FFT_ACT_NONE && fft_input(&t, INPUT_UP, 3) == FFT_ACT_MOVE && t.row == 2, "UP wraps");
    CHECK(fft_input(&t, 0, 3) == FFT_ACT_NONE && fft_input(&t, INPUT_ACCEPT, 3) == FFT_ACT_BUY, "A buys");
    CHECK(fft_input(&t, INPUT_TAB_NEXT, 3) == FFT_ACT_MOVE && t.tab == FFT_TAB_VEHICLES && t.row == 0, "R: the other tab, first row");
    CHECK(fft_input(&t, INPUT_BACK, 3) == FFT_ACT_CLOSE, "B closes");

    /* START closes, never buys (the review 2026-10-27: the pad's START arrives as INPUT_ACCEPT; fft_menu_bits makes it BACK); A and Enter still buy */
    fft_t u = { 0 };
    fft_open(&u, 1);
    fft_input(&u, 0, 3);
    CHECK(fft_input(&u, fft_menu_bits(INPUT_ACCEPT, 1), 3) == FFT_ACT_CLOSE, "START (ACCEPT + the pad's START down) = close");
    fft_open(&u, 1);
    fft_input(&u, 0, 3);
    CHECK(fft_input(&u, fft_menu_bits(INPUT_ACCEPT, 0), 3) == FFT_ACT_BUY, "A = buy");
    CHECK(fft_menu_bits(INPUT_UP | INPUT_ACCEPT, 1) == (INPUT_UP | INPUT_BACK) && fft_menu_bits(INPUT_DOWN, 0) == INPUT_DOWN, "only ACCEPT turns into BACK");

    /* the marker and the pause: between waves only; the reach: on foot within 1 wu */
    CHECK(fft_between_waves(1, 0) && fft_between_waves(0, 1) && !fft_between_waves(0, 0), "between waves");
    const float term[3] = { 0.0f, 0.0f, 0.0f }, near[3] = { 0.9f, 0.0f, 0.1f }, far[3] = { 1.1f, 0.0f, 0.0f };
    CHECK(fft_in_reach(term, near, 1) && !fft_in_reach(term, near, 0) && !fft_in_reach(term, far, 1), "1 wu, on foot");
    CHECK(FFT_USE_R == 1.0f && FFT_ALPHA == 0.8f, "her numbers");

    if (failures) return 1;
    printf("ff_terminal_test: ok\n");
    return 0;
}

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

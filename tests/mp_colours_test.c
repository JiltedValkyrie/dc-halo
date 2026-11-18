/* tests/mp_colours_test.c (F15.c, Option B): src/mp_colours.h against OpenCE game/game_engine.c:7319-7346, "saved games/player_profile.c":199-219 / :328-343
 * and networking/network_server_manager.c:4443-4480. Run by tests/test_mp_colours.py. */
#include <stdio.h>
#include "mp_colours.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b) ((a) - (b) < 1e-5f && (b) - (a) < 1e-5f)

typedef struct { const float *v; unsigned n, at; } seq_t;
static float seq(void *user) { seq_t *s = (seq_t *)user; const float x = s->v[s->at % s->n]; s->at++; return x; }

int main(void) {
    float rgb[3];
    /* teams: red / blue from the globals, the profile row ignored */
    mp_change_colour(1, 0, MP_COLOUR_SAGE, rgb);
    CHECK(rgb[0] == 1.0f && rgb[1] == 0.0f && rgb[2] == 0.0f);
    mp_change_colour(1, 1, MP_COLOUR_SAGE, rgb);
    CHECK(rgb[0] == 0.0f && rgb[1] == 0.0f && rgb[2] == 1.0f);
    /* free for all: the profile row's colour, 8 bits a channel */
    mp_change_colour(0, 0, MP_COLOUR_MAROON, rgb);
    CHECK(NEAR(rgb[0], 0x9D / 255.0f) && NEAR(rgb[1], 0x0B / 255.0f) && NEAR(rgb[2], 0x0E / 255.0f));
    mp_change_colour(0, 1, 3, rgb);   /* Blue 0201E3 */
    CHECK(NEAR(rgb[0], 2 / 255.0f) && NEAR(rgb[1], 1 / 255.0f) && NEAR(rgb[2], 0xE3 / 255.0f));
    mp_change_colour(0, 0, 200, rgb);   /* clamped to the last row, Salmon F5999E */
    CHECK(NEAR(rgb[0], 0xF5 / 255.0f) && NEAR(rgb[2], 0x9E / 255.0f));
    CHECK(mp_profile_colours[0] == 0x00FFFFFFu && mp_profile_colours[17] == 0x00F5999Eu && mp_profile_colours[13] == 0x00006401u);

    /* the bots: Scholar's list by persona (Zealot Maroon, Ultra White, Ranger Sage, Bravo Orange, Echo Pink, Kilo Yellow, Tango Purple) */
    static const unsigned want[14] = { 16, 0, 13, 2, 7, 12, 8, 15, 6, 5, 4, 1, 3, 11 };   /* #169 S0 rows, then #426 (her 11-17): Knuckles red, Tails yellow, Sonic blue, Amy pink; the displaced Asmonbald orange, Belladonna teal, Hazuki tan */
    unsigned seen = 0;
    for (unsigned k = 0; k < 14; k++) { CHECK(mp_bot_colour_row(k) == want[k]); CHECK(!(seen >> want[k] & 1u)); seen |= 1u << want[k]; }
    CHECK(mp_bot_colour_row(14) == MP_COLOUR_WHITE);

    /* the human: a good colour (0..2) not taken; White taken by Ultra: Black or Red */
    const float lo[] = { 0.0f }, hi[] = { 0.99f }, mid[] = { 0.5f }, two[] = { 0.0f, 0.5f };
    seq_t s = { two, 2, 0 };
    uint32_t used = 1u << 16 | 1u << 0 | 1u << 13;
    CHECK(mp_unique_colour(used, seq, &s) == MP_COLOUR_BLACK && s.at == 2);   /* White taken, the next roll Black */
    s = (seq_t){ hi, 1, 0 };
    CHECK(mp_unique_colour(used, seq, &s) == MP_COLOUR_RED && s.at == 1);
    s = (seq_t){ lo, 1, 0 };
    CHECK(mp_unique_colour(1u << 0, seq, &s) == 0 && s.at == MP_UNIQUE_COLOUR_TRIES);   /* always row 0, taken: 64 tries, the last pick stands */
    s = (seq_t){ mid, 1, 0 };
    CHECK(mp_unique_colour(0x7u, seq, &s) == 8u && s.at == MP_GOOD_COLOUR_TRIES + 1u);   /* the 3 good rows taken: 10 tries, then rows 0..16 (0.5 x 17 = 8) */
    s = (seq_t){ lo, 1, 0 };
    CHECK(mp_unique_colour(0, seq, &s) == MP_COLOUR_WHITE && s.at == 1);   /* no bots: White on the first roll */

    printf("mp_colours: %d failures\n", failures);
    return failures != 0;
}

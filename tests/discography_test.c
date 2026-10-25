/* Host test of src/discography.h and src/discog_player.h (DISCOGRAPHY): the table, the arena music table, PLAY ALL, next / back, the loop modes, the end of the sequence.
 * gcc -std=c11 -Wall -Wextra -Werror -I src tests/discography_test.c -o t && ./t */
#include <stdio.h>
#include <string.h>
#include "discog_player.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static void all_present(uint8_t *present) { memset(present, 1, DISCOG_MAX_TRACKS); }

int main(void) {
    uint8_t present[DISCOG_MAX_TRACKS];
    all_present(present);

    /* the table: two albums, nine tracks, exact spellings */
    CHECK(DISCOG_ALBUMS == 2 && discog_total() == DISCOG_TRACKS);
    CHECK(strcmp(discog_albums[0].name, "HALO") == 0 && strcmp(discog_albums[0].artist, "Marty O'Donnell") == 0 && discog_albums[0].count == 7);
    CHECK(strcmp(discog_albums[1].name, "DC EVOLVED") == 0 && discog_albums[1].count == 3);
    CHECK(strcmp(discog_track(DISCOG_T_SVET)->title, "Svet Sinteze") == 0 && strcmp(discog_artist(DISCOG_T_SVET), "Jilted Valkyrie") == 0);
    CHECK(strcmp(discog_track(DISCOG_T_NO_GOD)->title, "No God Amongst Men") == 0 && strcmp(discog_artist(DISCOG_T_NO_GOD), "X@GrimfelOfficial") == 0);
    CHECK(strcmp(discog_track(DISCOG_T_ANNIH8TION)->title, "AnniH8tion") == 0 && strcmp(discog_track(DISCOG_T_ANNIH8TION)->subtitle, "(Terminus Arena Song)") == 0);
    CHECK(strcmp(discog_artist(DISCOG_T_ANNIH8TION), "X@GrimfelOfficial") == 0 && strcmp(discog_artist(DISCOG_T_TITLE), "Marty O'Donnell") == 0);
    CHECK(strcmp(discog_track(DISCOG_T_CREDITS)->title, "CREDITS") == 0 && strcmp(discog_track(DISCOG_T_TITLE)->path, "/cd/music.dat") == 0);
    for (int f = 0; f < discog_total(); f++) {
        int a, t;
        CHECK(discog_unflat(f, &a, &t) == 0 && discog_flat(a, t) == f);
        CHECK(discog_track(f)->title[0] && discog_track(f)->path[0] == '/' && discog_track(f)->path[1] == 'c');
        for (int g = f + 1; g < discog_total(); g++) CHECK(strcmp(discog_track(f)->path, discog_track(g)->path) != 0);
    }
    CHECK(discog_flat(0, 7) == -1 && discog_flat(2, 0) == -1 && discog_flat(-1, 0) == -1 && discog_track(discog_total()) == 0 && discog_track(-1) == 0);
    CHECK(discog_campaign_tag(DISCOG_T_SVET) == DISCOG_TAG_SVET && discog_campaign_tag(DISCOG_T_ANNIH8TION) == DISCOG_TAG_ANNIH8TION
          && discog_campaign_tag(DISCOG_T_NO_GOD) == DISCOG_TAG_NO_GOD && discog_campaign_tag(DISCOG_T_TITLE) == 0 && discog_campaign_tag(99) == 0);

    /* FIREFIGHT music: PURGATORY waves 1-10 Svet Sinteze; TERMINUS waves 1-9 AnniH8tion, wave 10 No God Amongst Men; past 10 the last entry; bad arena -1 */
    for (int w = 1; w <= 10; w++) CHECK(discog_arena_track(DISCOG_ARENA_PURGATORY, w) == DISCOG_T_SVET);
    for (int w = 1; w <= 9; w++) CHECK(discog_arena_track(DISCOG_ARENA_TERMINUS, w) == DISCOG_T_ANNIH8TION);
    CHECK(discog_arena_track(DISCOG_ARENA_TERMINUS, 10) == DISCOG_T_NO_GOD && discog_arena_track(DISCOG_ARENA_TERMINUS, 25) == DISCOG_T_NO_GOD);
    CHECK(discog_arena_track(DISCOG_ARENA_TERMINUS, 0) == DISCOG_T_ANNIH8TION && discog_arena_track(DISCOG_ARENA_PURGATORY, -3) == DISCOG_T_SVET);
    CHECK(discog_arena_track(-1, 1) == -1 && discog_arena_track(DISCOG_ARENAS, 1) == -1);
    for (int a = 0; a < DISCOG_ARENAS; a++)
        for (int w = 1; w <= DISCOG_ARENA_WAVES; w++) CHECK(discog_campaign_tag(discog_arena_track(a, w)) != 0);   /* every arena track has a campaign copy */

    /* PLAY ALL walks both albums in order, then stops under LOOP OFF (the last track waits paused at 0:00) */
    discog_player_t p;
    discog_player_init(&p);
    CHECK(!p.active && p.loop == DP_LOOP_OFF && !discog_looping_one(&p));   /* loop is off by default */
    CHECK(discog_play_all(&p, present) == 0 && p.active && p.flat == 0 && p.scope == -1 && p.serial == 1 && !p.paused);
    for (int f = 1; f < discog_total(); f++) {
        discog_player_tick(&p, present, 5000, 90000, 0);
        CHECK(p.pos_ms == 5000 && p.len_ms == 90000 && p.flat == f - 1);
        discog_player_tick(&p, present, 90000, 90000, 1);   /* ended */
        CHECK(p.flat == f && p.pos_ms == 0 && !p.paused);
    }
    const uint32_t serial_before = p.serial;
    discog_player_tick(&p, present, 90000, 90000, 1);   /* the last track ends */
    CHECK(p.flat == discog_total() - 1 && p.paused && p.serial == serial_before + 1 && p.active);

    /* LOOP ALL wraps; NEXT wraps only under LOOP ALL */
    discog_loop_all(&p);
    CHECK(p.loop == DP_LOOP_ALL && !discog_looping_one(&p));
    p.paused = 0;
    discog_player_tick(&p, present, 90000, 90000, 1);
    CHECK(p.flat == 0 && !p.paused);
    discog_loop_all(&p);
    CHECK(p.loop == DP_LOOP_OFF);
    discog_play(&p, present, -1, discog_total() - 1);
    CHECK(discog_next(&p, present) == -1 && p.flat == discog_total() - 1);
    p.loop = DP_LOOP_ALL;
    CHECK(discog_next(&p, present) == 0);

    /* LOOP 1: the host loops by itself; an end report restarts the same track; the loops exclude each other */
    discog_play(&p, present, -1, DISCOG_T_SVET);
    discog_loop_one(&p);
    CHECK(p.loop == DP_LOOP_ONE && discog_looping_one(&p));
    discog_loop_all(&p);
    CHECK(p.loop == DP_LOOP_ALL && !discog_looping_one(&p));
    discog_loop_one(&p);
    discog_loop_one(&p);
    CHECK(p.loop == DP_LOOP_OFF);
    discog_loop_one(&p);
    const uint32_t s1 = p.serial;
    discog_player_tick(&p, present, 1, 1, 1);
    CHECK(p.flat == DISCOG_T_SVET && p.serial == s1 + 1);
    p.loop = DP_LOOP_OFF;

    /* an album's track walks that album only */
    discog_play(&p, present, 1, DISCOG_T_SVET);
    CHECK(p.scope == 1 && discog_next(&p, present) == DISCOG_T_NO_GOD && discog_next(&p, present) == DISCOG_T_ANNIH8TION && discog_next(&p, present) == -1);
    p.loop = DP_LOOP_ALL;
    CHECK(discog_next(&p, present) == DISCOG_T_SVET);   /* wraps inside the album, not to HALO */
    p.loop = DP_LOOP_OFF;
    discog_play(&p, present, 0, DISCOG_T_H2_THEME);
    CHECK(discog_next(&p, present) == -1);   /* the HALO album ends at its last track, the next flat number is another album's */
    present[DISCOG_T_H2_THEME] = 0;   /* locked: not probed, so not present */
    discog_play(&p, present, 0, DISCOG_T_CREDITS);
    CHECK(discog_next(&p, present) == -1);
    CHECK(discog_unlocked(DISCOG_T_CREDITS, 0) && !discog_unlocked(DISCOG_T_H2_THEME, 0) && !discog_unlocked(DISCOG_T_H2_THEME, 2 | 4) && discog_unlocked(DISCOG_T_H2_THEME, 1) && discog_unlocked(DISCOG_T_H2_THEME, 1 | 4));
    CHECK(!discog_unlocked(-1, 1) && !discog_unlocked(DISCOG_TRACKS, 1));
    {   /* the page's rows with the theme locked: the HALO album lists the six tracks it listed before, and a disc with only the theme file lists no HALO row until it is unlocked */
        int flats[DISCOG_MAX_TRACKS];
        CHECK(dp_album_rows(present, 0, flats) == 6 && flats[5] == DISCOG_T_CREDITS);
        present[DISCOG_T_H2_THEME] = 1;
        CHECK(dp_album_rows(present, 0, flats) == 7 && flats[6] == DISCOG_T_H2_THEME);
        present[DISCOG_T_H2_THEME] = 0;
    }
    all_present(present);

    /* BACK: after 3 s the same track from the start, else the one before; the first restarts; LOOP ALL wraps to the last */
    discog_play(&p, present, -1, DISCOG_T_NIGHT);
    p.pos_ms = 3001;
    CHECK(discog_back(&p, present) == DISCOG_T_NIGHT && p.pos_ms == 0);
    p.pos_ms = 3000;
    CHECK(discog_back(&p, present) == DISCOG_T_OPENING);
    discog_play(&p, present, -1, 0);
    p.pos_ms = 100;
    CHECK(discog_back(&p, present) == 0);
    p.loop = DP_LOOP_ALL;
    CHECK(discog_back(&p, present) == discog_total() - 1);
    p.loop = DP_LOOP_OFF;

    /* pause: toggles, a pause survives next and back, an end report while paused changes nothing */
    discog_play(&p, present, -1, 0);
    discog_toggle_pause(&p);
    CHECK(p.paused);
    discog_next(&p, present);
    CHECK(p.paused && p.flat == 1);
    discog_player_tick(&p, present, 9, 9, 1);
    CHECK(p.flat == 1);
    discog_toggle_pause(&p);
    CHECK(!p.paused);
    discog_stop(&p);
    CHECK(!p.active && discog_next(&p, present) == -1 && discog_back(&p, present) == -1);
    discog_toggle_pause(&p);
    CHECK(!p.paused);

    /* tracks missing from the disc are skipped everywhere */
    uint8_t some[DISCOG_MAX_TRACKS];
    memset(some, 0, sizeof(some));
    some[DISCOG_T_TITLE] = 1;
    some[DISCOG_T_SVET] = 1;
    some[DISCOG_T_ANNIH8TION] = 1;
    CHECK(discog_play(&p, some, -1, DISCOG_T_NIGHT) == -1);
    CHECK(discog_play_all(&p, some) == 0 && p.flat == DISCOG_T_TITLE);
    CHECK(discog_next(&p, some) == DISCOG_T_SVET && discog_next(&p, some) == DISCOG_T_ANNIH8TION && discog_next(&p, some) == -1);
    CHECK(discog_back(&p, some) == DISCOG_T_SVET);   /* at 0 ms: the one before, skipping the absent tracks between */
    CHECK(discog_back(&p, some) == DISCOG_T_TITLE);
    memset(some, 0, sizeof(some));
    some[DISCOG_T_ANNIH8TION] = 1;
    CHECK(discog_play_all(&p, some) == 0 && p.flat == DISCOG_T_ANNIH8TION);
    memset(some, 0, sizeof(some));
    CHECK(discog_play_all(&p, some) == -1);

    /* the time text */
    char t[16];
    discog_time_text(0, t, sizeof(t));
    CHECK(strcmp(t, "0:00") == 0);
    discog_time_text(196240, t, sizeof(t));
    CHECK(strcmp(t, "3:16") == 0);
    discog_time_text(59999, t, sizeof(t));
    CHECK(strcmp(t, "0:59") == 0);
    discog_time_text(3600000, t, sizeof(t));
    CHECK(strcmp(t, "60:00") == 0);

    if (failures) { printf("discography_test: %d failures\n", failures); return 1; }
    printf("discography_test: ok\n");
    return 0;
}

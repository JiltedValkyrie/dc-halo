/* Host test of src/discography.h and src/discog_player.h (DISCOGRAPHY): the table, the fight music rule, PLAY ALL, next / back, the loop modes, the end of the sequence,
 * the fight copies (discog_fight_ms, discog_source: a CD-R disc without the stream files). With an argument, the path of a fight index (tools/assets/outpost_music.py
 * fight_index): prints "fight <loop tag> <ms> <source>" per track with a fight copy, its stream file missing (tests/test_discography.py reads them).
 * gcc -std=c11 -Wall -Wextra -Werror -I src tests/discography_test.c -o t && ./t [index] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef DCE_DISC_GATE
#define DCE_DISC_GATE 1   /* the fight copies are the CD-R discs' (src/discography.h) */
#endif
#include "discog_player.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static void all_present(uint8_t *present) { memset(present, 1, DISCOG_MAX_TRACKS); }

/* a DCDL v4 index of one sound and one loop row at `at` (an odd offset: the reader takes no alignment) */
static size_t put_index(uint8_t *at, uint32_t sound, uint32_t loop, uint32_t samples, uint16_t rate) {
    const uint32_t head[6] = { 0x4C444344u, 4u, 1u, 1u, 32u, 24u };   /* "DCDL" little endian */
    uint8_t entry[32] = { 0 }, row[24] = { 0 };
    memcpy(entry, &sound, 4);
    memcpy(entry + 12, &samples, 4);
    memcpy(entry + 16, &rate, 2);
    const uint32_t none = 0xFFFFFFFFu;
    memcpy(row, &loop, 4);
    memcpy(row + 4, &none, 4);
    memcpy(row + 8, &sound, 4);
    memcpy(row + 12, &none, 4);
    memcpy(at, head, 24);
    memcpy(at + 24, entry, 32);
    memcpy(at + 56, row, 24);
    memset(at + 80, 0xFF, 8);   /* its alternate row: none */
    return 88;
}

int main(int argc, char **argv) {
    if (argc > 1) {   /* the index the build writes: each track's source on a disc without the stream files */
        FILE *f = fopen(argv[1], "rb");
        if (!f) return 2;
        static uint8_t data[4097];
        const size_t n = fread(data + 1, 1, 4096, f);   /* +1: an odd address */
        fclose(f);
        for (int t = 0; t < discog_total(); t++) {
            if (!discog_campaign_tag(t)) continue;
            uint32_t ms = 0;
            const int src = discog_source(0, 0, discog_campaign_tag(t), data + 1, n, &ms);
            printf("fight %04x %u %d\n", (unsigned)discog_campaign_tag(t), (unsigned)ms, src);
        }
        return 0;
    }
    uint8_t present[DISCOG_MAX_TRACKS];
    all_present(present);

    /* the table: three albums, twelve tracks, exact spellings (her ruling 2026-10-27: Svet Sinteze and AnniH8tion are gone, her four OUTPOST songs came) */
    CHECK(DISCOG_ALBUMS == 2 && discog_total() == DISCOG_TRACKS && DISCOG_TRACKS == 12);
    CHECK(strcmp(discog_albums[0].name, "HALO") == 0 && strcmp(discog_albums[0].artist, "Marty O'Donnell") == 0 && discog_albums[0].count == 7);
    CHECK(strcmp(discog_albums[1].name, "DC EVOLVED") == 0 && discog_albums[1].count == 5 && discog_albums[1].artist[0] == 0);   /* one album: her four songs, then the Grimfel song last */
    CHECK(strcmp(discog_track(DISCOG_T_NO_GOD)->title, "No God Amongst Men") == 0 && strcmp(discog_artist(DISCOG_T_NO_GOD), "Grimfel") == 0 && DISCOG_T_NO_GOD == DISCOG_T_ROOM + 4);
    CHECK(strcmp(discog_track(DISCOG_T_ROOM)->title, "A ROOM WITH A DOOR") == 0 && strcmp(discog_track(DISCOG_T_HOLD)->title, "HOLD THE DOOR") == 0);
    CHECK(strcmp(discog_track(DISCOG_T_WELD)->title, "THE WELD GIVES WAY") == 0 && strcmp(discog_track(DISCOG_T_WATCH)->title, "THE LONG WATCH") == 0);
    CHECK(strcmp(discog_artist(DISCOG_T_HOLD), "Jilted Valkyrie") == 0 && strcmp(discog_artist(DISCOG_T_TITLE), "Marty O'Donnell") == 0);
    for (int f = 0; f < discog_total(); f++) CHECK(discog_track(f)->subtitle[0] == 0);   /* no credit line on any track: the artist name is the line */
    for (int f = DISCOG_T_ROOM; f <= DISCOG_T_WATCH; f++) CHECK(strcmp(discog_artist(f), "Jilted Valkyrie") == 0);
    CHECK(strcmp(discog_track(DISCOG_T_ROOM)->path, "/cd/dce_outpost_opening.dcm") == 0 && strcmp(discog_track(DISCOG_T_WATCH)->path, "/cd/dce_outpost_endtheme.dcm") == 0);
    CHECK(strcmp(discog_track(DISCOG_T_HOLD)->path, "/cd/dce_outpost_covenant.dcm") == 0 && strcmp(discog_track(DISCOG_T_WELD)->path, "/cd/dce_outpost_flood.dcm") == 0);
    CHECK(strcmp(discog_track(DISCOG_T_CREDITS)->title, "CREDITS") == 0 && strcmp(discog_track(DISCOG_T_TITLE)->path, "/cd/music.dat") == 0);
    for (int f = 0; f < discog_total(); f++) {
        int a, t;
        CHECK(discog_unflat(f, &a, &t) == 0 && discog_flat(a, t) == f);
        CHECK(discog_track(f)->title[0] && discog_track(f)->path[0] == '/' && discog_track(f)->path[1] == 'c');
        for (int g = f + 1; g < discog_total(); g++) CHECK(strcmp(discog_track(f)->path, discog_track(g)->path) != 0);
    }
    CHECK(discog_flat(0, 7) == -1 && discog_flat(3, 0) == -1 && discog_flat(-1, 0) == -1 && discog_track(discog_total()) == 0 && discog_track(-1) == 0);
    CHECK(discog_flat(1, 0) == DISCOG_T_ROOM && discog_flat(1, 4) == DISCOG_T_NO_GOD);
    CHECK(discog_campaign_tag(DISCOG_T_NO_GOD) == DISCOG_TAG_NO_GOD && discog_campaign_tag(DISCOG_T_HOLD) == DISCOG_TAG_COVENANT && discog_campaign_tag(DISCOG_T_WELD) == DISCOG_TAG_FLOOD
          && discog_campaign_tag(DISCOG_T_ROOM) == 0 && discog_campaign_tag(DISCOG_T_WATCH) == 0 && discog_campaign_tag(DISCOG_T_TITLE) == 0 && discog_campaign_tag(99) == 0);
    CHECK(DISCOG_TAG_NO_GOD == 0xFFF2u && DISCOG_TAG_COVENANT == 0xFFF4u && DISCOG_TAG_FLOOD == 0xFFF5u && DISCOG_TAG_QUARANTINE == 0xFFF6u);   /* tools/assets/outpost_music.py FIGHT_LOOPS */

    /* FIREFIGHT music (her ruling 2026-10-27): the side's song every wave, on any arena; TERMINUS No God Amongst Men from wave 8 (and the endless waves), whatever the side;
     * the sides in firefight_waves.h FF_SIDE_* order (FLOOD, COVENANT, QUARANTINE); a side that does not exist: 0 */
    CHECK(DISCOG_SIDE_FLOOD == 0 && DISCOG_SIDE_COVENANT == 1 && DISCOG_SIDE_QUARANTINE == 2 && DISCOG_SIDES == 3 && DISCOG_NO_GOD_WAVE == 8);
    for (int w = -1; w <= 30; w++) {
        CHECK(discog_fight_tag(DISCOG_SIDE_COVENANT, 0, w) == DISCOG_TAG_COVENANT);
        CHECK(discog_fight_tag(DISCOG_SIDE_FLOOD, 0, w) == DISCOG_TAG_FLOOD);
        CHECK(discog_fight_tag(DISCOG_SIDE_QUARANTINE, 0, w) == DISCOG_TAG_QUARANTINE);
        for (int side = 0; side < DISCOG_SIDES; side++)
            CHECK(discog_fight_tag(side, 1, w) == (w >= 8 ? DISCOG_TAG_NO_GOD : discog_fight_tag(side, 0, w)));
    }
    CHECK(discog_fight_tag(-1, 0, 1) == 0 && discog_fight_tag(DISCOG_SIDES, 1, 9) == 0);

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
    discog_play(&p, present, -1, DISCOG_T_HOLD);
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
    CHECK(p.flat == DISCOG_T_HOLD && p.serial == s1 + 1);
    p.loop = DP_LOOP_OFF;

    /* an album's track walks that album only */
    discog_play(&p, present, 1, DISCOG_T_ROOM);
    CHECK(p.scope == 1 && discog_next(&p, present) == DISCOG_T_HOLD && discog_next(&p, present) == DISCOG_T_WELD && discog_next(&p, present) == DISCOG_T_WATCH && discog_next(&p, present) == DISCOG_T_NO_GOD && discog_next(&p, present) == -1);
    p.loop = DP_LOOP_ALL;
    CHECK(discog_next(&p, present) == DISCOG_T_ROOM);   /* wraps inside the album, not to HALO */
    p.loop = DP_LOOP_OFF;
    discog_play(&p, present, 1, DISCOG_T_NO_GOD);
    CHECK(p.scope == 1 && discog_next(&p, present) == -1);   /* DC EVOLVED: the Grimfel song is its last track */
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
    some[DISCOG_T_NO_GOD] = 1;
    some[DISCOG_T_WELD] = 1;
    CHECK(discog_play(&p, some, -1, DISCOG_T_NIGHT) == -1);
    CHECK(discog_play_all(&p, some) == 0 && p.flat == DISCOG_T_TITLE);
    CHECK(discog_next(&p, some) == DISCOG_T_WELD && discog_next(&p, some) == DISCOG_T_NO_GOD && discog_next(&p, some) == -1);
    CHECK(discog_back(&p, some) == DISCOG_T_WELD);   /* at 0 ms: the one before, skipping the absent tracks between */
    CHECK(discog_back(&p, some) == DISCOG_T_TITLE);
    memset(some, 0, sizeof(some));
    some[DISCOG_T_WATCH] = 1;
    CHECK(discog_play_all(&p, some) == 0 && p.flat == DISCOG_T_WATCH);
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

    /* the fight copies: one pass of the loop row's sound (dialogue.c duration, rounded up), read from any address */
    CHECK(discog_campaign_tag(DISCOG_T_HOLD) == DISCOG_TAG_COVENANT && discog_campaign_tag(DISCOG_T_WELD) == DISCOG_TAG_FLOOD && discog_campaign_tag(DISCOG_T_NO_GOD) == DISCOG_TAG_NO_GOD);
    for (int f = 0; f < discog_total(); f++) CHECK(!discog_campaign_tag(f) || f == DISCOG_T_HOLD || f == DISCOG_T_WELD || f == DISCOG_T_NO_GOD);
    {
        static uint8_t buf[128];
        const size_t n = put_index(buf + 1, 0xFFE4u, DISCOG_TAG_COVENANT, 32000u * 180u + 1u, 32000);
        CHECK(discog_fight_ms(buf + 1, n, DISCOG_TAG_COVENANT) == 180001u);
        CHECK(discog_fight_ms(buf + 1, n, DISCOG_TAG_FLOOD) == 0u);       /* no such row */
        CHECK(discog_fight_ms(buf + 1, 79, DISCOG_TAG_COVENANT) == 0u);    /* cut inside the loop rows */
        CHECK(discog_fight_ms(NULL, 0, DISCOG_TAG_COVENANT) == 0u && discog_fight_ms(buf + 1, n, 0) == 0u);
        uint32_t ms = 7;
        /* a gdrom disc: no stream file, the copy plays; the emulator / GDemu disc: the stream file wins; no index: not listed */
        CHECK(discog_source(0, 0, DISCOG_TAG_COVENANT, buf + 1, n, &ms) == DISCOG_SRC_FIGHT && ms == 180001u);
        CHECK(discog_source(1, 196240, DISCOG_TAG_COVENANT, buf + 1, n, &ms) == DISCOG_SRC_STREAM && ms == 196240u);
        CHECK(discog_source(0, 0, DISCOG_TAG_COVENANT, NULL, 0, &ms) == DISCOG_SRC_NONE && ms == 0u);
        CHECK(discog_source(0, 0, 0, buf + 1, n, &ms) == DISCOG_SRC_NONE);   /* a track with no fight copy */
        buf[1] = 'X';
        CHECK(discog_fight_ms(buf + 1, n, DISCOG_TAG_COVENANT) == 0u);    /* not a DCDL index */
        buf[1] = 'D';
        uint32_t v = 3;
        memcpy(buf + 5, &v, 4);
        CHECK(discog_fight_ms(buf + 1, n, DISCOG_TAG_COVENANT) == 0u);    /* another version */
    }

    if (failures) { printf("discography_test: %d failures\n", failures); return 1; }
    printf("discography_test: ok\n");
    return 0;
}

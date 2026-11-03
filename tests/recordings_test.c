/* F-THEATRE slice 2: the seen bits, the rows, the save bytes, the main row and its cursor */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "settings.h"
#include "theatre.h"

int main(void) {
    static menu_t m, back;
    uint8_t blob[SETTINGS_SIZE];
    menu_init(&m);
    assert(menu_main_rows(&m) == MAIN_ROWS);
    assert(menu_main_shown_row_of(&m, MAIN_RECORDINGS) < 0);
    /* a10's handover has no row; a10 x10 row 0; the two X70s also give the roll */
    assert(recording_mark(0, 0, 3) == 0);
    assert(recording_mark(0, 0, 0) == 1u);
    assert(recording_mark(0, 9, 0) == (1u << 26 | 1u << RECORDING_CREDITS));
    assert(recording_mark(0, 9, 1) == (1u << RECORDING_LEGENDARY | 1u << RECORDING_CREDITS));
    assert(recording_mark(0, 9, 2) == 1u << 23);
    for (int i = 0; i < RECORDINGS; i++) for (int j = 0; j < i; j++)
        assert(recordings[i].map != recordings[j].map || recordings[i].scene != recordings[j].scene);
    /* the row after OUTPOST, by id: the cursor stays on its row when the list grows */
    m.main_row = menu_main_row_of(MAIN_SETTINGS);
    m.page = PAGE_MAIN;
    m.played = 1u;
    assert(menu_main_rows(&m) == MAIN_ROWS + 1);
    assert(menu_main_shown_row_of(&m, MAIN_RECORDINGS) == menu_main_shown_row_of(&m, MAIN_FIREFIGHT) + 1);
    menu_update(&m, 0, 0);
    assert(menu_main_id(&m, m.main_row) == MAIN_SETTINGS);
    /* hidden over a game */
    m.campaign_active = 1;
    assert(menu_main_shown_row_of(&m, MAIN_RECORDINGS) < 0);
    m.campaign_active = 0;
    /* the LEGENDARY row is absent until seen, the roll keeps its row after it */
    assert(menu_recording_rows(&m) == RECORDINGS - 1);
    assert(menu_recording_id(&m, RECORDING_LEGENDARY) == RECORDING_CREDITS);
    m.played |= 1u << RECORDING_LEGENDARY;
    assert(menu_recording_rows(&m) == RECORDINGS);
    assert(menu_recording_id(&m, RECORDING_LEGENDARY) == RECORDING_LEGENDARY);
    /* the save: bytes 330-333 little endian */
    m.played = 0x12345678u & RECORDING_MASK;
    settings_pack(&m, blob);
    assert(blob[330] == 0x78 && blob[331] == 0x56 && blob[332] == 0x34 && blob[333] == (0x12 & (RECORDING_MASK >> 24)));
    menu_init(&back);
    assert(settings_unpack(&back, blob, SETTINGS_SIZE) == 0);
    assert(back.played == m.played);
    /* an older save: none seen */
    menu_init(&back);
    assert(settings_unpack(&back, blob, 328) == 0);
    assert(back.played == 0);
    /* junk above the 29 rows drops */
    blob[333] = 0xff;
    assert(settings_unpack(&back, blob, SETTINGS_SIZE) == 0);
    assert(!(back.played & ~RECORDING_MASK));
    puts("recordings_test: ok");
    return 0;
}

/* #439: the state half of src/crash_screen.c on the host (the page and the handlers are the SH-4's, under _arch_dreamcast): the last 8 console rows (oldest first, trailing newline cut,
 * 46 characters kept), the crumb's cut at 46 and its RAM / VRAM, the scene fields. The test includes the source to read its statics. */
#include <stdio.h>
#include <string.h>
#include "../src/crash_screen.c"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("crash_screen_test: FAIL %s (line %d)\n", #c, __LINE__); fails++; } } while (0)

int main(void) {
    char row[80];
    for (unsigned i = 0; i < 11; i++) { snprintf(row, sizeof(row), "ROW %u\n", i); crash_log_row(row); }
    CHECK(cs_row_next == 11u);
    for (unsigned k = 0; k < CS_ROWS; k++) {   /* the page draws cs_rows[(next + k) & 7], k = 0 the oldest: rows 3..10 */
        snprintf(row, sizeof(row), "ROW %u", 3u + k);
        CHECK(strcmp(cs_rows[(cs_row_next + k) & (CS_ROWS - 1u)], row) == 0);
    }
    crash_log_row("\n");   /* an empty row, a NULL: nothing queued */
    crash_log_row(NULL);
    CHECK(cs_row_next == 11u);
    memset(row, 'X', sizeof(row)); row[79] = 0;
    crash_log_row(row);
    CHECK(strlen(cs_rows[11u & (CS_ROWS - 1u)]) == CS_COLS);   /* cut at the page width */
    crash_crumb("SWAP 1 UNLOAD OLD SET a10_space_and_a_very_long_name_past_the_limit", 1234u, 567u);
    CHECK(strlen(cs_crumb) == CS_COLS && strncmp(cs_crumb, "SWAP 1 UNLOAD OLD SET a10_space", 31) == 0);
    CHECK(cs_crumb_ram == 1234u && cs_crumb_vram == 567u);
    crash_crumb(NULL, 0, 0);
    CHECK(cs_crumb[0] == 0);
    crash_scene_tick(2u, 111330u);
    crash_scene_event(7u, 0xdeadbeefu);
    CHECK(cs_scene_at[0] == 2u && cs_scene_at[1] == 111330u && cs_scene_at[2] == 7u && cs_scene_at[3] == 0xdeadbeefu);
    if (fails) return 1;
    printf("crash_screen_test: ok\n");
    return 0;
}

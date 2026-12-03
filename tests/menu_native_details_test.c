/* #489: the joined lobby keeps the host's game through each page update (python3 -m unittest tests.test_menu_native_details) */
#include <stdio.h>
#include "net/menu_native_details.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main(void) {
    /* b32 join: settings arrive (probe pending, profile 0), the probe ends with only the host listed (BAD_ROSTER), our player
     * registers (MISSING_CAPABILITY), the host changes a rule (revision, same profile): shown on every redraw */
    const int updates[] = { -OPENCE_CONTENT_OK, -OPENCE_CONTENT_BAD_ROSTER, -OPENCE_CONTENT_MISSING_CAPABILITY, -OPENCE_CONTENT_BAD_ROSTER, -OPENCE_CONTENT_OK };
    for (unsigned i = 0; i < sizeof updates / sizeof updates[0]; i++) CHECK(menu_native_details_shown(3, updates[i]));
    /* no map named yet, or one the content check refuses: hidden */
    CHECK(!menu_native_details_shown(-1, -OPENCE_CONTENT_OK));
    CHECK(!menu_native_details_shown(3, -OPENCE_CONTENT_BAD_MAP));
    CHECK(!menu_native_details_shown(3, -OPENCE_CONTENT_BAD_RULES));
    CHECK(!menu_native_details_shown(3, -OPENCE_CONTENT_BAD_SIDECAR));
    CHECK(!menu_native_details_shown(3, -OPENCE_CONTENT_BAD_STATE));
    /* the reason split (Lead 12-03): only a roster still settling says WAIT_PLAYER; a bad state shows nothing of the host's game */
    CHECK(menu_native_waits_player(-OPENCE_CONTENT_BAD_ROSTER));
    CHECK(!menu_native_waits_player(-OPENCE_CONTENT_BAD_STATE));
    CHECK(!menu_native_waits_player(-OPENCE_CONTENT_OK));
    CHECK(!menu_native_waits_player(-OPENCE_CONTENT_MISSING_CAPABILITY));
    /* the host tag (her words 2026-12-03; Delta list.md hosting: official / dedicated / player): official is a [C] dedicated server; none or other: no tag */
    CHECK(menu_native_host_tag(CP_HOST_OFFICIAL) == MENU_HOST_TAG_DEDICATED);
    CHECK(menu_native_host_tag(CP_HOST_DEDICATED) == MENU_HOST_TAG_DEDICATED);
    CHECK(menu_native_host_tag(CP_HOST_PLAYER) == MENU_HOST_TAG_PLAYER);
    CHECK(menu_native_host_tag(CP_HOST_NONE) == MENU_HOST_TAG_NONE);
    CHECK(menu_native_host_tag(CP_HOST_OTHER) == MENU_HOST_TAG_NONE);
    CHECK(menu_native_host_tag(200) == MENU_HOST_TAG_NONE);
    /* C7: the countdown line (packet 7 seconds, -1 none: a pause sends -1; a stop sends nothing, so 2 s without one clears it) */
    CHECK(menu_native_starts_in(-1, 0, 0) == 0);
    CHECK(menu_native_starts_in(0, 0, 0) == 0);
    CHECK(menu_native_starts_in(30, 1000, 1000) == 30);
    CHECK(menu_native_starts_in(30, 1000, 3000) == 30);
    CHECK(menu_native_starts_in(30, 1000, 3001) == 0);
    CHECK(menu_native_starts_in(5, 0xFFFFFF00u, 0x100u) == 5);   /* the clock wraps: age 512 ms */
    CHECK(menu_native_starts_in(300, 0, 0) == 255);
    printf("menu_native_details: %d failures\n", failures);
    return failures != 0;
}

/* The modem table and the official pin (the disc file through a mock hook; fake invite). */
#include "crossplay_official.h"
#include "crossplay_modem_limits.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static const char disc_pins[] = "0123456789abcdef0123456789abcdef00112233445566778899aabbccddeeff\tOfficial Test\n";
size_t crossplay_platform_pins(char *out, size_t cap) {
    const size_t n = sizeof disc_pins - 1u < cap ? sizeof disc_pins - 1u : cap;
    memcpy(out, disc_pins, n);
    return n;
}
int main(void) {
    assert(!crossplay_official_exists()); /* nothing until the disc file is read */
    crossplay_official_load();
    /* Identity is the key hash, never a name; another key does not match. */
    assert(crossplay_official_exists());
    assert(crossplay_official_is("0123456789abcdef0123456789abcdefffffffffffffffffffffffffffffffff"));
    assert(!crossplay_official_is("1123456789abcdef0123456789abcdef00112233445566778899aabbccddeeff"));
    assert(!crossplay_official_is("") && !crossplay_official_is(NULL) && !crossplay_official_is("0123456789abcdef0123456789abcdef"));
    assert(strlen(crossplay_official_get(0)->name) <= CROSSPLAY_OFFICIAL_NAME_MAX);
    /* Public rows: refused however light. */
    /* Official: within limits, on foot on a vehicle map. */
    assert(crossplay_modem_judge(2, 2, "bloodgulch", 0) == CROSSPLAY_MODEM_VEHICLES);
    assert(crossplay_modem_judge(2, 2, "hangemhigh", 0) == CROSSPLAY_MODEM_OK);
    /* The verdicts the list page words (src/menu_draw.c): too many slots, another mode than Slayer. */
    assert(crossplay_modem_judge(CROSSPLAY_MODEM_MAX_PLAYERS + 1u, 2, "hangemhigh", 0) == CROSSPLAY_MODEM_PLAYERS);
    assert(crossplay_modem_judge(2, 1, "hangemhigh", 0) == CROSSPLAY_MODEM_MODE);
    assert(crossplay_modem_judge(2, 2, "bloodgulch", 1) == CROSSPLAY_MODEM_OK);   /* vehicles known off: after admission */
    puts("PASS");
    return 0;
}

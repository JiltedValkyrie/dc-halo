/* The modem table and the official pin. */
#define CROSSPLAY_OFFICIAL_INVITE "0123456789abcdef0123456789abcdef00112233445566778899aabbccddeeff"
#include "crossplay_official.h"
#include "crossplay_modem_limits.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    /* Identity is the key hash, never a name; another key does not match. */
    assert(crossplay_official_exists());
    assert(crossplay_official_is("0123456789abcdef0123456789abcdefffffffffffffffffffffffffffffffff"));
    assert(!crossplay_official_is("1123456789abcdef0123456789abcdef00112233445566778899aabbccddeeff"));
    assert(!crossplay_official_is("") && !crossplay_official_is(NULL) && !crossplay_official_is("0123456789abcdef0123456789abcdef"));
    assert(sizeof CROSSPLAY_OFFICIAL_NAME <= 33);
    /* Public rows: refused however light. */
    assert(crossplay_modem_row(0, 2, 2, "hangemhigh") == CROSSPLAY_MODEM_HOST);
    /* Official: within limits, on foot on a vehicle map. */
    assert(crossplay_modem_row(1, 2, 2, "bloodgulch") == CROSSPLAY_MODEM_OK);
    assert(crossplay_modem_row(1, 3, 2, "bloodgulch") == CROSSPLAY_MODEM_PLAYERS);
    assert(crossplay_modem_row(1, 2, 1, "bloodgulch") == CROSSPLAY_MODEM_MODE);
    assert(crossplay_modem_judge(2, 2, "bloodgulch", 0) == CROSSPLAY_MODEM_VEHICLES);
    assert(crossplay_modem_judge(2, 2, "hangemhigh", 0) == CROSSPLAY_MODEM_OK);
    for (unsigned v = CROSSPLAY_MODEM_PLAYERS; v <= CROSSPLAY_MODEM_HOST; v++) assert(crossplay_modem_reason(v)[0]);
    assert(!crossplay_modem_reason(CROSSPLAY_MODEM_OK)[0]);
    puts("PASS");
    return 0;
}

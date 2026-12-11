/* The connect check (tests/test_net_version.py): src/net/mp_data_kos.c as the MP ELF builds it. Links with no disc, thread or file call at all, so it cannot read the disc.
 * A second image's version value is refused by the real HELLO rule (NET_R_BUILD), and a host's map value that is not ours is the guest's NET_R_MAP (mp_lobby.h's compare). */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "mp_data.h"
#include "net_version.h"
#include "version.h"
#include "map_mp.h"

static const char *shown = "Halo: DCE 0.5.5+7.abc1234";
const char *halo_version_long(void) { return shown; }

int main(void) {
    mp_data_result_t r = { 0, 0, 1 };
    assert(mp_data_poll(&r) == -1);                       /* no request */
    assert(mp_data_begin(-2) == -1 && mp_data_begin(MP_DATA_NET_MAPS) == -1);
    assert(mp_data_begin(MP_DATA_PACK_FIRST) == -1 && mp_data_map_crc(MP_DATA_PACK_FIRST) == 0u);   /* #589: a Map Pack row this disc lacks (no /cd here) */
    assert(mp_data_begin(-1) == 0);
    assert(mp_data_begin(0) == -1);                       /* one at a time */
    assert(mp_data_poll(&r) == 1 && !r.error && !r.map_crc);   /* the next poll */
    const uint32_t ours = r.build;
    assert(ours == mp_data_build());
    assert(mp_data_begin(0) == 0);
    mp_data_cancel();
    assert(mp_data_poll(&r) == -1);                       /* a cancelled request has no answer */
    assert(mp_data_begin(1) == 0 && mp_data_poll(&r) == 1 && r.map_crc == mp_data_map_crc(1));
    assert(mp_data_map_crc(0) != mp_data_map_crc(1));
    printf("build %08lx\n", (unsigned long)ours);
    for (unsigned i = 0; i < MAP_MP_COUNT; i++)
        printf("map %u %s %08lx\n", i, map_mp(MAP_MP_FIRST + i)->folder, (unsigned long)mp_data_map_crc((int)i));

    /* Another image: another version value, another map value */
    shown = "Halo: DCE 0.5.5+8.abc1234";
    const uint32_t other = mp_data_build();
    assert(other != ours);
    const uint32_t other_map = mp_data_map_crc(0);
    shown = "Halo: DCE 0.5.5+7.abc1234";
    assert(other_map != mp_data_map_crc(0));

    /* The real host rule: HELLO with the other value is refused as a different build, and ours is taken */
    net_session_t host;
    net_session_init(&host, NET_ROLE_HOST, 0, ours, 0, 0, 0);
    uint8_t hello[NET_HELLO_BYTES] = { host.proto }, reply[256];
    unsigned reply_len = 0;
    net_put32(hello + 2, other);
    assert(net_host_join_request(&host, 1, sizeof hello, hello, sizeof hello, 1, 1, 0, 0, reply, &reply_len) == NET_RX_CONTROL);
    assert(host.state == NET_S_WAITING && reply_len && reply[reply_len - NET_REASON_BYTES] == NET_R_BUILD);
    net_put32(hello + 2, ours);
    net_host_join_request(&host, 1, sizeof hello, hello, sizeof hello, 1, 1, 0, 0, reply, &reply_len);
    assert(host.state == NET_S_JOINED);
    puts("net_version PASS");
    return 0;
}

/* src/net_lan_beacon.h: the LOCAL (LAN) beacon's wire and the list (F-DC-HOST-BBA-LIST). */
#include <stdio.h>
#include <string.h>
#include "net_lan_beacon.h"
static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static lan_beacon_t sample(uint16_t port, const char *name) {
    lan_beacon_t b; memset(&b, 0, sizeof b);
    b.build = 0x01020304u; b.map_crc = 0xA1B2C3D4u; b.port = port; b.map = 3; b.mode = 1; b.score = 15; b.players = 2; b.capacity = 4; b.flags = 3u;
    strncpy(b.name, name, NET_NAME_LEN);
    return b;
}
int main(void) {
    uint8_t w[LAN_BEACON_BYTES + 8];
    lan_beacon_t b = sample(5150, "SPARTAN"), o;
    /* wire: 33 bytes, magic first, fields where the header says */
    CHECK(lan_beacon_encode(w, &b) == 33u && LAN_BEACON_BYTES == 33u);
    CHECK(!memcmp(w, "HLB1", 4) && w[4] == 1 && w[5] == 3 && w[6] == 1 && w[7] == 15 && w[8] == 2 && w[9] == 4 && w[10] == 3);
    CHECK(w[11] == (5150 & 255) && w[12] == (5150 >> 8) && w[13] == 4 && w[16] == 1 && w[17] == 0xD4 && w[20] == 0xA1 && !memcmp(w + 21, "SPARTAN", 8));
    CHECK(lan_beacon_decode(&o, w, 33) && o.build == b.build && o.map_crc == b.map_crc && o.port == 5150 && o.map == 3 && o.mode == 1 && o.score == 15 && o.players == 2 && o.capacity == 4 && o.flags == 3u && !strcmp(o.name, "SPARTAN"));
    /* any other datagram is refused whole: wrong size, magic, version, or nonsense fields */
    CHECK(!lan_beacon_decode(&o, w, 32) && !lan_beacon_decode(&o, w, 34) && !lan_beacon_decode(&o, w, 0));
    uint8_t x[LAN_BEACON_BYTES];
    memcpy(x, w, 33); x[0] = 'X'; CHECK(!lan_beacon_decode(&o, x, 33));
    memcpy(x, w, 33); x[4] = 2; CHECK(!lan_beacon_decode(&o, x, 33));
    memcpy(x, w, 33); x[11] = x[12] = 0; CHECK(!lan_beacon_decode(&o, x, 33));          /* no port */
    memcpy(x, w, 33); x[9] = 0; CHECK(!lan_beacon_decode(&o, x, 33));                    /* capacity 0 */
    memcpy(x, w, 33); x[9] = NET_MAX_HUMANS + 1; CHECK(!lan_beacon_decode(&o, x, 33));
    memcpy(x, w, 33); x[8] = 0; CHECK(!lan_beacon_decode(&o, x, 33));                    /* nobody in a lobby with a host */
    memcpy(x, w, 33); x[8] = 5; CHECK(!lan_beacon_decode(&o, x, 33));                    /* more than it takes */
    memcpy(x, w, 33); memset(x + 21, 'Z', 12); CHECK(lan_beacon_decode(&o, x, 33) && strlen(o.name) <= NET_NAME_MAX);   /* a name with no terminator reads terminated */
    memcpy(x, w, 33); x[21] = 0x07; CHECK(lan_beacon_decode(&o, x, 33) && o.name[0] == '?');          /* a control byte never reaches the font */
    /* the list */
    lan_list_t l; memset(&l, 0, sizeof l);
    b = sample(5150, "A"); CHECK(lan_list_note(&l, 0xC0A80164u, &b, 1000) == 0 && l.revision == 1);
    CHECK(lan_list_note(&l, 0xC0A80164u, &b, 2000) == 0 && l.revision == 1);             /* the same beacon again: the same row, nothing changed, no redraw */
    b.players = 3; CHECK(lan_list_note(&l, 0xC0A80164u, &b, 2500) == 0 && l.revision == 2);   /* a player came: the row moves, still one row */
    b = sample(5150, "B"); CHECK(lan_list_note(&l, 0xC0A80165u, &b, 3000) == 1);        /* another console */
    b = sample(5160, "C"); CHECK(lan_list_note(&l, 0xC0A80164u, &b, 3000) == 2);        /* the same console on another port is another match */
    CHECK(lan_list_expire(&l, 3400) == 3);
    CHECK(lan_list_expire(&l, 2500 + LAN_BEACON_EXPIRE_MS + 1) == 2 && !l.row[0].used && l.row[1].used);   /* A heard last at 2500: gone; B and C at 3000 stay */
    CHECK(lan_list_expire(&l, 3000 + LAN_BEACON_EXPIRE_MS + 1) == 0);
    /* a ninth host replaces the oldest, never writes past the table */
    memset(&l, 0, sizeof l);
    for (unsigned i = 0; i < LAN_BEACON_ROWS; i++) { b = sample(5150, "H"); CHECK(lan_list_note(&l, 100u + i, &b, 1000u + i) == i); }
    b = sample(5150, "N"); CHECK(lan_list_note(&l, 900u, &b, 5000) == 0 && l.row[0].ip == 900u && l.row[1].ip == 101u);
    /* the clock wraps */
    memset(&l, 0, sizeof l); b = sample(5150, "W");
    lan_list_note(&l, 1u, &b, 0xFFFFFF00u); CHECK(lan_list_expire(&l, 0x00000100u) == 1);   /* 0x200 ms later across the wrap */
    CHECK(lan_list_expire(&l, 0xFFFFFF00u + LAN_BEACON_EXPIRE_MS + 1) == 0);
    printf("lan_beacon: %d failures\n", failures);
    return failures != 0;
}

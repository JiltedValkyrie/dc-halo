/* The legacy game-protocol wire as OUR session codec has it, printed as facts for tests/test_delta_wire.py to compare with the sizes and numbers Chupathingy's
 * source says (tests/delta_wire_ref.py). No network, no transport: the real opence_session.c, fed frames by hand. Lines:
 *   REQ <name> <kind> <payload bytes>          what opence_session_prepare builds (frame size less the 2 length bytes, the 1 flag byte and the 1 kind byte)
 *   JOIN <layout> <frame bytes> <version word at tail offset or -1> <tail zero bytes>   the join request of each layout
 *   RECORD <layout> <settings record bytes>
 *   DEC <kind> <payload sizes the session takes, 0..300>   in the phase the packet belongs to
 *   CONST fragment <bytes>                     the settings fragment's data bytes (the payload is 6 more)
 * A frame is: u16 big endian (length << 4 | 12), 1, payload, kind (length counts all of it). */
#include "net/opence_session.h"
#include <stdio.h>
#include <string.h>

static void layout_set(opence_session_t *s, unsigned layout) {
    /* 32: v32 (needs DCE_CHUPATHINGY), 41: legacy, 42: the DCE fork, 43 / 44: Chupathingy's Delta layouts */
    if (layout == 41) s->legacy = 1;
    if (layout == 43 || layout == 44) s->delta_version = (uint8_t)layout, s->legacy = 1;
    if (layout == 32) s->network_version = 32;
}
static int fresh(opence_session_t *s, unsigned layout) {
    const uint8_t token[16] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
    if (!opence_session_init(s, "DCE", "Spike", token)) return 0;
    layout_set(s, layout);
    return 1;
}
static void req(const char *name, opence_session_t *s, unsigned request) {
    uint8_t out[600];
    size_t n = opence_session_prepare(s, request, out, sizeof out);
    printf("REQ %s %u %zu\n", name, n ? out[n - 1] : 0u, n ? n - 4 : 0);
}
static void request_sizes(unsigned layout) {
    opence_session_t s;
    uint8_t out[600];
    if (!fresh(&s, layout)) return;
    size_t n = opence_session_prepare(&s, OPENCE_REQUEST_JOIN, out, sizeof out);
    unsigned at = 0, zeros = 0;
    if (n) {   /* the payload starts at frame byte 3; the base is 0x70, the tail after it */
        const uint8_t *tail = out + 3 + 0x70;
        size_t tail_n = n - 4 - 0x70;
        for (size_t i = 0; i < tail_n; i++) zeros += tail[i] == 0;
        at = 0xffffu;
        for (size_t i = 0; i + 1 < tail_n; i++) if (tail[i] || tail[i + 1]) { at = (unsigned)i; break; }
    }
    printf("JOIN %u %zu %d %u\n", layout, n, at == 0xffffu ? -1 : (int)at, zeros);
    printf("RECORD %u %u\n", layout, opence_session_settings_size(&s));
    if (layout != 41) return;
    /* the other requests, one at a time, each in the state it is allowed in */
    fresh(&s, layout); s.phase = OPENCE_ADMITTED; req("settings", &s, OPENCE_REQUEST_SETTINGS);
    fresh(&s, layout); s.phase = OPENCE_LOBBY; s.settings_valid = 1; s.settings_bytes = (uint16_t)opence_session_settings_size(&s);
    s.settings.map_rules[156] = 2; s.revision = 1; s.machine = 1; req("player", &s, OPENCE_REQUEST_PLAYER);
    fresh(&s, layout); s.phase = OPENCE_LOBBY; s.settings_valid = 1; s.settings_bytes = (uint16_t)opence_session_settings_size(&s);
    s.revision = s.content_revision = 1; req("precache", &s, OPENCE_REQUEST_PRECACHE);
    s.prepared = 0; s.precached = 1; req("start", &s, OPENCE_REQUEST_START);
    s.prepared = 0; s.phase = OPENCE_LOADING; s.loaded_revision = 1; req("loaded", &s, OPENCE_REQUEST_LOADED);
    fresh(&s, layout); s.phase = OPENCE_LOBBY; req("exit", &s, OPENCE_REQUEST_EXIT);
}
/* one packet of `kind` with a payload of n bytes into a fresh session in `phase`: 1 when the session takes it */
static int takes(unsigned layout, unsigned phase, unsigned kind, unsigned n) {
    opence_session_t s;
    uint8_t frame[4100] = { 0 };
    size_t used = 0;
    opence_session_event_t e;
    if (!fresh(&s, layout)) return 0;
    s.phase = (uint8_t)phase;
    if (phase == OPENCE_LOBBY) { s.settings_valid = 1; s.settings_bytes = (uint16_t)opence_session_settings_size(&s); }
    unsigned total = n + 4;
    frame[0] = (uint8_t)((total << 4 | 12) >> 8); frame[1] = (uint8_t)(total << 4 | 12); frame[2] = 1; frame[total - 1] = (uint8_t)kind;
    int r = opence_session_feed(&s, frame, total, &used, &e);
    return r > 0;
}
static void decode_sizes(unsigned layout, unsigned kind, unsigned phase) {
    printf("DEC %u", kind);
    for (unsigned n = 0; n <= 300; n++) if (takes(layout, phase, kind, n)) printf(" %u", n);
    printf("\n");
}
int main(void) {
    const unsigned layouts[] = { 41, 42, 43, 44
#if defined(DCE_CHUPATHINGY) && DCE_CHUPATHINGY
        , 32
#endif
    };
    for (unsigned i = 0; i < sizeof layouts / sizeof layouts[0]; i++) request_sizes(layouts[i]);
    decode_sizes(41, 4, OPENCE_JOINING);
    decode_sizes(41, 5, OPENCE_ADMITTED);
    decode_sizes(41, 7, OPENCE_LOBBY);
    decode_sizes(41, 8, OPENCE_LOBBY);
    decode_sizes(41, 9, OPENCE_LOBBY);
    decode_sizes(41, 10, OPENCE_LOBBY);
    printf("CONST fragment %u frame_max %u\n", OPENCE_SESSION_FRAGMENT_BYTES, OPENCE_SESSION_FRAME_MAX);
    return 0;
}

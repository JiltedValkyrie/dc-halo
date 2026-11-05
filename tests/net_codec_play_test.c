/* Upstream INPUT/SNAP codecs over the unchanged v1 control wire and net_play.
 * Synthetic state only: no level, player physics, renderer or gameplay proof. */
#include <stdio.h>
#include "net_play.h"
#include "net_input.h"
#include "net_snap.h"
#include "net_mock.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static net_play_t host, guest;
static net_input_guest_t inputs;
static net_input_host_t received;
static net_snap_guest_t snapshots;
static unsigned input_count, snapshot_count;
static uint32_t host_tick;
static net_snap_player_t view[2];

static void receive_input(void *user, int kind, const uint8_t *b, unsigned n) {
    (void)user;
    net_input_t in;
    CHECK(kind == NET_K_INPUT && n == NET_INPUT_BYTES);
    if (net_input_get(&in, b, n)) input_count += (unsigned)net_input_host_take(&received, &in, 1, (int32_t)host_tick);
}

static void receive_snapshot(void *user, int kind, const uint8_t *b, unsigned n) {
    (void)user;
    uint32_t tick;
    CHECK(kind == NET_K_SNAP && n == 78);
    if (net_snap_take(&snapshots, b, n, &tick) != 2) return;
    for (unsigned i = 0; i < 2; i++) CHECK(net_snap_get_player(&view[i], b, i));
    CHECK(view[0].player == 0 && view[1].player == 1);
    snapshot_count++;
}

static void reset_match(void) {
    net_input_guest_reset(&inputs);
    net_input_host_reset(&received);
    net_snap_guest_reset(&snapshots);
    input_count = snapshot_count = 0;
}

static void poll_frame(void) {
    mock_cur = 0; net_play_poll(&host, receive_input, NULL);
    mock_cur = 1; net_play_poll(&guest, receive_snapshot, NULL);
    mock_now += 33;
}

static void round_trip(void) {
    reset_match();
    for (host_tick = 1; host_tick <= 180; host_tick++) {
        poll_frame();
        net_action_t action = { NET_INPUT_FIRE, 0, 0, -1, 0.5f, -0.1f, 0.25f, 0, 1 };
        net_input_t in;
        uint8_t b[NET_MAX_PAYLOAD];
        net_input_guest_tick(&inputs, 1, host_tick, snapshots.valid ? snapshots.tick : NET_INPUT_NO_TIME, &action, &in);
        mock_cur = 1;
        if (host_tick % 10) CHECK(net_play_send(&guest, NET_K_INPUT, b, net_input_put(b, &in)) == 38);
        net_action_t applied;
        net_input_host_action(&received, (int32_t)host_tick, &applied);
        net_snap_player_t p[2] = { 0 };
        for (unsigned i = 0; i < 2; i++) {
            p[i].player = (uint8_t)i; p[i].killer = NET_SNAP_NO_PLAYER;
            p[i].flags = NET_SNAP_ALIVE | NET_SNAP_PLACED;
            p[i].body = p[i].shield = 1.0f; p[i].weapon = 0;
            p[i].pos[0] = (float)host_tick; p[i].pos[1] = (float)i;
        }
        p[1].buttons = applied.flags;
        p[1].predicted_time = (uint16_t)received.last_tick;
        if (received.valid) p[1].flags |= NET_SNAP_PREDICTED;
        mock_cur = 0;
        if (host_tick % 10) {
            CHECK(net_play_send(&host, NET_K_SNAP, b, net_snap_put(b, host_tick, p, 2)) == 88);
            /* Duplicate the same datagram; delay selected snapshots past newer ones. */
            if (host_tick % 19 == 0 && nwire < 255) { wire[nwire] = wire[nwire - 1]; nwire++; }
            if (host_tick % 17 == 0 && nwire) wire[nwire - 1].at += 99;
        }
    }
    for (unsigned i = 0; i < 10; i++) poll_frame();
    CHECK(input_count >= 155 && snapshot_count >= 140);
    CHECK(received.last_tick == 179 && snapshots.tick == 179);
    CHECK(view[1].buttons == NET_INPUT_FIRE && (view[1].flags & NET_SNAP_PREDICTED));
    CHECK(view[1].predicted_time > 170);
    CHECK(host.s.state == NET_S_JOINED && guest.s.state == NET_S_JOINED);
}

static void v1_control_bytes(void) {
    /* Fixed bytes, independent of the codec constants: no v2 metadata or nonce. */
    const uint8_t hello[] = { 0x44,0x4E,1,0,1,0,0,0,0,0, 1,2,0x44,0x33,0x22,0x11 };
    const uint8_t welcome[] = { 0x44,0x4E,2,0,1,0,0,0,0,0, 1,9,0,15,0x04,0x03,0x02,0x01,0xD4,0xC3,0xB2,0xA1 };
    uint8_t b[NET_MAX_PACKET];
    net_session_t s;
    net_session_init(&s, NET_ROLE_GUEST, 2, 0x11223344u, IPS[0], NET_PORT_DEFAULT, 0);
    CHECK(net_session_protocol(&s, NET_PROTO_LEGACY) == 0);
    CHECK(net_session_hello(&s, b) == sizeof hello && memcmp(b, hello, sizeof hello) == 0);
    net_session_init(&s, NET_ROLE_HOST, 1, 0x11223344u, 0, 0, 0);
    const net_match_t m = { 1,9,0,15,0x01020304u,0xA1B2C3D4u };
    net_session_set_match(&s, &m);
    CHECK(net_session_protocol(&s, NET_PROTO_LEGACY) == 0);
    CHECK(net_session_welcome(&s, b) == sizeof welcome && memcmp(b, welcome, sizeof welcome) == 0);
    CHECK(NET_MAX_PAYLOAD == 400);
}

int main(void) {
    v1_control_bytes();
    const net_match_t m = { 1,9,0,15,77,0xABCD };
    mock_cur = 0; CHECK(net_play_host(&host, 1234, &m, NULL, 0) == 0);
    CHECK(net_play_protocol(&host, NET_PROTO_LEGACY) == 0);
    mock_cur = 1; CHECK(net_play_join(&guest, 1234, NULL, IPS[0], NET_PORT_DEFAULT, 0) == 0);
    CHECK(net_play_protocol(&guest, NET_PROTO_LEGACY) == 0);
    for (unsigned i = 0; i < 35; i++) poll_frame();
    round_trip();
    round_trip(); /* rematch: payload tick state must reset without redialling */
    mock_cur = 1; net_play_leave(&guest, NET_R_QUIT);
    for (unsigned i = 0; i < 10; i++) poll_frame();
    CHECK(host.s.state == NET_S_WAITING && links[1].state == NET_L_DOWN);
    mock_cur = 1; CHECK(net_play_join(&guest, 1234, NULL, IPS[0], NET_PORT_DEFAULT, 0) == 0);
    CHECK(net_play_protocol(&guest, NET_PROTO_LEGACY) == 0);
    for (unsigned i = 0; i < 35; i++) poll_frame();
    round_trip();
    printf("net_codec_play sizes: input=%u host=%u snapshot=%u\n", (unsigned)sizeof inputs, (unsigned)sizeof received, (unsigned)sizeof snapshots);
    printf("net_codec_play: %d failures\n", failures);
    return failures != 0;
}

/* tests/xbox_probe_test.c (F-MP-XBOX-PROBE, MP ELF only: -DDCE_MULTIPLAYER=1): src/net/xbox_probe.h + xbox_probe.c over the mock link (tests/net_mock.h). The 16 B search byte for byte
 * against tools/net/xbox_probe.py encode_search (commit 11d5c2e2), the reply check, the 2 s cadence, 15 sends / 30 s, the version walk, a fake Xbox answering from the wire, the
 * 4-row cap, one row per source, the modem and a failed link, and a kept HOST link moved to port 5151. Run by tests/test_mp_xbox_probe.py. */
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "net_mock.h"
#include "net/xbox_probe.c"   /* the run part, against the mock net.h above */

#if !(defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER)
#error "xbox_probe_test needs -DDCE_MULTIPLAYER=1"
#endif

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static void hex(const char *s, uint8_t *out, unsigned n) {
    for (unsigned i = 0; i < n; i++) { unsigned v; sscanf(s + 2 * i, "%2x", &v); out[i] = (uint8_t)v; }
}

static void test_encoder_and_echo(void) {
    static const struct { unsigned port, ver; const char *nonce, *packet; } vec[] = {   /* from tools/net/xbox_probe.py encode_search at 11d5c2e2 */
        { 5151, 0, "0102030405060708", "010c01141f0000010203040506070800" },
        { 5151, 2, "0102030405060708", "010c01141f0002010203040506070800" },
        { 5151, 8, "deadbeef00010203", "010c01141f0008deadbeef0001020300" },
        { 65535, 65535, "ffffffffffffffff", "010c01ffffffffffffffffffffffff00" },
    };
    for (unsigned i = 0; i < sizeof vec / sizeof vec[0]; i++) {
        uint8_t nonce[8], want[16], got[16];
        hex(vec[i].nonce, nonce, 8); hex(vec[i].packet, want, 16);
        CHECK(xbp_encode_search(got, (uint16_t)vec[i].port, (uint16_t)vec[i].ver, nonce) == XBP_SEARCH_BYTES);
        CHECK(memcmp(got, want, 16) == 0);
    }
    const uint8_t nonce[8] = { 9, 8, 7, 6, 5, 4, 3, 2 };
    uint8_t pkt[80];
    memset(pkt, 0xAA, sizeof pkt);
    memcpy(pkt, nonce, 8);
    CHECK(xbp_reply_echo(pkt, 48, nonce));                    /* an advert starts with the client's nonce */
    memset(pkt, 0xAA, sizeof pkt); memcpy(pkt + 56, nonce, 8);
    CHECK(xbp_reply_echo(pkt, 80, nonce));                    /* the last place inside the first 64 B */
    memset(pkt, 0xAA, sizeof pkt); memcpy(pkt + 57, nonce, 8);
    CHECK(!xbp_reply_echo(pkt, 80, nonce));                   /* ends at 65: outside */
    memset(pkt, 0xAA, sizeof pkt); memcpy(pkt, nonce, 8);
    CHECK(!xbp_reply_echo(pkt, 7, nonce));                    /* shorter than a nonce */
    CHECK(!xbp_reply_echo(pkt, 0, nonce));
}

static void reset_mock(void) {
    memset(links, 0, sizeof links); memset(mock_opens, 0, sizeof mock_opens);
    nwire = 0; mock_cur = 0; mock_now = 1000; mock_latency = 20; mock_dial_ms = 0; mock_fail = 0; mock_port_fail = 0;
}

typedef struct { uint32_t at; uint8_t ver; } seen_t;
static seen_t seen[32];
static int nseen;

/* the fake Xbox: takes every broadcast search off the wire; answers when the callback says so (reply = the search's nonce, then filler) */
static const uint32_t XBOX_A = 0xC0A80132u, XBOX_B = 0xC0A80133u, XBOX_C = 0xC0A80134u, XBOX_D = 0xC0A80135u, XBOX_E = 0xC0A80136u;
static uint32_t answer_for(int send_no) {   /* 1-based send; 0 = silent */
    switch (send_no) {
    case 3: case 5: return XBOX_A;   /* the same Xbox twice: one row */
    case 7: return XBOX_B;
    case 8: return XBOX_C;
    case 9: return XBOX_D;
    case 10: return XBOX_E;          /* a fifth source: the cap drops it */
    default: return 0;
    }
}
static int respond;
static void xbox_pump(void) {
    for (int i = 0; i < nwire; ) {
        if (wire[i].to_ip != 0xFFFFFFFFu) { i++; continue; }
        const mock_dg_t s = wire[i];
        wire[i] = wire[--nwire];   /* the search leaves the wire; the element swapped in is looked at next */
        CHECK(s.to_port == 5150 && s.len == 16 && s.from_port == 5151);
        CHECK(s.b[0] == 0x01 && s.b[1] == 0x0c && s.b[2] == 1 && s.b[3] == 0x14 && s.b[4] == 0x1f && s.b[5] == 0 && s.b[15] == 0);
        if (nseen < 32) { seen[nseen].at = mock_now; seen[nseen].ver = s.b[6]; nseen++; }
        const uint32_t who = respond ? answer_for(nseen) : 0;
        if (who) {
            mock_dg_t *r = &wire[nwire++];
            memset(r, 0, sizeof *r);
            r->at = mock_now + 20; r->from_ip = who; r->from_port = 5150; r->to_ip = IPS[0]; r->to_port = 5151; r->len = 48;
            memcpy(r->b, s.b + 7, 8); memset(r->b + 8, 0xAA, 40);
        }
    }
}

static int run_ms(xbp_t *p, uint32_t ms) {
    int st = p->state;
    for (uint32_t t = 0; t < ms; t += 33, mock_now += 33) {
        mock_cur = 0;
        st = xbp_tick(p, mock_now);
        xbox_pump();
    }
    return st;
}

static void test_search_run(void) {
    reset_mock(); nseen = 0; respond = 1;
    xbp_t p;
    memset(&p, 0, sizeof p);
    CHECK(xbp_start(&p, mock_now) == 0);
    CHECK(p.state == XBP_LINK && mock_opens[0] == 1);
    links[0].type = NET_LINK_BBA;
    CHECK(links[0].port == 0 || links[0].port == 5151);
    run_ms(&p, 400);
    CHECK(p.state == XBP_SEARCHING);
    CHECK(links[0].port == 5151);
    run_ms(&p, 31000);
    CHECK(p.state == XBP_DONE);
    CHECK(p.sends == XBP_SENDS && nseen == XBP_SENDS);
    for (int i = 0; i < nseen; i++) CHECK(seen[i].ver == i % 9);                       /* the version walks 0..8, then 0..5 again */
    for (int i = 1; i < nseen; i++) CHECK(seen[i].at - seen[i - 1].at >= 2000 && seen[i].at - seen[i - 1].at <= 2066);   /* 2 s cadence, a 33 ms frame of slack */
    CHECK(p.t_end - (seen[0].at - 33) <= 30000 + 66);
    CHECK(p.count == XBP_MAX);
    CHECK(p.r[0].ip == XBOX_A && p.r[0].version == 2 && p.r[0].len == 48 && p.r[0].port == 5150);   /* answered send 3 = version 2; send 5 added nothing */
    CHECK(p.r[1].ip == XBOX_B && p.r[1].version == 6);
    CHECK(p.r[2].ip == XBOX_C && p.r[2].version == 7);
    CHECK(p.r[3].ip == XBOX_D && p.r[3].version == 8);                                  /* XBOX_E: the fifth source is dropped */
    CHECK(nwire == 0);
}

static void test_noise_and_own_address(void) {
    reset_mock(); nseen = 0; respond = 0;
    xbp_t p;
    memset(&p, 0, sizeof p);
    CHECK(xbp_start(&p, mock_now) == 0);
    links[0].type = NET_LINK_BBA;
    run_ms(&p, 400);
    CHECK(p.state == XBP_SEARCHING);
    mock_dg_t *r = &wire[nwire++];   /* a datagram that is not an answer to us */
    memset(r, 0, sizeof *r);
    r->at = mock_now; r->from_ip = XBOX_A; r->from_port = 5150; r->to_ip = IPS[0]; r->to_port = 5151; r->len = 48; memset(r->b, 0x55, 48);
    run_ms(&p, 100);
    CHECK(p.count == 0);
    r = &wire[nwire++];              /* our own search heard back: its nonce is in it, but it is ours */
    memset(r, 0, sizeof *r);
    r->at = mock_now; r->from_ip = IPS[0]; r->from_port = 5151; r->to_ip = IPS[0]; r->to_port = 5151; r->len = 16;
    xbp_encode_search(r->b, 5151, p.nonce[0], p.nonce);
    run_ms(&p, 100);
    CHECK(p.count == 0);
    xbp_stop(&p);
    CHECK(p.state == XBP_OFF);
    xbp_stop(&p);
    CHECK(p.state == XBP_OFF);
}

static void test_modem_and_failures(void) {
    xbp_t p;
    reset_mock(); nseen = 0; respond = 0;   /* the mock link is a MODEM: broadcast reaches nothing, nothing is sent */
    memset(&p, 0, sizeof p);
    CHECK(xbp_start(&p, mock_now) == 0);
    run_ms(&p, 400);
    CHECK(p.state == XBP_FAILED && p.fail == MP_FAIL_NO_LINK);
    CHECK(nwire == 0 && nseen == 0);
    run_ms(&p, 100);
    CHECK(p.state == XBP_FAILED);

    reset_mock(); mock_fail = 1;            /* the bring-up fails: no carrier */
    memset(&p, 0, sizeof p);
    CHECK(xbp_start(&p, mock_now) == 0);
    run_ms(&p, 400);
    CHECK(p.state == XBP_FAILED && p.fail == MP_FAIL_CARRIER);

    reset_mock(); mock_dial_ms = 1500;      /* a slow bring-up: waits in LINK, no search before UP */
    memset(&p, 0, sizeof p);
    CHECK(xbp_start(&p, mock_now) == 0);
    links[0].type = NET_LINK_BBA;
    run_ms(&p, 1000);
    CHECK(p.state == XBP_LINK && nwire == 0);
    run_ms(&p, 1000);
    CHECK(p.state == XBP_SEARCHING);
    CHECK(xbp_start(&p, mock_now) == 0 && mock_opens[0] == 1);   /* asked again while going: no second open, nothing reset */

    reset_mock();                            /* a closing link: the pop-up, nothing opened */
    memset(&p, 0, sizeof p);
    links[0].state = NET_L_CLOSING;
    CHECK(xbp_start(&p, mock_now) == MP_FAIL_CLOSING_JOIN && p.state == XBP_OFF && mock_opens[0] == 0);

    reset_mock(); nseen = 0; respond = 0;   /* a kept HOST link (port 5150, up): moved to 5151, no second dial */
    memset(&p, 0, sizeof p);
    links[0].state = NET_L_UP; links[0].port = 5150; links[0].ip = IPS[0]; links[0].type = NET_LINK_BBA;
    CHECK(xbp_start(&p, mock_now) == 0 && links[0].port == 5151 && mock_opens[0] == 0);
    run_ms(&p, 100);
    CHECK(p.state == XBP_SEARCHING);
    reset_mock(); mock_port_fail = 1;       /* the move fails: port in use */
    memset(&p, 0, sizeof p);
    links[0].state = NET_L_UP; links[0].port = 5150; links[0].ip = IPS[0]; links[0].type = NET_LINK_BBA;
    CHECK(xbp_start(&p, mock_now) == MP_FAIL_PORT_BUSY_JOIN && p.state == XBP_OFF);
}

int main(void) {
    test_encoder_and_echo();
    test_search_run();
    test_noise_and_own_address();
    test_modem_and_failures();
    printf("xbox_probe: %d failures\n", failures);
    return failures ? 1 : 0;
}

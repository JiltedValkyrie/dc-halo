/* Scripted host for the Chupathingy lobby flow, against the real opence_session + opence_transport (fake sockets, no network).
 * Spec: docs/archive/multiplayer/DELTA_SPEC_PIN.md. The lobby itself is the legacy TCP protocol (peer.md "Lobby ready": "The countdown stays the game's"):
 * packet 4 accepted, 6 settings, 7 countdown, 8 begin, 17 start request, 18 exit. Delta adds the advertisement tag (peer.md "The advertisement").
 * Prints one line a row: "ROW <id> PASS|GAP <note>". A GAP row is a spec behaviour we do not have yet; tests/test_delta_lobby_flow.py names which. Synthetic: not a live host. */
#define _POSIX_C_SOURCE 200809L
#include "net/opence_transport.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned failures;
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr, "line %d: %s\n", __LINE__, #x); } } while (0)

typedef struct {
    uint8_t ad[281], stream[160000], written[2000], udp[1201];
    size_t stream_size, read_at, written_size;
    uint32_t now;
    unsigned closes, answered, block;   /* block: the pipe takes no bytes (send says -2) */
} host_t;
static uint32_t fake_now(void *p) { host_t *h = p; return h->now; }   /* one millisecond a poll (the transport's per-poll time budget is 2 ms) */
static int fake_udp(void *p, uint32_t ip, uint16_t port, uint16_t local, uint16_t *bound) { (void)p; (void)ip; (void)port; (void)local; *bound = 5151; return 10; }
static int fake_tcp(void *p, uint32_t ip, uint16_t port) { (void)p; (void)ip; (void)port; return 11; }
static int fake_ready(void *p, int fd) { (void)p; (void)fd; return 1; }
static int fake_send(void *p, int fd, const void *data, size_t n) {
    host_t *h = p;
    if (fd == 10) return (int)n;   /* the search datagram */
    if (h->block) return -2;
    if (h->written_size + n > sizeof h->written) return -1;
    memcpy(h->written + h->written_size, data, n); h->written_size += n; return (int)n;
}
static int fake_recv(void *p, int fd, void *data, size_t n) {
    host_t *h = p;
    if (fd == 10) {
        if (h->answered) return -2;
        h->answered = 1; memcpy(data, h->ad, 280); return 280;
    }
    if (h->read_at == h->stream_size) return -2;
    if (n > h->stream_size - h->read_at) n = h->stream_size - h->read_at;
    memcpy(data, h->stream + h->read_at, n); h->read_at += n; return (int)n;
}
static void fake_close(void *p, int fd) { host_t *h = p; (void)fd; h->closes++; }
static const opence_transport_io_t fake_io = { fake_now, fake_udp, fake_tcp, fake_ready, fake_send, fake_recv, fake_close };

typedef struct { unsigned accepted, settings, countdown, begin; } seen_t;
static void on_event(void *p, unsigned medium, const opence_session_event_t *e) {
    seen_t *s = p; (void)medium;
    if (e->kind == OPENCE_EVENT_ACCEPTED) s->accepted++;
    if (e->kind == OPENCE_EVENT_SETTINGS) s->settings++;
    if (e->kind == OPENCE_EVENT_COUNTDOWN) s->countdown++;
    if (e->kind == OPENCE_EVENT_BEGIN) s->begin++;
}

static const char *dir;
static size_t slurp(const char *name, uint8_t *out, size_t cap) {
    char path[512]; snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb"); if (!f) { fprintf(stderr, "missing %s\n", path); failures++; return 0; }
    size_t n = fread(out, 1, cap, f); fclose(f); return n;
}
static void push(host_t *h, const char *name) { h->stream_size += slurp(name, h->stream + h->stream_size, sizeof h->stream - h->stream_size); }
static int step(host_t *h, opence_transport_t *t, seen_t *s, unsigned times) {
    int last = 0;
    for (unsigned i = 0; i < times; i++) { h->now += 1; last = opence_transport_poll(t, on_event, s); if (last < 0) break; }
    return last;
}
static void row(const char *id, int pass, const char *note) { printf("ROW %s %s %s\n", id, pass ? "PASS" : "GAP", note); }

typedef struct { host_t h; opence_transport_t t; opence_session_t s; seen_t seen; uint8_t udp[1201]; } rig_t;
/* Advertisement: the discovery fixture, version word and flags set, the 26 reserved bytes (a+90) replaced when tag is given. */
static void rig_ad(rig_t *r, unsigned version, unsigned flags, const uint8_t *reserved26) {
    memset(r, 0, sizeof *r);
    slurp("ad.bin", r->h.ad, 280);
    if (reserved26) memcpy(r->h.ad + 3 + 90, reserved26, 26);
    r->h.ad[3 + 90] = (uint8_t)version; r->h.ad[3 + 91] = (uint8_t)(version >> 8);
    r->h.ad[3 + 92] = (uint8_t)flags;
    /* a version word over 255 is never used here */
}
static int rig_start(rig_t *r) {
    CHECK(opence_transport_init(&r->t, &r->s, &fake_io, &r->h, "DCE", "Spike", r->udp, sizeof r->udp));
    return opence_transport_start(&r->t, 0x7f000001u, 5150, 5151, r->h.ad + 3, 9);
}
/* Joined to LOBBY with the named settings stream. */
static void rig_lobby(rig_t *r, const char *settings) {
    CHECK(rig_start(r) == 1);
    step(&r->h, &r->t, &r->seen, 8);
    push(&r->h, "accept.bin"); step(&r->h, &r->t, &r->seen, 8);
    push(&r->h, settings); step(&r->h, &r->t, &r->seen, 64);
}

static uint8_t tag_golden[26], tag_project[26];
static void tagged(uint8_t *out, unsigned layout, unsigned b21, unsigned b22, unsigned b23, unsigned b24) {
    memset(out, 0, 26); out[0] = 44; out[2] = 1;
    out[17] = 'D'; out[18] = 'L'; out[19] = 1; out[20] = (uint8_t)layout; out[21] = (uint8_t)b21; out[22] = (uint8_t)b22; out[23] = (uint8_t)b23; out[24] = (uint8_t)b24;
    uint8_t c = 0xA5; for (unsigned i = 17; i < 25; i++) c ^= out[i]; out[25] = c;
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    dir = argv[1];
    static rig_t rig;
    slurp("golden_advert_tag.bin", tag_golden, 26);
    slurp("golden_advert_project.bin", tag_project, 26);

    /* B1: the spec's own golden advertisement (dedicated server, 44, Delta tag, wire chupa-44b) is read as Chupathingy's 44 */
    rig_ad(&rig, 44, 5, tag_golden);   /* the golden bytes carry 44 and flags 05 themselves; set again to be explicit */
    memcpy(rig.h.ad + 3 + 90, tag_golden, 26);
    CHECK(rig_start(&rig) == 1); step(&rig.h, &rig.t, &rig.seen, 4);
    row("B1-golden-tag-44", rig.s.delta_version == 44 && rig.s.host_tagged == 1 && opence_session_settings_size(&rig.s) == 13200u, "advertisement bytes 17..25 per peer.md");
    opence_transport_close(&rig.t);

    /* B1: a layout 2 tag (another project's port host) has no wire: at 42 it is NOT Chupathingy's 42 (peer.md "What a reader does with each") */
    rig_ad(&rig, 42, 1, tag_project);
    memcpy(rig.h.ad + 3 + 90, tag_project, 26); rig.h.ad[3 + 90] = 42; rig.h.ad[3 + 92] = 1;
    { uint8_t c = 0xA5; for (unsigned i = 17; i < 25; i++) c ^= rig.h.ad[3 + 90 + i]; rig.h.ad[3 + 90 + 25] = c; }
    CHECK(rig_start(&rig) == 1); step(&rig.h, &rig.t, &rig.seen, 4);
    row("B1-layout2-is-not-a-wire", rig.s.delta_version == 0 && opence_session_settings_size(&rig.s) == 13136u, "layout 2 joins by network version alone");
    opence_transport_close(&rig.t);

    /* B1: a layout 2 tag whose project is 0 or 1 is no tag (1 is Chupathingy's, which writes layout 1 alone) */
    { uint8_t t[26]; tagged(t, 2, 1, 3, 0, 0); t[0] = 42;
      rig_ad(&rig, 42, 1, t); CHECK(rig_start(&rig) == 1); step(&rig.h, &rig.t, &rig.seen, 4);
      row("B1-project-1-is-no-tag", rig.s.delta_version == 0 && !rig.s.host_tagged, "layout 2 project below 2"); opence_transport_close(&rig.t); }

    /* B1: a layout 1 tag needs letters a..z, numbers from 1 and an oldest wire no newer than the host's own */
    { uint8_t t[26]; tagged(t, 1, 0, '1', 0, '2'); t[0] = 42;
      rig_ad(&rig, 42, 1, t); CHECK(rig_start(&rig) == 1); step(&rig.h, &rig.t, &rig.seen, 4);
      row("B1-bad-wire-is-no-tag", rig.s.delta_version == 0 && !rig.s.host_tagged, "wire number 0, letters not a..z"); opence_transport_close(&rig.t); }
    { uint8_t t[26]; tagged(t, 1, 28, 'a', 44, 'b'); t[0] = 42;   /* oldest wire (44b) newer than the host's own (28a) */
      rig_ad(&rig, 42, 1, t); CHECK(rig_start(&rig) == 1); step(&rig.h, &rig.t, &rig.seen, 4);
      row("B1-oldest-newer-than-own-is-no-tag", rig.s.delta_version == 0 && !rig.s.host_tagged, "oldest compatible wire newer than the host's wire"); opence_transport_close(&rig.t); }
    { uint8_t t[26]; tagged(t, 1, 43, 'a', 28, 'a'); t[0] = 42;   /* a good layout 1 tag at 42 stays Chupathingy's 42 */
      rig_ad(&rig, 42, 1, t); CHECK(rig_start(&rig) == 1); step(&rig.h, &rig.t, &rig.seen, 4);
      row("B1-good-layout1-at-42", rig.s.delta_version == 42 && rig.s.host_tagged == 1, "a valid layout 1 tag at 42"); opence_transport_close(&rig.t); }

    /* The lobby flow on a Delta 44 host: accepted, settings (13,200 B), then countdown packets */
    rig_ad(&rig, 44, 5, tag_golden); memcpy(rig.h.ad + 3 + 90, tag_golden, 26);
    rig_lobby(&rig, "settings44.bin");
    CHECK(rig.seen.accepted == 1 && rig.seen.settings == 1 && rig.s.phase == OPENCE_LOBBY);
    row("C1-settings-13200-in-lobby", rig.s.phase == OPENCE_LOBBY && rig.s.settings_valid && rig.s.settings_bytes == 13200u, "packet 6 whole record");
    const uint32_t revision = rig.s.revision;
    push(&rig.h, "countdown8.bin"); step(&rig.h, &rig.t, &rig.seen, 8);
    row("C7-countdown-read", rig.seen.countdown == 1 && rig.s.countdown == 8, "packet 7 seconds_to_start");
    push(&rig.h, "countdown7.bin"); step(&rig.h, &rig.t, &rig.seen, 8);
    row("C7-countdown-updates", rig.seen.countdown == 2 && rig.s.countdown == 7, "a packet a second");
    push(&rig.h, "countdown_none.bin"); step(&rig.h, &rig.t, &rig.seen, 8);
    row("C7-countdown-none-clears", rig.seen.countdown == 3 && rig.s.countdown == -1, "-1: the host stopped the count");
    push(&rig.h, "countdown7.bin"); step(&rig.h, &rig.t, &rig.seen, 8);
    /* the same record again (the server re-sends on every change) keeps the revision; a changed one (a second player) revokes precache and start */
    rig.s.precached = 1; rig.s.start_requested = 1; rig.s.content_revision = revision;
    push(&rig.h, "settings44.bin"); step(&rig.h, &rig.t, &rig.seen, 64);
    row("C11-same-record-keeps-state", rig.s.revision == revision && rig.s.precached && rig.s.start_requested, "identical resend");
    push(&rig.h, "settings44_two.bin"); step(&rig.h, &rig.t, &rig.seen, 64);
    row("C11-changed-record-revokes", rig.s.revision != revision && !rig.s.precached && !rig.s.start_requested && rig.s.player_count == 2, "a roster change re-opens precache and start");
    /* a countdown after the host began the game (a late packet, or the server's next lobby) must be dropped, never end the session */
    rig.s.precached = 1; rig.s.content_revision = rig.s.revision;
    CHECK(rig.s.countdown == 7);
    push(&rig.h, "begin.bin"); step(&rig.h, &rig.t, &rig.seen, 8);
    CHECK(rig.s.phase == OPENCE_LOADING);
    row("C7-begin-clears-countdown", rig.s.countdown == -1, "begin ends the lobby count (no NONE follows)");
    push(&rig.h, "countdown7.bin"); step(&rig.h, &rig.t, &rig.seen, 8);
    row("C14-countdown-while-loading-ignored", rig.s.phase == OPENCE_LOADING && rig.t.phase == OPENCE_TRANSPORT_STREAM, "packet 7 outside pregame is not fatal");
    opence_transport_close(&rig.t);

    /* D1: leaving the lobby. The session builds packet 18 (graceful exit, pregame); the transport's close does not send it. */
    rig_ad(&rig, 44, 5, tag_golden); memcpy(rig.h.ad + 3 + 90, tag_golden, 26);
    rig_lobby(&rig, "settings44.bin");
    rig.h.written_size = 0;
    CHECK(opence_transport_request(&rig.t, OPENCE_REQUEST_EXIT));
    step(&rig.h, &rig.t, &rig.seen, 8);
    printf("VEC exit %02x", rig.h.written_size ? rig.h.written[0] : 0);
    for (size_t i = 1; i < rig.h.written_size; i++) printf("%02x", rig.h.written[i]);
    printf("\n");
    row("D1-exit-request-written", rig.h.written_size == 8 && rig.h.written[7] == 18 && rig.s.phase == OPENCE_CLOSED, "packet 18 on the TCP stream");
    opence_transport_close(&rig.t);
    rig_ad(&rig, 44, 5, tag_golden); memcpy(rig.h.ad + 3 + 90, tag_golden, 26);
    rig_lobby(&rig, "settings44.bin");
    rig.h.written_size = 0;
    CHECK(opence_transport_leave(&rig.t) == 1);   /* the lobby's leave step (opence_lobby.c): queues packet 18 and writes it, then the lobby closes */
    row("D1-close-sends-exit", rig.h.written_size == 8 && rig.h.written[7] == 18 && rig.t.leave == 1 && rig.s.phase == OPENCE_CLOSED, "leave from the lobby says goodbye first");
    CHECK(opence_transport_leave(&rig.t) == 1 && rig.h.written_size == 8);   /* asked again: nothing more is written */
    opence_transport_close(&rig.t);
    /* a write still in the buffer (PRECACHE, 260 B, on a slow line) must not drop the exit: the leave drains it first (0 = still writing), then queues packet 18 */
    rig_ad(&rig, 44, 5, tag_golden); memcpy(rig.h.ad + 3 + 90, tag_golden, 26);
    rig_lobby(&rig, "settings44.bin");
    rig.s.precached = 0; rig.s.content_revision = rig.s.revision;
    rig.h.written_size = 0; rig.h.block = 1;
    CHECK(opence_transport_request(&rig.t, OPENCE_REQUEST_PRECACHE) && rig.t.tx_size != 0);
    {   int waits = 0, done = 0;
        for (unsigned i = 0; i < 4; i++) if (opence_transport_leave(&rig.t) == 0) waits++;
        row("D1-leave-waits-for-pending-write", waits == 4 && rig.t.leave == 0 && rig.h.written_size == 0, "a pending write holds the leave, no exit queued yet");
        rig.h.block = 0;
        for (unsigned i = 0; i < 8 && !done; i++) done = opence_transport_leave(&rig.t);
        row("D1-pending-write-then-exit", done == 1 && rig.t.leave == 1 && rig.h.written_size > 8 && rig.h.written[rig.h.written_size - 1] == 18 &&
            rig.h.written[rig.h.written_size - 9] == 19, "the pending PRECACHE goes out, then packet 18 once");
    }
    opence_transport_close(&rig.t);
    /* not admitted yet (stream up, no JOIN answer): no exit to send, the leave is done at once and closes as before */
    rig_ad(&rig, 44, 5, tag_golden); memcpy(rig.h.ad + 3 + 90, tag_golden, 26);
    CHECK(rig_start(&rig) == 1);
    step(&rig.h, &rig.t, &rig.seen, 8);   /* stream up, JOIN written, no answer yet: JOINING */
    rig.h.written_size = 0;
    row("D1-leave-before-join-writes-nothing", opence_transport_leave(&rig.t) == 1 && rig.h.written_size == 0 && rig.t.leave == 0, "no packet 18 before the host admitted us");
    opence_transport_close(&rig.t);

    /* E2: this console never sends START (packet 17, START SOONER) to a dedicated server: the advertisement's flag 0x04 (version 39 on) (the settings' byte [236] == 4 no longer says so: OpenCE's marker, no Chupathingy value).
     * A player host's START still goes out. */
    for (unsigned dedicated = 0; dedicated < 2; dedicated++) {
        rig_ad(&rig, 44, dedicated ? 5 : 1, tag_golden); memcpy(rig.h.ad + 3 + 90, tag_golden, 26); rig.h.ad[3 + 92] = dedicated ? 5 : 1;
        rig_lobby(&rig, "settings44.bin");
        rig.s.precached = 1; rig.s.content_revision = rig.s.revision; rig.h.written_size = 0;
        const int sent = opence_transport_request(&rig.t, OPENCE_REQUEST_START);
        step(&rig.h, &rig.t, &rig.seen, 8);
        if (dedicated) {
            const int again = opence_transport_request(&rig.t, OPENCE_REQUEST_START);
            row("E2-start-refused-on-dedicated", rig.s.host_dedicated == 5u && !sent && !again && !rig.s.start_requested && rig.h.written_size == 0, "no packet 17 to a dedicated host, told once (latch bit 2)");
        } else {
            row("E2-start-sent-to-player-host", rig.s.host_dedicated == 0 && sent && rig.s.start_requested && rig.h.written_size == 6 && rig.h.written[5] == 17, "a player host's START goes out");
            /* C10/L7: START SOONER is a press, and each press is one packet 17, event 1 (Chupathingy lobby_screen.c request_start_time_change) */
            rig.h.written_size = 0;
            const int second = opence_transport_request(&rig.t, OPENCE_REQUEST_START);
            step(&rig.h, &rig.t, &rig.seen, 8);
            row("C10-start-each-press", second && rig.h.written_size == 6 && rig.h.written[5] == 17 && rig.h.written[3] == 0 && rig.h.written[4] == 1, "a second press in one revision goes out too");
        }
        opence_transport_close(&rig.t);
    }
    rig_ad(&rig, 44, 1, tag_golden); memcpy(rig.h.ad + 3 + 90, tag_golden, 26); rig.h.ad[3 + 92] = 1;
    rig_lobby(&rig, "settings44.bin");
    rig.s.precached = 1; rig.s.content_revision = rig.s.revision; rig.s.settings.map_rules[236] = 4;
    row("E2-rules-byte-4-is-not-dedicated", !opence_session_dedicated(&rig.s) && opence_transport_request(&rig.t, OPENCE_REQUEST_START), "the settings' byte 4 alone is no dedicated host: START goes out");
    opence_transport_close(&rig.t);

    if (failures) { fprintf(stderr, "delta_lobby_flow: %u failures\n", failures); return 1; }
    printf("delta_lobby_flow: 0 failures\n");
    return 0;
}

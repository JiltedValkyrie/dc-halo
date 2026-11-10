#define _POSIX_C_SOURCE 200809L
#include "net/opence_transport.h"
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static unsigned checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; fprintf(stderr, "line %d: %s\n", __LINE__, #x); } } while (0)
typedef struct {
    unsigned char advertisement[281], stream[20000], written[3000], udp[1201], nonce[8];
    size_t stream_size, read_at, written_size, chunk;
    uint32_t now, clock_step;
    unsigned sends, reads, closes, searches, tcp_opens, calls, max_calls, udp_pending;
    int advertise, ready, write_block, read_block, open_failure, send_failure, receive_failure, eof;
} fake_t;
static uint32_t fake_now(void *p) { fake_t *f = p; uint32_t n = f->now; f->now += f->clock_step; return n; }
static int fake_udp(void *p, uint32_t ip, uint16_t port, uint16_t local, uint16_t *bound) {
    fake_t *f = p; (void)local; CHECK(ip == 0x7f000001u && port == 5150);
    *bound = 5151; return f->open_failure == 1 ? -1 : 10;
}
static int fake_tcp(void *p, uint32_t ip, uint16_t port) {
    fake_t *f = p; CHECK(ip == 0x7f000001u && port == 5150); f->tcp_opens++;
    return f->open_failure == 2 ? -1 : 11;
}
static int fake_ready(void *p, int fd) { fake_t *f = p; CHECK(fd == 11); f->calls++; return f->ready; }
static int fake_send(void *p, int fd, const void *data, size_t n) {
    fake_t *f = p; f->calls++; f->sends++;
    if (f->send_failure) return -1;
    if (f->write_block) { f->write_block--; return -2; }
    if (fd == 10 && n == 16) {
        const unsigned char *b = data;
        CHECK(b[0] == 1 && b[1] == 12 && b[2] == 1 && b[3] == 20 && b[4] == 31);
        CHECK(!memcmp(b + 7, f->nonce, 8)); f->searches++; return 16;
    }
    if (n > f->chunk) n = f->chunk;
    CHECK(f->written_size + n <= sizeof f->written);
    if (f->written_size + n <= sizeof f->written) memcpy(f->written + f->written_size, data, n);
    f->written_size += n; return (int)n;
}
static int fake_recv(void *p, int fd, void *data, size_t n) {
    fake_t *f = p; f->calls++; f->reads++;
    if (f->receive_failure) return -1;
    if (f->read_block) return -2;
    if (fd == 10) {
        if (f->udp_pending) { f->udp_pending--; memcpy(data, f->udp, 8); return 8; }
        if (!f->advertise) return -2;
        if (f->advertise == 2) return 0;
        f->advertise = 0; CHECK(n >= 280); memcpy(data, f->advertisement, 280); return 280;
    }
    /* Native server does not answer until the complete request arrives. */
    if (f->written_size < 350 || (f->read_at >= 10 && f->written_size < 419)) return -2;
    if (f->read_at == f->stream_size) return f->eof ? 0 : -2;
    if (n > f->chunk) n = f->chunk;
    if (n > f->stream_size - f->read_at) n = f->stream_size - f->read_at;
    memcpy(data, f->stream + f->read_at, n); f->read_at += n; return (int)n;
}
static void fake_close(void *p, int fd) { fake_t *f = p; CHECK(fd == 10 || fd == 11); f->closes++; }
static const opence_transport_io_t fake_io = {fake_now, fake_udp, fake_tcp, fake_ready, fake_send, fake_recv, fake_close};
typedef struct { unsigned accepted, settings, udp, distributed; uint32_t last_tick; } events_t;
static void event_seen(void *p, unsigned medium, const opence_session_event_t *event) {
    events_t *e = p;
    if (event->kind == OPENCE_EVENT_ACCEPTED) e->accepted++;
    if (event->kind == OPENCE_EVENT_SETTINGS) e->settings++;
    if (event->kind == OPENCE_EVENT_DISTRIBUTED) {
        e->distributed++; e->last_tick = (uint32_t)event->frame[4] << 24 |
            (uint32_t)event->frame[5] << 16 | (uint32_t)event->frame[6] << 8 | event->frame[7];
    }
    if (medium == OPENCE_TRANSPORT_UDP) e->udp++;
}
typedef struct { opence_transport_t *transport; unsigned settings; } reentry_t;
static void reentry_checked(void *p, unsigned medium, const opence_session_event_t *event) {
    reentry_t *c = p; (void)medium;
    if (event->kind != OPENCE_EVENT_SETTINGS) return;
    c->settings++;
    CHECK(opence_transport_poll(c->transport, NULL, NULL) == -1);
    opence_transport_close(c->transport);
    CHECK(c->transport->phase == OPENCE_TRANSPORT_STREAM && c->transport->tcp_fd >= 0);
    CHECK(opence_transport_request(c->transport, OPENCE_REQUEST_PLAYER));
}
static int load(fake_t *f, const char *path) {
    memset(f, 0, sizeof *f); f->ready = f->advertise = 1; f->chunk = 128;
    FILE *file = fopen(path, "rb"); if (!file) return 0;
    int ok = fread(f->advertisement, 1, 280, file) == 280;
    memcpy(f->nonce, f->advertisement + 3, 8);
    f->stream_size = fread(f->stream, 1, sizeof f->stream, file); fclose(file);
    return ok && f->stream_size > 1000;
}
static void setup(fake_t *f, opence_transport_t *t, opence_session_t *s, uint8_t *udp) {
    memcpy(f->nonce, f->advertisement + 3, 8);
    CHECK(opence_transport_init(t, s, &fake_io, f, "DCE", "Spike", udp, udp ? 1201 : 0));
    CHECK(opence_transport_start(t, 0x7f000001u, 5150, 5151, f->advertisement + 3, 7) == 1);
}
static int step(fake_t *f, opence_transport_t *t, events_t *events) {
    f->calls = 0;
    int n = opence_transport_poll(t, event_seen, events);
    CHECK(f->calls <= OPENCE_TRANSPORT_IO_BUDGET);
    if (f->calls > f->max_calls) f->max_calls = f->calls;
    return n;
}
static void fixtures(const char *path) {
    fake_t f; opence_transport_t t; opence_session_t s; uint8_t udp[1201]; events_t e = {0};
    CHECK(load(&f, path)); setup(&f, &t, &s, udp); f.chunk = 1; f.write_block = 1;
    for (unsigned i = 0; i < 10000 && !e.settings; i++) CHECK(step(&f, &t, &e) >= 0);
    CHECK(e.accepted == 1 && e.settings == 1 && s.settings_valid && s.phase == OPENCE_LOBBY);
    CHECK(t.connection_generation == 7);
    CHECK(f.written_size == 419 && f.written[349] == 12 && f.written[418] == 15);
    CHECK(!memcmp(f.written + 67, f.advertisement + 263, 16));
    CHECK(!s.precached && !s.loaded_revision && !s.start_requested && !s.player_requested);
    CHECK(!opence_transport_request(&t, OPENCE_REQUEST_LOADED));
    CHECK(!opence_transport_request(&t, OPENCE_REQUEST_PRECACHE));
    CHECK(!opence_transport_datagram(&t, f.stream, 8));
    CHECK(!opence_transport_reliable(&t, f.stream, 8));
    CHECK(opence_transport_request(&t, OPENCE_REQUEST_PLAYER));
    CHECK(!opence_transport_request(&t, OPENCE_REQUEST_PLAYER));
    s.revision++; CHECK(step(&f, &t, &e) == -1 && t.error == OPENCE_TRANSPORT_STALE);
    CHECK(f.closes == 2 && !memcmp(s.token, (uint8_t[16]){0}, 16));
    opence_transport_close(&t); CHECK(f.closes == 2);

    CHECK(load(&f, path)); setup(&f, &t, &s, udp); memset(&e, 0, sizeof e);
    for (unsigned i = 0; i < 1000 && !e.settings; i++) CHECK(step(&f, &t, &e) >= 0);
    /* Synthetic loaded state tests only the socket dispatch boundary, never a
     * content/load attestation and never used by --live. */
    s.phase = OPENCE_LOADED; f.udp[0] = 0; f.udp[1] = 0x88; f.udp[2] = 9;
    f.udp[3] = 0; f.udp[7] = 7; f.udp_pending = 2;
    CHECK(step(&f, &t, &e) == 2 && e.udp == 2 && e.last_tick == 7);
    f.chunk = 128;
    CHECK(opence_transport_datagram(&t, f.udp, 8) == 1);
    CHECK(opence_transport_reliable(&t, f.udp, 8)); CHECK(step(&f, &t, &e) >= 0);
    CHECK(t.tx_size == 0); opence_transport_close(&t); CHECK(f.closes == 2);

    /* A host whose game is already running: its own error, no stream. */
    CHECK(load(&f, path)); setup(&f, &t, &s, NULL); f.advertisement[3 + 56] = 1;
    CHECK(step(&f, &t, &e) == -1 && !f.tcp_opens && t.error == OPENCE_TRANSPORT_IN_GAME);
    opence_transport_close(&t);
    /* A v41 host (stock OpenCE): joined on broadband, its session marked legacy; a modem refuses it (it needs 42's compact forms). */
    CHECK(load(&f, path)); setup(&f, &t, &s, NULL); f.advertisement[93] = 41;
    CHECK(step(&f, &t, &e) >= 0 && t.error == 0 && s.legacy && opence_session_network(&s) == 41 && opence_session_settings_size(&s) == 13136);
    opence_transport_close(&t);
    CHECK(load(&f, path)); setup(&f, &t, &s, NULL); t.slow_line = 1; f.advertisement[93] = 41;
    CHECK(step(&f, &t, &e) == -1 && !f.tcp_opens && t.error == OPENCE_TRANSPORT_VERSION && !s.legacy);
    opence_transport_close(&t);
    CHECK(load(&f, path)); setup(&f, &t, &s, NULL);
    CHECK(step(&f, &t, &e) >= 0 && !s.legacy && opence_session_network(&s) == 42);
    opence_transport_close(&t);
    CHECK(load(&f, path)); setup(&f, &t, &s, NULL); f.advertisement[93] = 43;
    CHECK(step(&f, &t, &e) == -1 && !f.tcp_opens && t.error == OPENCE_TRANSPORT_VERSION); /* a newer one: the same */
    opence_transport_close(&t);
    CHECK(load(&f, path)); setup(&f, &t, &s, NULL); f.advertisement[95] = 9;
    CHECK(step(&f, &t, &e) == -1 && !f.tcp_opens && t.error == OPENCE_TRANSPORT_PROTOCOL);
    /* #73 S3-21/22: another advertised port (a forward) and the in-progress flag pass; an unknown flag does not */
    CHECK(load(&f, path)); setup(&f, &t, &s, NULL); f.advertisement[3 + 52] ^= 1; f.advertisement[3 + 92] |= 2;
    CHECK(step(&f, &t, &e) >= 0 && f.tcp_opens == 1 && !t.error);
    opence_transport_close(&t);
    CHECK(load(&f, path)); setup(&f, &t, &s, NULL); f.advertisement[3 + 92] |= 8;
    CHECK(step(&f, &t, &e) == -1 && !f.tcp_opens && t.error == OPENCE_TRANSPORT_PROTOCOL);
    CHECK(load(&f, path)); setup(&f, &t, &s, NULL); f.advertisement[3] ^= 1;
    CHECK(step(&f, &t, &e) == 0 && t.ignored_datagrams == 1);
    for (unsigned i = 0; i < 7; i++) { f.now = i * 500; step(&f, &t, &e); }
    CHECK(f.searches == 3 && t.error == OPENCE_TRANSPORT_TIMEOUT && f.closes == 1);

    CHECK(load(&f, path)); setup(&f, &t, &s, NULL); f.advertise = 2;
    CHECK(step(&f, &t, &e) == 0 && f.calls == 16 && t.ignored_datagrams == 15);
    f.clock_step = 1; CHECK(step(&f, &t, &e) == 0 && f.calls <= 1); opence_transport_close(&t);
    CHECK(load(&f, path)); setup(&f, &t, &s, NULL); f.ready = 0;
    step(&f, &t, &e); f.now = 10000;
    CHECK(step(&f, &t, &e) == -1 && f.closes == 2 && t.error == OPENCE_TRANSPORT_TIMEOUT);
    CHECK(load(&f, path)); f.now = UINT32_MAX - 100; setup(&f, &t, &s, NULL); f.advertise = 0;
    step(&f, &t, &e); f.now += 3000;
    CHECK(step(&f, &t, &e) == -1 && t.error == OPENCE_TRANSPORT_TIMEOUT);
    CHECK(load(&f, path)); f.now = 0x7fffff00u; setup(&f, &t, &s, NULL); f.advertise = 0;
    step(&f, &t, &e); f.now += 500; step(&f, &t, &e);
    CHECK(f.searches == 2 && t.phase == OPENCE_TRANSPORT_SEARCH); opence_transport_close(&t);
    for (int failure = 1; failure <= 2; failure++) {
        CHECK(load(&f, path)); f.open_failure = failure;
        CHECK(opence_transport_init(&t, &s, &fake_io, &f, "DCE", "Spike", NULL, 0));
        int started = opence_transport_start(&t, 0x7f000001u, 5150, 5151, f.advertisement + 3, 8);
        if (failure == 1) CHECK(started == -1 && !f.closes);
        else CHECK(started == 1 && step(&f, &t, &e) == -1 && f.closes == 1);
    }
    for (unsigned failure = 0; failure < 3; failure++) {
        CHECK(load(&f, path)); setup(&f, &t, &s, NULL);
        if (failure == 0) f.send_failure = 1;
        if (failure == 1) f.receive_failure = 1;
        if (failure == 2) f.ready = -1;
        for (unsigned i = 0; i < 3 && t.phase != OPENCE_TRANSPORT_FAILED; i++) step(&f, &t, &e);
        CHECK(t.error == OPENCE_TRANSPORT_SOCKET && f.closes == (failure == 2 ? 2u : 1u));
    }
    CHECK(load(&f, path)); setup(&f, &t, &s, NULL); f.stream[0] = f.stream[1] = 0;
    for (unsigned i = 0; i < 10 && t.phase != OPENCE_TRANSPORT_FAILED; i++) step(&f, &t, &e);
    CHECK(t.error == OPENCE_TRANSPORT_SESSION && t.session_error == OPENCE_ERROR_FRAME && f.closes == 2);
    /* A dribbling peer cannot keep an incomplete frame alive indefinitely. */
    CHECK(load(&f, path)); setup(&f, &t, &s, NULL);
    step(&f, &t, &e); step(&f, &t, &e);
    f.stream_size = f.read_at + 1;
    for (unsigned i = 0; i < 100 && !s.used; i++) step(&f, &t, &e);
    CHECK(s.used != 0); f.now += 3000;
    CHECK(step(&f, &t, &e) == -1 && t.error == OPENCE_TRANSPORT_TIMEOUT && f.closes == 2);
    /* Connected write stalls get their own deadline, even with inbound traffic. */
    CHECK(load(&f, path)); setup(&f, &t, &s, NULL); step(&f, &t, &e);
    f.write_block = 100; step(&f, &t, &e); CHECK(t.tx_size == 350 && s.phase == OPENCE_IDLE);
    f.now += 3000; CHECK(step(&f, &t, &e) == -1 && t.error == OPENCE_TRANSPORT_TIMEOUT);
    /* Initial native lobby advertisements may have engine0 until rotation settles. */
    CHECK(load(&f, path)); f.advertisement[251] = f.advertisement[252] = 0;
    setup(&f, &t, &s, NULL); CHECK(step(&f, &t, &e) == 0 && f.tcp_opens == 1);
    opence_transport_close(&t);
    CHECK(load(&f, path)); setup(&f, &t, &s, NULL); memset(&e, 0, sizeof e);
    for (unsigned i = 0; i < 1000 && !e.settings; i++) step(&f, &t, &e);
    f.eof = 1; CHECK(step(&f, &t, &e) == -1 && t.error == OPENCE_TRANSPORT_PEER_CLOSED);
    CHECK(load(&f, path)); setup(&f, &t, &s, NULL); reentry_t callback_state = {&t, 0};
    for (unsigned i = 0; i < 1000 && !callback_state.settings; i++)
        CHECK(opence_transport_poll(&t, reentry_checked, &callback_state) >= 0);
    CHECK(callback_state.settings == 1 && t.phase == OPENCE_TRANSPORT_STREAM);
    opence_transport_close(&t); CHECK(f.closes == 2);
    CHECK(!opence_transport_init(&t, &s, &fake_io, &f, "DCE", "Spike", udp, 1200));
    CHECK(opence_transport_init(&t, &s, &fake_io, &f, "DCE", "Spike", NULL, 0));
    CHECK(!opence_transport_start(&t, 0xe0000001u, 5150, 0, f.advertisement + 3, 8));
    CHECK(!opence_transport_start(&t, 0x7f000001u, 0, 0, f.advertisement + 3, 8));
    CHECK(!opence_transport_start(&t, 0x7f000001u, 5150, 0, f.advertisement + 3, 0));
}
static int live(const char *host, const char *port_text) {
    struct in_addr addr; unsigned long port = strtoul(port_text, NULL, 10);
    if (inet_pton(AF_INET, host, &addr) != 1 || !port || port > 65535) return 2;
    opence_transport_t t; opence_session_t s; events_t e = {0}; uint8_t nonce[8];
    FILE *rng = fopen("/dev/urandom", "rb"); if (!rng) return 2;
    size_t got = fread(nonce, 1, sizeof nonce, rng); fclose(rng); if (got != sizeof nonce) return 2;
    if (!opence_transport_init(&t, &s, opence_transport_socket_io(), NULL, "DCE C Socket", "Spike", NULL, 0) ||
        opence_transport_start(&t, ntohl(addr.s_addr), (uint16_t)port, 0, nonce, 1) != 1) return 2;
    const struct timespec pause = {0, 1000000};
    uint32_t began = t.io->now_ms(NULL);
    while ((!e.settings || opence_settings_engine(&s.settings) != 2) &&
           t.phase != OPENCE_TRANSPORT_FAILED && t.phase != OPENCE_TRANSPORT_CLOSED &&
           (uint32_t)(t.io->now_ms(NULL) - began) < 12000) {
        opence_transport_poll(&t, event_seen, &e); nanosleep(&pause, NULL);
    }
    printf("{\"accepted\":%u,\"settings\":%u,\"revision\":%u,\"engine\":%u,"
           "\"received_bytes\":%u,\"sent_bytes\":%u,\"phase\":%u,\"error\":%u,"
           "\"precache\":%u,\"loaded_revision\":%u,\"transport_bytes\":%zu,\"session_bytes\":%zu}\n",
           e.accepted, e.settings, s.revision, opence_settings_engine(&s.settings),
           t.received_bytes, t.sent_bytes, t.phase, t.error, s.precached, s.loaded_revision, sizeof t, sizeof s);
    int ok = e.accepted && e.settings && s.settings_valid && !s.precached && !s.loaded_revision;
    if (ok && opence_transport_request(&t, OPENCE_REQUEST_EXIT)) {
        for (unsigned i = 0; i < 100 && t.tx_size; i++) { opence_transport_poll(&t, event_seen, &e); nanosleep(&pause, NULL); }
    }
    opence_transport_close(&t); return ok ? 0 : 1;
}
int main(int argc, char **argv) {
    if (argc == 4 && !strcmp(argv[1], "--live")) return live(argv[2], argv[3]);
    if (argc != 2) return 2;
    fixtures(argv[1]);
    printf("opence_transport: %u failures, %u checks; transport=%zu session=%zu\n", failures, checks,
           sizeof(opence_transport_t), sizeof(opence_session_t));
    return failures ? 1 : 0;
}
